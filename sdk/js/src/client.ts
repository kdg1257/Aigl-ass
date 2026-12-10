/**
 * AiGlass Hub 클라이언트 — 브라우저와 Node 22+ (전역 WebSocket) 모두에서 동작.
 *
 * ```ts
 * import { Glasses, ui } from '@aiglass/sdk';
 * const g = await Glasses.connect({ app: { id: 'dev.me.hello', name: '안녕' } });
 * await g.render(ui.center('안녕하세요!'));
 * await g.launch();
 * g.on('input', (e) => console.log(e.g));
 * ```
 */
import type {
  DeviceInfo, DeviceStatus, Element, ElementUpdate, ErrorCode, EventMap, EventName, MenuItem, Page, Permission,
} from './types.js';

export const PROTO = 1;
export const DEFAULT_URL = 'ws://aiglass.local/sdk';
export const SIM_URL = 'ws://localhost:8765/sdk';
const KIND_AUDIO = 0x01, KIND_JPEG = 0x02, FLAG_FIRST = 0x01, FLAG_LAST = 0x02;

/** display.render / display.update 결과 */
export interface RenderResult {
  shown: boolean;
  /** 이번에 그린 text 요소의 줄 정보 (스크롤 계산용) */
  layout: Record<string, { lines: number; visible: number; top: number }>;
}
const toResult = (r: Record<string, unknown>): RenderResult =>
  ({ shown: Boolean(r.shown), layout: (r.layout as RenderResult['layout']) ?? {} });

/** 안경이 돌려준 오류. code 는 PROTOCOL.md §2.1 */
export class AiGlassError extends Error {
  constructor(public code: ErrorCode | string, message = '', public data: Record<string, unknown> = {}) {
    super(message ? `${code}: ${message}` : code);
    this.name = 'AiGlassError';
  }
}

// ── 토큰 저장 ────────────────────────────────────────────
export interface TokenStore {
  get(key: string): string | null | Promise<string | null>;
  set(key: string, token: string | null): void | Promise<void>;
}

export class MemoryTokenStore implements TokenStore {
  private m = new Map<string, string>();
  get(k: string) { return this.m.get(k) ?? null; }
  set(k: string, t: string | null) { if (t) this.m.set(k, t); else this.m.delete(k); }
}

/** 브라우저 localStorage (키 접두사 aiglass.token.) */
export class LocalStorageTokenStore implements TokenStore {
  get(k: string) { return globalThis.localStorage?.getItem('aiglass.token.' + k) ?? null; }
  set(k: string, t: string | null) {
    if (t) globalThis.localStorage?.setItem('aiglass.token.' + k, t);
    else globalThis.localStorage?.removeItem('aiglass.token.' + k);
  }
}

export interface PinRequest { digits: number; ttl_s: number; attemptsLeft?: number }
export type PinPrompt = (req: PinRequest) => Promise<string | null>;

/** 브라우저 기본 PIN 입력 (window.prompt). Node 는 '@aiglass/sdk/node' 의 terminalPin */
export const browserPin: PinPrompt = async (req) => {
  const p = (globalThis as { prompt?: (m: string) => string | null }).prompt;
  if (!p) throw new Error('PIN 입력 방법이 없습니다: connect({ onPin }) 를 지정하세요 (Node: import { terminalPin } from "@aiglass/sdk/node")');
  const extra = req.attemptsLeft !== undefined ? ` (남은 횟수 ${req.attemptsLeft})` : '';
  return p(`안경 화면에 보이는 ${req.digits}자리 PIN${extra}`);
};

export interface ConnectOptions {
  /** 기본: Node 는 환경변수 AIGLASS_URL, 없으면 ws://aiglass.local/sdk. 시뮬레이터는 SIM_URL */
  url?: string;
  app: { id: string; name: string; version?: string };
  permissions?: Permission[];
  tokenStore?: TokenStore;
  onPin?: PinPrompt;
  /** 연결 제한 시간(ms), 기본 10000 */
  timeout?: number;
}

type Handler<K extends EventName> = (ev: EventMap[K]) => void | Promise<void>;
type AnyHandler = (ev: { t: string; [k: string]: unknown }) => void | Promise<void>;
interface Pending { resolve: (m: Record<string, unknown>) => void; reject: (e: Error) => void }

/** 마이크 스트림: PCM S16 mono 16 kHz */
export class MicStream {
  readonly rate = 16000;
  private handlers: ((pcm: Int16Array) => void)[] = [];
  private queue: Int16Array[] = [];
  private waiters: ((v: IteratorResult<Int16Array>) => void)[] = [];
  private ended = false;
  constructor(private g: Glasses, public readonly stream: number) {}

  /** 콜백 방식 */
  onData(fn: (pcm: Int16Array) => void): this { this.handlers.push(fn); return this; }

  /** @internal */
  _push(pcm: Int16Array) {
    for (const h of this.handlers) h(pcm);
    const w = this.waiters.shift();
    if (w) w({ value: pcm, done: false });
    else if (this.queue.length < 256) this.queue.push(pcm);
  }

  /** @internal */
  _end() {
    if (this.ended) return;
    this.ended = true;
    for (const w of this.waiters.splice(0)) w({ value: undefined, done: true });
  }

  async stop(): Promise<void> {
    if (this.ended) return;
    this._end();
    this.g._dropMic(this.stream);
    try { await this.g.request('mic.stop'); } catch { /* 이미 끊김 */ }
  }

  /** for await (const pcm of mic) { … } */
  [Symbol.asyncIterator](): AsyncIterator<Int16Array> {
    return {
      next: () => {
        const v = this.queue.shift();
        if (v) return Promise.resolve({ value: v, done: false });
        if (this.ended) return Promise.resolve({ value: undefined, done: true });
        return new Promise((r) => this.waiters.push(r));
      },
      return: async () => { await this.stop(); return { value: undefined, done: true }; },
    };
  }
}

export class Glasses {
  url = '';
  app = { id: '', name: '', ver: '' };
  device: Partial<DeviceInfo> = {};
  granted: Permission[] = [];
  state: 'foreground' | 'background' = 'background';
  /** 연결이 끊기면 resolve */
  readonly closed: Promise<void>;

  private ws!: WebSocket;
  private nextId = 1;
  private pending = new Map<number, Pending>();
  private handlers = new Map<string, AnyHandler[]>();
  private mics = new Map<number, MicStream>();
  private earlyAudio = new Map<number, Int16Array[]>();
  private jpegBuf = new Map<number, Uint8Array>();
  private jpegLen = new Map<number, number>();
  private jpegDone = new Map<number, Uint8Array>();
  private jpegWait = new Map<number, (b: Uint8Array) => void>();
  private aiChunks = new Map<number, (s: string) => void>();
  private pinWait: ((m: PinRequest) => void) | null = null;
  private resolveClosed!: () => void;

  private constructor() {
    this.closed = new Promise((r) => (this.resolveClosed = r));
  }

  /** 연결 + 인증(필요하면 PIN 페어링). 토큰은 tokenStore 에 저장돼 다음부터 PIN 없이 연결됨 */
  static async connect(opts: ConnectOptions): Promise<Glasses> {
    const g = new Glasses();
    const env = (globalThis as { process?: { env?: Record<string, string | undefined> } }).process?.env;
    g.url = opts.url ?? env?.AIGLASS_URL ?? DEFAULT_URL;
    g.app = { id: opts.app.id, name: opts.app.name, ver: opts.app.version ?? '0.1.0' };
    const store = opts.tokenStore ?? (globalThis.localStorage ? new LocalStorageTokenStore() : new MemoryTokenStore());
    const key = `${g.url}|${g.app.id}`;
    await g.open(opts.timeout ?? 10000);

    const hello: Record<string, unknown> = { app: g.app, perms: opts.permissions ?? [] };
    const tok = await store.get(key);
    if (tok) hello.token = tok;
    const pinPromise = new Promise<PinRequest>((r) => (g.pinWait = r));
    const helloP = g.request('hello', hello);
    const first = await Promise.race([helloP.then((m) => ({ kind: 'welcome' as const, m })), pinPromise.then((p) => ({ kind: 'pin' as const, p }))]);
    let welcome: Record<string, unknown>;
    if (first.kind === 'welcome') welcome = first.m;
    else {
      helloP.catch(() => {});
      const ask = opts.onPin ?? browserPin;
      let req: PinRequest = first.p;
      for (;;) {
        const pin = await ask(req);
        if (pin == null) { g.close(); throw new AiGlassError('unauthorized', 'PIN 입력 취소'); }
        try { welcome = await g.request('pair', { pin: String(pin).trim() }); break; }
        catch (e) {
          if (e instanceof AiGlassError && e.code === 'bad_pin') { req = { ...req, attemptsLeft: e.data.attempts_left as number }; continue; }
          g.close();
          throw e;
        }
      }
    }
    if (typeof welcome.token === 'string') await store.set(key, welcome.token);
    g.device = (welcome.device as DeviceInfo) ?? {};
    g.granted = (welcome.granted as Permission[]) ?? [];
    g.state = (welcome.state as 'foreground' | 'background') ?? 'background';
    return g;
  }

  private open(timeout: number): Promise<void> {
    return new Promise((resolve, reject) => {
      let ws: WebSocket;
      try { ws = new WebSocket(this.url); } catch (e) { reject(e); return; }
      ws.binaryType = 'arraybuffer';
      this.ws = ws;
      const timer = setTimeout(() => { ws.close(); reject(new Error(`연결 시간 초과: ${this.url}`)); }, timeout);
      ws.onopen = () => { clearTimeout(timer); resolve(); };
      ws.onerror = () => { clearTimeout(timer); reject(new Error(`연결 실패: ${this.url} (안경과 같은 Wi-Fi 인지, 시뮬레이터가 켜져 있는지 확인)`)); };
      ws.onmessage = (e) => this.onMessage(e.data);
      ws.onclose = (e) => this.onClose(e.code, e.reason);
    });
  }

  close(): void { try { this.ws?.close(); } catch { /* */ } }

  // ── 이벤트 ──
  on<K extends EventName>(event: K, fn: Handler<K>): () => void;
  on(event: '*', fn: AnyHandler): () => void;
  on(event: string, fn: AnyHandler): () => void {
    const a = this.handlers.get(event) ?? [];
    a.push(fn);
    this.handlers.set(event, a);
    return () => this.off(event, fn);
  }
  off(event: string, fn: AnyHandler): void {
    const a = this.handlers.get(event);
    if (a) this.handlers.set(event, a.filter((h) => h !== fn));
  }
  private emit(t: string, m: { t: string; [k: string]: unknown }) {
    for (const h of [...(this.handlers.get(t) ?? []), ...(this.handlers.get('*') ?? [])]) {
      try {
        const r = h(m);
        if (r && typeof (r as Promise<void>).catch === 'function') (r as Promise<void>).catch((e) => console.error(`[aiglass] '${t}' 처리기 오류`, e));
      } catch (e) { console.error(`[aiglass] '${t}' 처리기 오류`, e); }
    }
  }

  // ── 송수신 ──
  /** 저수준 요청: 결과 필드 또는 AiGlassError */
  request(t: string, fields: Record<string, unknown> = {}): Promise<Record<string, unknown>> {
    const id = this.nextId++;
    return new Promise((resolve, reject) => {
      if (!this.ws || this.ws.readyState !== 1) { reject(new Error('연결이 끊겼습니다')); return; }
      this.pending.set(id, { resolve, reject });
      this.ws.send(JSON.stringify({ v: PROTO, t, id, ...fields }));
    });
  }

  private onMessage(data: unknown) {
    if (typeof data !== 'string') { this.onBinary(new Uint8Array(data as ArrayBuffer)); return; }
    let m: { t: string; id?: number; [k: string]: unknown };
    try { m = JSON.parse(data); } catch { return; }
    if ((m.t === 'ok' || m.t === 'err' || m.t === 'welcome') && m.id !== undefined && this.pending.has(m.id)) {
      const p = this.pending.get(m.id)!;
      this.pending.delete(m.id);
      if (m.t === 'err') p.reject(new AiGlassError(String(m.code ?? 'internal'), String(m.msg ?? ''), m));
      else p.resolve(m);
      return;
    }
    switch (m.t) {
      case 'pair.pin': this.pinWait?.({ digits: Number(m.digits ?? 6), ttl_s: Number(m.ttl_s ?? 60) }); this.pinWait = null; return;
      case 'lifecycle': this.state = m.state as 'foreground' | 'background'; break;
      case 'ai.chunk': this.aiChunks.get(m.req as number)?.(String(m.text ?? '')); break;
      case 'mic.stopped': for (const s of this.mics.values()) s._end(); this.mics.clear(); break;
    }
    this.emit(m.t, m);
  }

  private onBinary(b: Uint8Array) {
    if (b.length < 8) return;
    const dv = new DataView(b.buffer, b.byteOffset, b.byteLength);
    const kind = b[0], flags = b[1], stream = dv.getUint16(2, true), seq = dv.getUint32(4, true);
    const payload = b.subarray(8);
    if (kind === KIND_AUDIO) {
      const pcm = new Int16Array(payload.byteLength >> 1);
      new Uint8Array(pcm.buffer).set(payload.subarray(0, pcm.byteLength));
      const s = this.mics.get(stream);
      if (s) s._push(pcm);
      else { const e = this.earlyAudio.get(stream) ?? []; if (e.length < 64) e.push(pcm); this.earlyAudio.set(stream, e); }
    } else if (kind === KIND_JPEG) {
      let buf = this.jpegBuf.get(stream);
      if (flags & FLAG_FIRST || !buf) { buf = new Uint8Array(Math.max(this.jpegLen.get(stream) ?? 0, seq + payload.length)); }
      if (buf.length < seq + payload.length) { const nb = new Uint8Array(seq + payload.length); nb.set(buf); buf = nb; }
      buf.set(payload, seq);
      this.jpegBuf.set(stream, buf);
      if (flags & FLAG_LAST) {
        this.jpegBuf.delete(stream);
        const out = buf.subarray(0, seq + payload.length);
        const w = this.jpegWait.get(stream);
        if (w) { this.jpegWait.delete(stream); w(out); } else this.jpegDone.set(stream, out);
      }
    }
  }

  private onClose(code: number, reason: string) {
    const err = new Error(`연결 끊김 (${code}${reason ? ' ' + reason : ''})`);
    for (const p of this.pending.values()) p.reject(err);
    this.pending.clear();
    for (const s of this.mics.values()) s._end();
    this.mics.clear();
    this.emit('close', { t: 'close', code, reason });
    this.resolveClosed();
  }

  /** @internal */
  _dropMic(stream: number) { this.mics.delete(stream); }

  // ── 화면 ──
  /** 페이지 전체 교체. 반환 shown = 지금 보이는지, layout = text 요소별 줄 수 */
  async render(page: Page | Element[]): Promise<RenderResult> {
    const p: Page = Array.isArray(page) ? { elements: page } : page;
    const f: Record<string, unknown> = { elements: p.elements };
    if (p.focus !== undefined) f.focus = p.focus;
    if (p.menu?.length) f.menu = p.menu;
    if (p.raw) f.raw = true;
    return toResult(await this.request('display.render', f));
  }

  /** 요소 일부 변경(깜빡임 없음). 여러 개는 배열로 — 한 번에 반영 */
  async update(set: ElementUpdate | ElementUpdate[], opts: { focus?: string | null; menu?: MenuItem[]; raw?: boolean } = {}): Promise<RenderResult> {
    return toResult(await this.request('display.update', { set: Array.isArray(set) ? set : [set], ...opts }));
  }

  async clear(): Promise<void> { await this.request('display.clear'); }

  // ── 생명주기 ──
  /** 화면 가져오기. awake 'always' = 앱이 켜져 있는 동안 화면 유지(텔레프롬프터·자막) */
  async launch(opts: { awake?: 'auto' | 'always' } = {}): Promise<'foreground'> {
    await this.request('app.launch', { awake: opts.awake ?? 'auto' });
    this.state = 'foreground';
    return 'foreground';
  }
  async exit(): Promise<void> { await this.request('app.exit'); this.state = 'background'; }

  // ── 장치 ──
  async info(): Promise<DeviceStatus> {
    const { t: _t, id: _id, ...rest } = await this.request('device.info');
    return rest as unknown as DeviceStatus;
  }
  async notify(n: { title: string; body?: string; ms?: number }): Promise<void> {
    await this.request('notify', { title: n.title, body: n.body ?? '', ms: n.ms ?? 4000 });
  }
  /** 대시보드 위젯 한 줄(≤ 20자). '' = 지움 */
  async widget(text: string): Promise<void> { await this.request('dashboard.widget', { text }); }
  async sound(name: 'start' | 'ok' | 'error' | 'tick'): Promise<void> { await this.request('sound.play', { name }); }

  /** 마이크 시작 (권한 mic, foreground). `for await (const pcm of mic)` 또는 `mic.onData(fn)` */
  async micStart(opts: { frameMs?: 20 | 40 | 100 } = {}): Promise<MicStream> {
    const r = await this.request('mic.start', { frame_ms: opts.frameMs ?? 40 });
    const s = new MicStream(this, r.stream as number);
    this.mics.set(s.stream, s);
    for (const pcm of this.earlyAudio.get(s.stream) ?? []) s._push(pcm);
    this.earlyAudio.delete(s.stream);
    return s;
  }

  /** 사진 한 장 → JPEG 바이트. 촬영 LED·셔터음은 안경이 강제로 켬 */
  async capture(opts: { maxSide?: number; quality?: number } = {}): Promise<Uint8Array> {
    const r = await this.request('camera.capture', { max_side: opts.maxSide ?? 1024, quality: opts.quality ?? 12 });
    const stream = r.stream as number;
    this.jpegLen.set(stream, r.bytes as number);
    const done = this.jpegDone.get(stream);
    if (done) { this.jpegDone.delete(stream); return done; }
    return new Promise((resolve, reject) => {
      const timer = setTimeout(() => { this.jpegWait.delete(stream); reject(new AiGlassError('internal', '사진 수신 시간 초과')); }, 15000);
      this.jpegWait.set(stream, (b) => { clearTimeout(timer); resolve(b); });
    });
  }

  async imuStart(hz = 10): Promise<void> { await this.request('imu.start', { hz }); }
  async imuStop(): Promise<void> { await this.request('imu.stop'); }

  /** 안경 내장 Claude 에게 질문 (권한 ai). onChunk 로 스트리밍 조각 */
  async ask(q: string, opts: { photo?: boolean; onChunk?: (s: string) => void } = {}): Promise<string> {
    const id = this.nextId;
    if (opts.onChunk) this.aiChunks.set(id, opts.onChunk);
    try { return String((await this.request('ai.ask', { q, photo: opts.photo ?? false })).answer ?? ''); }
    finally { this.aiChunks.delete(id); }
  }

  async ping(): Promise<number> { return Number((await this.request('ping')).time); }
}

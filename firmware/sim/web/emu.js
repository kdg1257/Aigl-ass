/*
 * AiGlass 브라우저 에뮬레이터 (WS4)
 * aiglass.wasm = 실제 펌웨어 C 코드 (상태머신, 화면, hud_gfx, Claude 요청·SSE 해석).
 * 이 파일 = 기기의 app_ctrl.c + BSP 역할: 입력, 마이크, 카메라, HTTP, 소리, 화면 출력.
 */
'use strict';

// app_sm.h 의 app_in_t 순서와 같아야 함
const IN = { TAP: 0, DOUBLE: 1, LONG_START: 2, LONG_END: 3, SWIPE_FWD: 4, SWIPE_BACK: 5, HEAD_UP: 6, HEAD_DOWN: 7,
  WORN: 8, REMOVED: 9, BATT_LOW: 10, BATT_CRIT: 11, CHARGING: 12, WIFI_UP: 13, WIFI_DOWN: 14, CFG_CHANGED: 15,
  OTA_AVAIL: 16, POWER_OFF_REQ: 17, SETUP_STARTED: 18, SETUP_STOPPED: 19, TIME_SYNCED: 20, OTA_PROGRESS: 21,
  REC_DONE: 22, PHOTO_DONE: 23, PHOTO_FAIL: 24, STT_DONE: 25, AI_TEXT: 26, AI_DONE: 27, FAIL: 28, MIC_LEVEL: 29,
  TEMP: 30, BATT: 31, APP_START: 32, APP_END: 33, APP_DIRTY: 34, OVERLAY: 35 };
const IN_NAME = Object.fromEntries(Object.entries(IN).map(([k, v]) => [v, k]));
const ST_APP = 17;
const SDK_EVT = { 0: 'tap', 1: 'double', 2: 'long_start', 3: 'long_end', 4: 'swipe_fwd', 5: 'swipe_back', 6: 'head_up', 7: 'head_down' };

const DEFAULT_CFG = {
  'wifi.0.ssid': 'EmuWiFi', 'disp.bright': '128', 'aud.vol': '50', 'disp.mode': 'binocular',
  'ai.model': 'claude-opus-5-5', 'ai.effort': 'low', 'stt.provider': 'openai', 'stt.lang': 'ko', 'tts.provider': 'none',
  'disp.L.dx': '0', 'disp.L.dy': '0', 'disp.R.dx': '0', 'disp.R.dy': '0', 'disp.L.rot': '0', 'disp.R.rot': '0',
};
const LS_KEY = 'aiglass.emu.cfg';

let W = null;            // wasm exports
let mem8 = () => new Uint8Array(W.memory.buffer);
const enc = new TextEncoder(), dec = new TextDecoder();
const $ = id => document.getElementById(id);
const now = () => (performance.now() >>> 0);

// ── 로그 ──────────────────────────────────────────
function log(msg, cls) {
  const el = $('log');
  const t = new Date().toLocaleTimeString('ko-KR', { hour12: false });
  el.textContent = `${t} ${msg}\n` + el.textContent.slice(0, 20000);
  if (cls === 'err') console.warn(msg); else console.log(msg);
}

// ── C 문자열 도우미 ────────────────────────────────
function cstr(p) { if (!p) return ''; const m = mem8(); let e = p; while (m[e]) e++; return dec.decode(m.subarray(p, e)); }
function allocBytes(bytes) { const p = W.emu_alloc(bytes.length + 1); mem8().set(bytes, p); mem8()[p + bytes.length] = 0; return p; }
function allocStr(s) { return allocBytes(enc.encode(s)); }
function withStr(s, fn) { if (s == null) return fn(0); const p = allocStr(s); try { return fn(p); } finally { W.emu_free(p); } }

// ── 설정 ──────────────────────────────────────────
let cfg = {};
function loadCfg() {
  try { cfg = Object.assign({}, DEFAULT_CFG, JSON.parse(localStorage.getItem(LS_KEY) || '{}')); } catch { cfg = { ...DEFAULT_CFG }; }
}
function saveCfg() { localStorage.setItem(LS_KEY, JSON.stringify(cfg)); }
function pushCfg(k, v) { cfg[k] = v; withStr(k, kp => withStr(v, vp => W.emu_cfg_set(kp, vp))); }
function pushAllCfg() { for (const [k, v] of Object.entries(cfg)) pushCfg(k, String(v)); }

// ── 상태 ──────────────────────────────────────────
const dev = {
  wifi: true, batt: 76, charging: false, temp: 41, worn: true, battLowSent: false, battCritSent: false,
  bright: 128, vol: 50, mode: 0, eye: [{ dx: 0, dy: 0, rot: 0 }, { dx: 0, dy: 0, rot: 0 }],
  poweredOff: false,
};
function fakeMode() { return $('opt-fake').checked; }

function post(inp, value = 0, pad = 0, job = 0, text = null) {
  if (!W || dev.poweredOff) return;
  withStr(text, tp => W.emu_event(inp, value | 0, pad | 0, job >>> 0, tp, now()));
  if (inp <= IN.HEAD_DOWN) log(`입력 ${IN_NAME[inp]}${pad ? ' pad' + pad : ''}`);
}

// ── 소리 (BSP 효과음 대신 WebAudio) ─────────────────
let actx = null;
function audioCtx() { if (!actx) actx = new (window.AudioContext || window.webkitAudioContext)(); if (actx.state === 'suspended') actx.resume(); return actx; }
const SOUNDS = { start: [[880, 0.07]], ok: [[660, 0.06], [990, 0.09]], error: [[300, 0.12], [200, 0.18]],
  shutter: [[1500, 0.03], [0, 0.03], [1100, 0.04]], boot: [[523, 0.08], [659, 0.08], [784, 0.12]] };
function playSound(name) {
  const seq = SOUNDS[name]; if (!seq) return;
  try {
    const ctx = audioCtx(); let t = ctx.currentTime;
    for (const [f, d] of seq) {
      if (f) {
        const o = ctx.createOscillator(), g = ctx.createGain();
        o.type = 'square'; o.frequency.value = f;
        g.gain.setValueAtTime(0.0001, t); g.gain.exponentialRampToValueAtTime(0.08 * dev.vol / 80 + 0.0001, t + 0.005);
        g.gain.exponentialRampToValueAtTime(0.0001, t + d);
        o.connect(g).connect(ctx.destination); o.start(t); o.stop(t + d + 0.02);
      }
      t += d;
    }
  } catch (e) { /* 오디오 막힘 — 무시 */ }
}

// ── 화면 출력 (SSD1306 2개) ────────────────────────
const SCALE = 4;
let lastFb = new Uint8Array(1024);
let flashUntil = 0;
function drawEye(canvas, fb, eye, on) {
  const ctx = canvas.getContext('2d');
  ctx.save();
  ctx.fillStyle = '#000'; ctx.fillRect(0, 0, canvas.width, canvas.height);
  if (on) {
    if (eye.rot === 180) { ctx.translate(canvas.width, canvas.height); ctx.rotate(Math.PI); }
    const a = 0.25 + 0.75 * Math.min(1, dev.bright / 200);
    ctx.fillStyle = `rgba(61,255,122,${a})`;
    ctx.shadowColor = `rgba(61,255,122,${a * 0.8})`; ctx.shadowBlur = 6;
    for (let y = 0; y < 64; y++) {
      for (let x = 0; x < 128; x++) {
        if (fb[(y >> 3) * 128 + x] & (1 << (y & 7))) {
          const px = (x + eye.dx) * SCALE, py = (y + eye.dy) * SCALE;
          ctx.fillRect(px, py, SCALE - 1, SCALE - 1);
        }
      }
    }
  }
  ctx.restore();
}
function render() {
  if (!W) return;
  const d = new Date();
  const p = W.emu_render(1, d.getFullYear(), d.getMonth() + 1, d.getDate(), d.getDay(), d.getHours(), d.getMinutes(), d.getSeconds(), dev.wifi ? -55 : 0);
  lastFb = mem8().slice(p, p + 1024);
  const on = !dev.poweredOff && W.emu_screen_on() === 1;
  const flash = performance.now() < flashUntil;
  for (const [i, id] of [[0, 'eyeL'], [1, 'eyeR']].map(([i, id]) => [i, id])) {
    const show = on && (dev.mode === 0 || dev.mode === i + 1);
    drawEye($(id), lastFb, dev.eye[i], show);
    $(id).classList.toggle('flash', flash);
  }
  if ($('opt-fused').checked) {
    const c = $('fused'), ctx = c.getContext('2d');
    ctx.fillStyle = '#000'; ctx.fillRect(0, 0, c.width, c.height);
    ctx.globalCompositeOperation = 'lighter'; ctx.globalAlpha = 0.6;
    ctx.drawImage($('eyeL'), 0, 0); ctx.drawImage($('eyeR'), 0, 0);
    ctx.globalCompositeOperation = 'source-over'; ctx.globalAlpha = 1;
  }
}

// ── 마이크 (16 kHz mono) ──────────────────────────
const mic = { stream: null, ctx: null, node: null, src: null, chunks: [], rate: 48000, job: 0, start: 0, active: false, pcm: null, timer: 0, levelAt: 0 };
async function micOpen() {
  if (mic.stream) return true;
  try {
    mic.stream = await navigator.mediaDevices.getUserMedia({ audio: { channelCount: 1, echoCancellation: true, noiseSuppression: true } });
  } catch (e) { log('마이크 권한 없음: ' + e.message, 'err'); return false; }
  mic.ctx = audioCtx();
  mic.rate = mic.ctx.sampleRate;
  const code = `class R extends AudioWorkletProcessor { process(i) { const c = i[0] && i[0][0]; if (c) this.port.postMessage(c.slice(0)); return true; } } registerProcessor('rec', R);`;
  await mic.ctx.audioWorklet.addModule(URL.createObjectURL(new Blob([code], { type: 'application/javascript' })));
  mic.src = mic.ctx.createMediaStreamSource(mic.stream);
  mic.node = new AudioWorkletNode(mic.ctx, 'rec');
  mic.node.port.onmessage = e => {
    if (!mic.active) return;
    const c = e.data; mic.chunks.push(c);
    const t = performance.now();
    if (t - mic.levelAt > 100) {
      mic.levelAt = t;
      let s = 0; for (let i = 0; i < c.length; i++) s += c[i] * c[i];
      const lv = Math.min(100, Math.round(Math.sqrt(s / c.length) * 400));
      $('mic-meter').firstElementChild.style.width = lv + '%';
      post(IN.MIC_LEVEL, lv);
    }
  };
  mic.src.connect(mic.node);
  return true;
}
async function micStart(job) {
  mic.job = job; mic.start = performance.now(); mic.chunks = []; mic.pcm = null; mic.active = true;
  clearTimeout(mic.timer);
  mic.timer = setTimeout(() => { if (mic.active && mic.job === job) micStop(); }, 15000);   // 최대 15초
  const ok = await micOpen();
  if (!ok && !fakeMode()) { mic.active = false; post(IN.FAIL, 0, 0, job, '마이크 권한 없음'); }
}
function micStop() {
  if (!mic.active) return;
  mic.active = false; clearTimeout(mic.timer);
  $('mic-meter').firstElementChild.style.width = '0';
  const ms = Math.round(performance.now() - mic.start);
  // 16 kHz 로 줄이기 (단순 평균)
  const n = mic.chunks.reduce((a, c) => a + c.length, 0);
  const all = new Float32Array(n); let o = 0; for (const c of mic.chunks) { all.set(c, o); o += c.length; }
  const ratio = mic.rate / 16000, outN = Math.floor(n / ratio), pcm = new Int16Array(outN);
  for (let i = 0; i < outN; i++) {
    const a = Math.floor(i * ratio), b = Math.min(n, Math.floor((i + 1) * ratio)); let s = 0;
    for (let j = a; j < b; j++) s += all[j];
    pcm[i] = Math.max(-32768, Math.min(32767, (s / Math.max(1, b - a)) * 32767));
  }
  mic.pcm = pcm;
  post(IN.REC_DONE, ms, 0, mic.job);
}
function wavBlob(pcm) {
  const buf = new ArrayBuffer(44 + pcm.length * 2), v = new DataView(buf);
  const w = (o, s) => { for (let i = 0; i < s.length; i++) v.setUint8(o + i, s.charCodeAt(i)); };
  w(0, 'RIFF'); v.setUint32(4, 36 + pcm.length * 2, true); w(8, 'WAVE'); w(12, 'fmt ');
  v.setUint32(16, 16, true); v.setUint16(20, 1, true); v.setUint16(22, 1, true); v.setUint32(24, 16000, true);
  v.setUint32(28, 32000, true); v.setUint16(32, 2, true); v.setUint16(34, 16, true); w(36, 'data'); v.setUint32(40, pcm.length * 2, true);
  new Int16Array(buf, 44).set(pcm);
  return new Blob([buf], { type: 'audio/wav' });
}

// ── 카메라 ─────────────────────────────────────────
const cam = { stream: null, jpeg: null, job: 0 };
async function camOpen() {
  if (cam.stream) return true;
  try {
    cam.stream = await navigator.mediaDevices.getUserMedia({ video: { width: { ideal: 1280 }, height: { ideal: 720 } } });
    $('cam').srcObject = cam.stream; $('btn-cam').textContent = '웹캠 끄기';
    await new Promise(r => { if ($('cam').readyState >= 2) r(); else $('cam').onloadeddata = r; });
    return true;
  } catch (e) { log('웹캠 없음/권한 없음: ' + e.message + ' → 테스트 사진 사용', 'err'); return false; }
}
function camClose() { if (cam.stream) { cam.stream.getTracks().forEach(t => t.stop()); cam.stream = null; $('cam').srcObject = null; $('btn-cam').textContent = '웹캠 켜기'; } }
function loadImage(src) { return new Promise((res, rej) => { const i = new Image(); i.onload = () => res(i); i.onerror = rej; i.src = src; }); }
async function capture(job, maxSide) {
  cam.job = job; cam.jpeg = null;
  flashUntil = performance.now() + 400;   // 촬영 LED 대신 테두리 깜박임
  try {
    let srcEl, sw, sh;
    if (!$('opt-testphoto').checked && await camOpen()) { srcEl = $('cam'); sw = srcEl.videoWidth; sh = srcEl.videoHeight; }
    else { srcEl = await loadImage('test_photo.jpg'); sw = srcEl.naturalWidth; sh = srcEl.naturalHeight; }
    const k = Math.min(1, maxSide / Math.max(sw, sh));
    const c = document.createElement('canvas'); c.width = Math.round(sw * k); c.height = Math.round(sh * k);
    c.getContext('2d').drawImage(srcEl, 0, 0, c.width, c.height);
    const blob = await new Promise(r => c.toBlob(r, 'image/jpeg', 0.8));
    cam.jpeg = new Uint8Array(await blob.arrayBuffer());
    log(`사진 ${c.width}×${c.height}, ${(cam.jpeg.length / 1024).toFixed(0)} KB`);
    post(IN.PHOTO_DONE, 0, 0, job);
  } catch (e) { log('촬영 실패: ' + e.message, 'err'); post(IN.PHOTO_FAIL, 0, 0, job, '카메라 오류'); }
}

// ── 음성인식 (OpenAI) ──────────────────────────────
async function transcribe(pcm) {
  if (fakeMode()) { await sleep(400); return { text: $('fake-say').value }; }
  if (!dev.wifi) return { err: '네트워크 연결 안 됨' };
  const key = cfg['stt.key']; if (!key) return { err: 'STT 키 필요' };
  if (!pcm || pcm.length < 16000 * 0.3) return { err: '말소리를 못 들었어요' };
  const fd = new FormData();
  fd.append('file', wavBlob(pcm), 'audio.wav');
  fd.append('model', cfg['stt.model'] || 'gpt-4o-mini-transcribe');
  fd.append('language', cfg['stt.lang'] || 'ko');
  fd.append('response_format', 'json');
  try {
    const r = await fetch('https://api.openai.com/v1/audio/transcriptions', { method: 'POST', headers: { Authorization: 'Bearer ' + key }, body: fd });
    if (!r.ok) { log(`STT HTTP ${r.status} ${await r.text()}`, 'err'); return { err: r.status === 401 ? 'STT 키 오류' : r.status === 429 ? 'STT 한도 초과' : '음성인식 오류' }; }
    const j = await r.json();
    return { text: (j.text || '').trim() };
  } catch (e) { log('STT 네트워크: ' + e.message, 'err'); return { err: '네트워크 연결 안 됨' }; }
}
const sleep = ms => new Promise(r => setTimeout(r, ms));

// ── Claude (요청 본문·헤더·스트림 해석은 C, fetch만 JS) ──
let askToken = 0, askAbort = null;
function fakeAnswer(q, photo) {
  if (photo) return '빨간 머그컵이에요. 커피가 반쯤 남아 있고, 왼쪽에 메모지가 보여요.';
  if (/날씨/.test(q)) return '지금 서울은 맑고 영하 2도예요. 오후에 바람이 강해지니 목도리를 챙기세요.';
  if (/에스프레소/.test(q)) return '에스프레소는 곱게 간 원두에 뜨거운 물을 9기압 정도로 25초쯤 통과시켜 뽑은 진한 커피예요. 위에 크레마라는 갈색 거품이 생기고, 라떼와 카푸치노의 바탕이 돼요. 쓴맛이 강하면 분쇄를 굵게, 시큼하면 곱게 조절해 보세요.';
  return '네, 듣고 있어요. 지금은 에뮬레이터의 가짜 답변이에요. 설정에 API 키를 넣으면 Claude가 실제로 답해요.';
}
function fakeSse(text) {   // 실제 API와 같은 모양의 SSE → C 파서를 그대로 통과
  const ev = (t, d) => `event: ${t}\ndata: ${JSON.stringify(d)}\n\n`;
  const out = [ev('message_start', { type: 'message_start', message: { id: 'msg_emu', role: 'assistant', content: [] } }),
    ev('content_block_start', { type: 'content_block_start', index: 0, content_block: { type: 'text', text: '' } })];
  for (const part of text.match(/.{1,6}/gsu)) out.push(ev('content_block_delta', { type: 'content_block_delta', index: 0, delta: { type: 'text_delta', text: part } }));
  out.push(ev('content_block_stop', { type: 'content_block_stop', index: 0 }),
    ev('message_delta', { type: 'message_delta', delta: { stop_reason: 'end_turn' } }), ev('message_stop', { type: 'message_stop' }));
  return out;
}
function feed(bytes) { const p = allocBytes(bytes); try { return W.emu_claude_feed(p, bytes.length); } finally { W.emu_free(p); } }

async function ask(job, useAudio, usePhoto, question) {
  const stale = () => W.emu_job() !== job;
  if (useAudio) {
    const r = await transcribe(mic.pcm);
    if (stale()) return;
    if (r.err) { post(IN.FAIL, 0, 0, job, r.err); return; }
    if (!r.text) { post(IN.FAIL, 0, 0, job, '말소리를 못 들었어요'); return; }
    question = r.text;
    post(IN.STT_DONE, 0, 0, job, question);
    log('인식: ' + question);
  }
  if (!fakeMode() && !dev.wifi) { post(IN.FAIL, 0, 0, job, '네트워크 연결 안 됨'); return; }
  const jpeg = usePhoto ? cam.jpeg : null;
  const token = ++askToken;
  let ok;
  const jp = jpeg ? allocBytes(jpeg) : 0;
  const dummyKey = fakeMode() && !cfg['ai.key'];
  if (dummyKey) pushCfg('ai.key', 'emu-fake');   // 가짜 모드: 키 확인만 통과 (요청은 안 나감)
  try { ok = withStr(question || '', qp => W.emu_claude_begin(job, qp, jp, jpeg ? jpeg.length : 0)); }
  catch (e) { log('요청 준비 실패: ' + e.message, 'err'); ok = 0; }
  finally { if (jp) W.emu_free(jp); if (dummyKey) pushCfg('ai.key', ''); }
  if (!ok) return;
  addQA(question, jpeg);
  const finish = (netOk, status) => { if (token === askToken) W.emu_claude_finish(netOk ? 1 : 0, status); };

  if (fakeMode()) {
    for (const chunk of fakeSse(fakeAnswer(question || '', !!jpeg))) {
      await sleep(60);
      if (token !== askToken) return;
      if (feed(enc.encode(chunk))) break;
    }
    finish(true, 200);
    return;
  }
  const headers = { 'anthropic-dangerous-direct-browser-access': 'true' };
  for (let i = 0; i < W.emu_claude_hdr_count(); i++) headers[cstr(W.emu_claude_hdr_name(i))] = cstr(W.emu_claude_hdr_value(i));
  const body = mem8().slice(W.emu_claude_body(), W.emu_claude_body() + W.emu_claude_body_len());
  askAbort = new AbortController();
  const timer = setTimeout(() => askAbort.abort(), 60000);
  log(`Claude 요청 ${(body.length / 1024).toFixed(0)} KB (${cfg['ai.model'] || 'claude-opus-5-5'}, effort ${cfg['ai.effort'] || 'low'})`);
  try {
    const r = await fetch(cstr(W.emu_claude_url()), { method: 'POST', headers, body, signal: askAbort.signal });
    const reader = r.body.getReader();
    for (;;) {
      const { value, done } = await reader.read();
      if (done || token !== askToken) break;
      if (feed(value)) { askAbort.abort(); break; }
    }
    if (r.status !== 200) log(`Claude HTTP ${r.status}`, 'err');
    finish(true, r.status);
  } catch (e) {
    if (e.name !== 'AbortError') log('Claude 네트워크: ' + e.message, 'err');
    finish(false, 0);
  } finally { clearTimeout(timer); }
}
function addQA(q, photo) {
  const d = document.createElement('div');
  d.innerHTML = `<span class="q"></span>`;
  d.firstChild.textContent = (photo ? '📷 ' : '') + 'Q. ' + (q || '');
  $('qa').prepend(d);
  while ($('qa').children.length > 5) $('qa').lastChild.remove();
}

// ── SDK (WS5 개발 서버 /glass 중계) ──────────────────
const sdk = { ws: null, overlay: false, fg: false };
function b64ToBytes(b) { const s = atob(b); const u = new Uint8Array(s.length); for (let i = 0; i < s.length; i++) u[i] = s.charCodeAt(i); return u; }
function sdkSend(o) { if (sdk.ws && sdk.ws.readyState === 1) sdk.ws.send(JSON.stringify(o)); }
function sdkConnect() {
  if (sdk.ws) { sdk.ws.close(); return; }
  const url = $('sdk-url').value;
  let ws;
  try { ws = new WebSocket(url); } catch (e) { log('SDK 주소 오류: ' + e.message, 'err'); return; }
  sdk.ws = ws;
  ws.onopen = () => { log('SDK 서버 연결: ' + url); $('sdk-badge').hidden = false; $('btn-sdk').textContent = '끊기'; sdkSend({ t: 'hello', v: 1, emu: true }); };
  ws.onclose = () => {
    log('SDK 서버 연결 끊김'); sdk.ws = null; $('sdk-badge').hidden = true; $('btn-sdk').textContent = '연결';
    W.emu_set_apps(0); W.emu_set_widget(0, 0); W.emu_set_widget(1, 0);
    if (sdk.overlay) { sdk.overlay = false; W.emu_set_overlay(0, now()); }
    post(IN.APP_END);
  };
  ws.onerror = () => log('SDK 서버에 연결할 수 없음 (개발 서버가 켜져 있나요?)', 'err');
  ws.onmessage = e => {
    let m; try { m = JSON.parse(e.data); } catch { return; }
    switch (m.t) {
      case 'apps': W.emu_set_apps(m.names.length); m.names.forEach((n, i) => withStr(n, p => W.emu_set_app_name(i, p))); break;
      case 'widget': withStr(m.text || null, p => W.emu_set_widget(m.slot | 0, p)); break;
      case 'want_fg': post(IN.APP_START); break;
      case 'frame': mem8().set(b64ToBytes(m.fb).subarray(0, 1024), W.emu_app_fb()); post(IN.APP_DIRTY); break;
      case 'exit': post(IN.APP_END); break;
      case 'keep_awake': W.emu_set_keep_awake(m.on ? 1 : 0); break;
      case 'overlay':
        if (m.fb) {
          mem8().set(b64ToBytes(m.fb).subarray(0, 1024), W.emu_overlay_fb());
          mem8().set(m.mask ? b64ToBytes(m.mask).subarray(0, 1024) : new Uint8Array(1024), W.emu_overlay_mask());
        }
        sdk.overlay = !!m.fb; W.emu_set_overlay(sdk.overlay ? 1 : 0, now());
        break;
    }
  };
}

// ── wasm 가져오기 (C ops → JS) ─────────────────────
const imports = {
  env: {
    js_log: (lv, p) => log('[fw] ' + cstr(p), lv === 0 ? 'err' : ''),
    js_mic_start: job => { micStart(job); },
    js_mic_stop: () => micStop(),
    js_capture: (job, max) => { capture(job, max); },
    js_ask: (job, a, p, q) => { ask(job, !!a, !!p, q ? cstr(q) : null).catch(e => { log('질문 처리 오류: ' + e.message, 'err'); post(IN.FAIL, 0, 0, job, '내부 오류'); }); },
    js_cancel: () => { askToken++; if (askAbort) askAbort.abort(); if (mic.active) { mic.active = false; clearTimeout(mic.timer); } },
    js_sound: p => playSound(cstr(p)),
    js_speak: p => {
      if (!('speechSynthesis' in window)) return;
      const u = new SpeechSynthesisUtterance(cstr(p)); u.lang = 'ko-KR'; u.volume = Math.min(1, dev.vol / 80);
      speechSynthesis.cancel(); speechSynthesis.speak(u);
    },
    js_screen: on => log(on ? '화면 켜짐' : '화면 꺼짐'),
    js_brightness: v => { dev.bright = v; },
    js_volume: v => { dev.vol = v; },
    js_cfg_saved: (k, v) => { cfg[cstr(k)] = cstr(v); saveCfg(); applyDispCfg(); log(`설정 저장 ${cstr(k)} = ${cstr(v)}`); },
    js_eye: (e, dx, dy, rot) => { dev.eye[e] = { dx, dy, rot }; },
    js_disp_mode: m => { dev.mode = m; },
    js_setup: on => { if (on) setTimeout(() => post(IN.SETUP_STARTED), 600); log(on ? '설정 모드 (실제 기기는 SoftAP + 설정 웹. 여기서는 오른쪽 패널이 설정 웹 역할)' : '설정 모드 끝'); },
    js_ota: () => { let p = 0; const t = setInterval(() => { p += 10; post(IN.OTA_PROGRESS, p); if (p >= 100) { clearInterval(t); setTimeout(reboot, 800); } }, 400); },
    js_power_off: () => { dev.poweredOff = true; $('off-overlay').hidden = false; log('전원 꺼짐'); },
    js_transcribe: job => {
      transcribe(mic.pcm).then(r => {
        if (W.emu_job() !== job) return;
        if (r.err) post(IN.FAIL, 0, 0, job, r.err); else post(IN.STT_DONE, 0, 0, job, r.text);
      });
    },
    js_app_input: (inp, pad) => { if (inp <= IN.HEAD_DOWN) sdkSend({ t: 'input', evt: SDK_EVT[inp], pad }); },
    js_app_launch: i => sdkSend({ t: 'launch', i }),
  },
  wasi_snapshot_preview1: new Proxy({}, { get: (_, name) => (name === 'fd_write' ? (fd, iov, n, nw) => 0 : () => 0) }),
};

function applyDispCfg() {
  dev.bright = +cfg['disp.bright'] || 128; dev.vol = +cfg['aud.vol'] || 0;
  dev.mode = cfg['disp.mode'] === 'left' ? 1 : cfg['disp.mode'] === 'right' ? 2 : 0;
  for (const [i, s] of [[0, 'L'], [1, 'R']]) dev.eye[i] = { dx: +cfg[`disp.${s}.dx`] || 0, dy: +cfg[`disp.${s}.dy`] || 0, rot: +cfg[`disp.${s}.rot`] || 0 };
}

function boot() {
  dev.poweredOff = false; $('off-overlay').hidden = true;
  pushAllCfg(); applyDispCfg();
  W.emu_init(now());
  if (dev.wifi) { post(IN.WIFI_UP); post(IN.TIME_SYNCED); }
  post(IN.BATT, dev.batt, dev.est ? 1 : 0); post(IN.TEMP, dev.temp);
  if (dev.charging) post(IN.CHARGING, 1);
  log('부팅');
}
function reboot() { askToken++; mic.active = false; boot(); }

// ── 입력: 터치바 제스처 인식 (기기의 aiglass_sys 터치 로직 흉내) ──
const LONG_MS = 450, DOUBLE_MS = 300, SWIPE_PX = 40;
const g = { down: false, pad: 0, x: 0, t: 0, longFired: false, longTimer: 0, swiped: false, tapTimer: 0, tapPad: -1 };
function padAt(clientX) { const r = $('touchbar').getBoundingClientRect(); return Math.max(0, Math.min(2, Math.floor((clientX - r.left) / (r.width / 3)))); }
function tapGesture(pad) {
  if (g.tapTimer && g.tapPad === pad) { clearTimeout(g.tapTimer); g.tapTimer = 0; doubleTap(pad); return; }
  if (g.tapTimer) { clearTimeout(g.tapTimer); post(IN.TAP, 0, g.tapPad); }
  g.tapPad = pad; g.tapTimer = setTimeout(() => { g.tapTimer = 0; post(IN.TAP, 0, pad); }, DOUBLE_MS);
}
function doubleTap(pad) {
  // SDK 오버레이(페어링 PIN 등)가 떠 있으면 두 번 탭은 SDK가 먼저 소비 (펌웨어 sdk_input → true 와 같은 규칙)
  if (sdk.overlay && W.emu_state() !== ST_APP && sdk.ws) { sdkSend({ t: 'input', evt: 'double', pad }); log('두 번 탭 → SDK 오버레이'); return; }
  post(IN.DOUBLE, 0, pad);
}
function setPadActive(pad, on) { document.querySelectorAll('.pad').forEach(p => p.classList.toggle('active', on && +p.dataset.pad === pad)); }
function initTouchbar() {
  const tb = $('touchbar');
  tb.addEventListener('pointerdown', e => {
    audioCtx(); tb.setPointerCapture(e.pointerId);
    Object.assign(g, { down: true, pad: padAt(e.clientX), x: e.clientX, t: performance.now(), longFired: false, swiped: false });
    setPadActive(g.pad, true);
    g.longTimer = setTimeout(() => { g.longFired = true; post(IN.LONG_START, 0, g.pad); }, LONG_MS);
  });
  tb.addEventListener('pointermove', e => {
    if (!g.down || g.longFired || g.swiped) return;
    const dx = e.clientX - g.x;
    if (Math.abs(dx) > SWIPE_PX) { g.swiped = true; clearTimeout(g.longTimer); post(dx > 0 ? IN.SWIPE_FWD : IN.SWIPE_BACK); setPadActive(padAt(e.clientX), true); }
  });
  const up = () => {
    if (!g.down) return;
    g.down = false; clearTimeout(g.longTimer); setPadActive(0, false);
    if (g.longFired) post(IN.LONG_END, Math.round(performance.now() - g.t), g.pad);
    else if (!g.swiped) tapGesture(g.pad);
  };
  tb.addEventListener('pointerup', up); tb.addEventListener('pointercancel', up);
}
function initKeys() {
  const held = {};
  let rearMod = false;
  // 글자 입력칸에서만 단축키를 끔. 체크박스·슬라이더·버튼에 포커스가 있어도 제스처 키는 안경으로 (스페이스가 체크박스를 바꾸지 않게)
  const typing = e => e.target.tagName === 'TEXTAREA' || e.target.tagName === 'SELECT' ||
    (e.target.tagName === 'INPUT' && !['checkbox', 'range', 'button', 'radio'].includes(e.target.type));
  window.addEventListener('keydown', e => {
    if (typing(e) || e.repeat) { if (!typing(e) && [' ', 'ArrowUp'].includes(e.key)) e.preventDefault(); return; }
    audioCtx();
    const k = e.key.toLowerCase();
    if (k === ' ') { e.preventDefault(); if (document.activeElement && document.activeElement !== document.body) document.activeElement.blur(); held.space = performance.now(); post(IN.LONG_START, 0, 0); }
    else if (k === 'n') { held.n = performance.now(); post(IN.LONG_START, 0, 2); }
    else if (k === 'b') rearMod = true;
    else if (k === 't') post(IN.TAP, 0, rearMod ? 2 : 0);
    else if (k === 'd') doubleTap(rearMod ? 2 : 0);
    else if (e.key === 'ArrowRight') { e.preventDefault(); post(IN.SWIPE_FWD); }
    else if (e.key === 'ArrowLeft') { e.preventDefault(); post(IN.SWIPE_BACK); }
    else if (e.key === 'ArrowUp') { e.preventDefault(); post(IN.HEAD_UP, 25); $('btn-headup').classList.add('active'); }
    else if (e.key === 'ArrowDown') { e.preventDefault(); post(IN.HEAD_DOWN); }
  });
  window.addEventListener('keyup', e => {
    if (typing(e)) return;
    const k = e.key.toLowerCase();
    if (k === ' ') e.preventDefault();
    if (k === ' ' && held.space) { post(IN.LONG_END, Math.round(performance.now() - held.space), 0); held.space = 0; }
    else if (k === 'n' && held.n) { post(IN.LONG_END, Math.round(performance.now() - held.n), 2); held.n = 0; }
    else if (k === 'b') rearMod = false;
    else if (e.key === 'ArrowUp') { post(IN.HEAD_DOWN); $('btn-headup').classList.remove('active'); }
  });
}

// ── 패널 ─────────────────────────────────────────
function initPanel() {
  for (const el of document.querySelectorAll('[id^="cfg-"]')) {
    const k = el.id.slice(4);
    el.value = cfg[k] || '';
    if (el.tagName === 'SELECT' && !el.value) el.selectedIndex = 0;
    el.addEventListener('change', () => {
      pushCfg(k, el.value.trim()); saveCfg(); post(IN.CFG_CHANGED);
      if (k === 'ai.key') { $('opt-fake').checked = !el.value.trim(); updateFakeBadge(); }
      log(`설정 ${k} ${k.endsWith('key') ? '(키 저장됨)' : '= ' + el.value}`);
    });
  }
  $('opt-fake').checked = !cfg['ai.key'];
  $('opt-fake').addEventListener('change', updateFakeBadge);
  updateFakeBadge();
  $('opt-fused').addEventListener('change', () => { $('fused-wrap').hidden = !$('opt-fused').checked; render(); });
  $('btn-shot').addEventListener('click', () => {
    const c = document.createElement('canvas'); c.width = 512; c.height = 256;
    drawEye(c, lastFb, { dx: 0, dy: 0, rot: 0 }, true);
    const a = document.createElement('a'); a.href = c.toDataURL('image/png'); a.download = `aiglass-${cstr(W.emu_state_name()).toLowerCase()}.png`; a.click();
  });
  $('btn-cam').addEventListener('click', () => cam.stream ? camClose() : camOpen());
  $('chk-wifi').addEventListener('change', e => { dev.wifi = e.target.checked; post(dev.wifi ? IN.WIFI_UP : IN.WIFI_DOWN); if (dev.wifi) post(IN.TIME_SYNCED); });
  $('rng-batt').addEventListener('input', e => {
    dev.batt = +e.target.value; $('batt-val').textContent = dev.batt + '%';
    post(IN.BATT, dev.batt, dev.est ? 1 : 0);
    if (dev.batt <= 15 && !dev.battLowSent) { dev.battLowSent = true; post(IN.BATT_LOW, dev.batt); }
    if (dev.batt <= 3 && !dev.battCritSent) { dev.battCritSent = true; post(IN.BATT_CRIT, dev.batt); }
    if (dev.batt > 20) dev.battLowSent = dev.battCritSent = false;
  });
  $('chk-est').addEventListener('change', e => { dev.est = e.target.checked; post(IN.BATT, dev.batt, dev.est ? 1 : 0); });
  $('chk-charging').addEventListener('change', e => { dev.charging = e.target.checked; post(IN.CHARGING, dev.charging ? 1 : 0); });
  $('rng-temp').addEventListener('input', e => { dev.temp = +e.target.value; $('temp-val').textContent = dev.temp + '°C'; post(IN.TEMP, dev.temp); });
  $('chk-worn').addEventListener('change', e => post(e.target.checked ? IN.WORN : IN.REMOVED));
  $('btn-ota').addEventListener('click', () => { post(IN.OTA_AVAIL); log('업데이트 알림 (메뉴 > 정보에서 탭하면 설치 흉내)'); });
  $('btn-poweroff').addEventListener('click', () => post(IN.POWER_OFF_REQ, 1));
  $('btn-reset').addEventListener('click', reboot);
  $('btn-poweron').addEventListener('click', reboot);
  $('btn-sdk').addEventListener('click', sdkConnect);
  const hb = $('btn-headup');
  hb.addEventListener('pointerdown', () => { hb.classList.add('active'); post(IN.HEAD_UP, 25); });
  const hu = () => { if (hb.classList.contains('active')) { hb.classList.remove('active'); post(IN.HEAD_DOWN); } };
  hb.addEventListener('pointerup', hu); hb.addEventListener('pointerleave', hu);
}
function updateFakeBadge() { $('fake-badge').hidden = !fakeMode(); }

// ── 시작 ─────────────────────────────────────────
let lastState = '';
let lastFg = false;
async function main() {
  loadCfg();
  const bytes = await (await fetch('aiglass.wasm')).arrayBuffer();
  const { instance } = await WebAssembly.instantiate(bytes, imports);
  W = instance.exports;
  window.emu = { W, post, IN, cfg, dev, sdk, render };   // 콘솔·자동 점검용
  initPanel(); initTouchbar(); initKeys();
  boot();
  setInterval(() => {
    if (!W || dev.poweredOff) return;
    const dirty = W.emu_tick(now());
    const st = cstr(W.emu_state_name());
    if (st !== lastState) { lastState = st; $('st-badge').textContent = st; log('상태 → ' + st); }
    const fg = W.emu_state() === ST_APP;
    if (fg !== lastFg) { lastFg = fg; sdkSend({ t: 'foreground', on: fg }); }
    if (dirty || performance.now() < flashUntil + 100) render();
  }, 40);
  render();
}
main().catch(e => { log('시작 실패: ' + e.message, 'err'); $('st-badge').textContent = '오류'; });

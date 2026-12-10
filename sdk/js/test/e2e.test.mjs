// TypeScript SDK ↔ Python 참조 시뮬레이터 종단 테스트 (실제 WebSocket)
import { test, before, after } from 'node:test';
import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { fileURLToPath } from 'node:url';
import { dirname, join } from 'node:path';
import { Glasses, MemoryTokenStore, AiGlassError, ui } from '../dist/index.js';

const here = dirname(fileURLToPath(import.meta.url));
const PORT = 18000 + Math.floor(Math.random() * 1000);
const URL = `ws://127.0.0.1:${PORT}/sdk`;
const PIN = '246810';
let sim;

before(async () => {
  sim = spawn(process.env.PYTHON ?? 'python3', ['-m', 'aiglass.sim', '--port', String(PORT), '--pin', PIN, '--state-dir', ''], {
    env: { ...process.env, PYTHONPATH: join(here, '..', '..', 'python') }, stdio: ['ignore', 'pipe', 'inherit'],
  });
  await new Promise((res, rej) => {
    sim.stdout.on('data', (d) => { if (String(d).includes('실행 중')) res(); });
    sim.on('exit', (c) => rej(new Error('sim exited ' + c)));
  });
});
after(() => sim?.kill());

const http = (p) => fetch(`http://127.0.0.1:${PORT}${p}`);
const gesture = async (g, pad = 0) => {
  // 뷰어 WebSocket 으로 제스처 보내기
  const v = new WebSocket(`ws://127.0.0.1:${PORT}/viewer`);
  await new Promise((r) => (v.onopen = r));
  v.send(JSON.stringify({ type: 'gesture', g, pad }));
  await new Promise((r) => setTimeout(r, 80));
  v.close();
};
const connect = (extra = {}) => Glasses.connect({
  url: URL, app: { id: 'dev.test.js', name: 'JS 테스트' }, tokenStore: new MemoryTokenStore(), onPin: async () => PIN, ...extra,
});

test('pair, render, launch, list navigation', async () => {
  const store = new MemoryTokenStore();
  const g = await connect({ tokenStore: store });
  assert.deepEqual(g.granted, ['display', 'input']);
  const evs = [];
  g.on('*', (e) => evs.push(e));
  assert.equal((await g.render(ui.menu('메뉴', ['하나', '둘', '셋']))).shown, false);
  await g.launch();
  await gesture('swipe_fwd');
  await gesture('tap');
  await new Promise((r) => setTimeout(r, 100));
  const types = evs.map((e) => e.t);
  assert.ok(types.includes('lifecycle'));
  assert.deepEqual(evs.find((e) => e.t === 'list.select'), { t: 'list.select', id: 'menu', index: 1, item: '둘' });
  const st = await (await http('/state.json')).json();
  assert.equal(st.state, 'app');
  assert.equal(st.apps[0].page.find((e) => e.id === 'menu').selected, 1);
  g.close();
  await g.closed;
  // 저장된 토큰으로 재연결 (PIN 안 물어봄)
  const g2 = await Glasses.connect({ url: URL, app: { id: 'dev.test.js', name: 'JS 테스트' }, tokenStore: store, onPin: async () => { throw new Error('no pin'); } });
  g2.close();
});

test('errors are AiGlassError with codes', async () => {
  const g = await connect({ app: { id: 'dev.test.js2', name: '오류' } });
  await assert.rejects(g.request('mic.start'), (e) => e instanceof AiGlassError && e.code === 'not_permitted');
  await assert.rejects(g.update({ id: 'nope', text: 'x' }), (e) => e.code === 'not_found');
  await assert.rejects(g.render([{ id: 'a', type: 'text', font: 'huge' }]), (e) => e.code === 'bad_request');
  g.close();
});

test('mic, camera, ai, widget', async () => {
  const g = await connect({ app: { id: 'dev.test.js3', name: '장치' }, permissions: ['mic', 'camera', 'ai', 'dashboard'] });
  await g.launch();
  const mic = await g.micStart({ frameMs: 20 });
  let n = 0;
  for await (const pcm of mic) { assert.equal(pcm.length, 320); if (++n === 4) break; }
  const jpg = await g.capture({ maxSide: 480 });
  assert.equal(jpg[0], 0xff); assert.equal(jpg[1], 0xd8); assert.equal(jpg[jpg.length - 1], 0xd9);
  let chunks = '';
  const ans = await g.ask('안녕?', { onChunk: (s) => (chunks += s) });
  assert.equal(chunks, ans);
  await g.widget('JS 위젯');
  const info = await g.info();
  assert.equal(typeof info.batt, 'number');
  g.close();
});

test('ui helpers produce valid bitmaps', () => {
  const b = ui.bitmap(10, 2, (x, y) => x === y);
  assert.equal(b.w, 10);
  assert.equal(atob(b.data).length, 4);
  const px = new Uint8ClampedArray(4 * 4 * 1).fill(255);
  const f = ui.fromRGBA(px, 4, 1, { dither: false });
  assert.equal(atob(f.data).charCodeAt(0), 0xf0);
});

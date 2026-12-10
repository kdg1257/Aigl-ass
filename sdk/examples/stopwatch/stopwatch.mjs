// 스톱워치: 탭 = 시작/정지, 두 번 탭 = 초기화, 길게 = 랩 기록. 고개를 들면 마지막 랩을 잠깐 보여 줌.
import { Glasses, ui } from '../../js/dist/index.js';
import { fileTokenStore, terminalPin } from '../../js/dist/node.js';

const g = await Glasses.connect({ app: { id: 'dev.example.stopwatch', name: '스톱워치' }, tokenStore: fileTokenStore(), onPin: terminalPin });
let running = false, base = 0, start = 0;
const laps = [];
const elapsed = () => base + (running ? Date.now() - start : 0);
const fmt = (ms) => {
  const m = Math.floor(ms / 60000), s = Math.floor(ms / 1000) % 60, d = Math.floor(ms / 100) % 10;
  return `${String(m).padStart(2, '0')}:${String(s).padStart(2, '0')}.${d}`;
};
const caption = () => (laps.length ? `랩 ${laps.length}  ${fmt(laps.at(-1))}` : '탭: 시작 · 길게: 랩');

await g.render(ui.bigNumber(fmt(0), caption()));
await g.launch({ awake: 'always' });

g.on('input', async (e) => {
  if (e.g === 'tap') { if (running) base = elapsed(); else start = Date.now(); running = !running; }
  if (e.g === 'double') { running = false; base = 0; laps.length = 0; }
  if (e.g === 'long_start') laps.push(elapsed());
  await g.update([{ id: 'num', text: fmt(elapsed()) }, { id: 'num_cap', text: caption() }]);
});
g.on('head', async (e) => {
  if (e.state === 'up' && laps.length) await g.update({ id: 'num_cap', text: laps.map(fmt).slice(-2).join('  ') });
  if (e.state === 'down') await g.update({ id: 'num_cap', text: caption() });
});

let last = '';
const t = setInterval(async () => {
  if (!running || g.state !== 'foreground') return;
  const s = fmt(elapsed());
  if (s !== last) { last = s; await g.update({ id: 'num', text: s }).catch(() => {}); }
}, 100);
await g.closed;
clearInterval(t);

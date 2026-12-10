// 가장 작은 앱 (Node 22+).  실행: node hello.mjs   (시뮬레이터: AIGLASS_URL=ws://localhost:8765/sdk node hello.mjs)
// 내 프로젝트에서는: import { Glasses, ui } from '@aiglass/sdk'
import { Glasses, ui } from '../../js/dist/index.js';
import { fileTokenStore, terminalPin } from '../../js/dist/node.js';

const g = await Glasses.connect({
  app: { id: 'dev.example.hello', name: '안녕' },
  tokenStore: fileTokenStore(),
  onPin: terminalPin,
});

let taps = 0;
await g.render(ui.center('안녕하세요!\n탭해 보세요'));
await g.launch();

g.on('input', async (e) => {
  if (e.g === 'tap') await g.update({ id: 'msg', text: `탭 ${++taps}번` });
});
g.on('lifecycle', (e) => console.log('상태:', e.state, e.reason));
await g.closed;

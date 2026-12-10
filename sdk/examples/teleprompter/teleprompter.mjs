// 텔레프롬프터: 원고를 천천히 올려 줌. 탭 = 멈춤/계속, 스와이프 = 한 화면 앞/뒤, 앱 메뉴(뒤 패드 두 번) = 속도·처음부터
// 실행: node teleprompter.mjs [원고.txt] [초당 줄 수=0.4]
import { readFileSync } from 'node:fs';
import { Glasses, ui } from '../../js/dist/index.js';
import { fileTokenStore, terminalPin } from '../../js/dist/node.js';

const script = process.argv[2] ? readFileSync(process.argv[2], 'utf8') :
  '안녕하세요. 오늘은 제가 직접 만든 AI 안경을 소개하겠습니다. 이 안경은 ESP32-S3 칩 하나로 카메라, 마이크, 두 개의 초록 화면을 움직입니다. ' +
  '다리를 길게 누르고 말하면 Claude가 답을 화면에 띄워 줍니다. 그리고 지금 보시는 이 텔레프롬프터처럼, 누구나 코딩으로 앱을 만들어 올릴 수 있습니다. 감사합니다.';
let speed = Number(process.argv[3] ?? 0.4);   // 초당 줄
let playing = true, top = 0, lines = 0, visible = 5, acc = 0;

const g = await Glasses.connect({ app: { id: 'dev.example.prompter', name: '프롬프터' }, tokenStore: fileTokenStore(), onPin: terminalPin });

const menu = [ui.menuItem('faster', '빠르게'), ui.menuItem('slower', '느리게'), ui.menuItem('restart', '처음부터')];
const r = await g.render({ elements: [ui.text('body', script, { scroll: 0 })], focus: 'body', menu });
({ lines, visible } = r.layout.body);   // 안경이 계산한 전체 줄 수
await g.launch({ awake: 'always' });   // 읽는 동안 화면이 꺼지지 않게

g.on('text.scroll', (e) => { top = e.top; lines = e.lines; visible = e.visible; acc = 0; });   // 손으로 넘긴 위치 따라가기
g.on('input', (e) => { if (e.g === 'tap') playing = !playing; });
g.on('menu.select', async (e) => {
  if (e.id === 'faster') speed = Math.min(2, speed * 1.25);
  if (e.id === 'slower') speed = Math.max(0.1, speed / 1.25);
  if (e.id === 'restart') { top = 0; acc = 0; await g.update({ id: 'body', scroll: 0 }); }
  await g.notify({ title: `속도 ${speed.toFixed(2)}줄/초`, ms: 1500 }).catch(() => {});
});

const timer = setInterval(async () => {
  if (!playing || g.state !== 'foreground') return;
  acc += speed * 0.25;
  if (acc < 1) return;
  acc -= 1;
  if (top >= lines - visible) return;   // 끝
  top += 1;
  await g.update({ id: 'body', scroll: top }).catch(() => {});
}, 250);

await g.closed;
clearInterval(timer);

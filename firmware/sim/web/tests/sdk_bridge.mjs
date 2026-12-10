// SDK 중계(/glass): 앱 목록, 위젯, 앱 실행·화면, 알림 오버레이, 홈 제스처
import { chromium } from 'playwright';
const b = await chromium.launch();
const p = await (await b.newContext({ viewport: { width: 1400, height: 1000 } })).newPage();
const errs = []; p.on('pageerror', e => errs.push('PAGEERR ' + e.message));
const got = [];
let server;
function fb(fn) { const f = new Uint8Array(1024); for (let y = 0; y < 64; y++) for (let x = 0; x < 128; x++) if (fn(x, y)) f[(y >> 3) * 128 + x] |= 1 << (y & 7); return Buffer.from(f).toString('base64'); }
await p.routeWebSocket('ws://localhost:8765/glass', ws => {
  server = ws;
  ws.onMessage(m => { got.push(JSON.parse(m)); const o = JSON.parse(m);
    if (o.t === 'launch') { ws.send(JSON.stringify({ t: 'want_fg' })); }
    if (o.t === 'foreground' && o.on) ws.send(JSON.stringify({ t: 'frame', fb: fb((x, y) => x < 2 || y < 2 || x > 125 || y > 61 || (x > 20 && x < 108 && y > 24 && y < 40 && (x + y) % 3 == 0)) }));
  });
  ws.send(JSON.stringify({ t: 'apps', names: ['번역', '텔레프롬프터'] }));
  ws.send(JSON.stringify({ t: 'widget', slot: 0, text: '서울 -2°C 맑음' }));
});
await p.goto((process.env.EMU_URL || 'http://localhost:8080/'));
await p.waitForTimeout(800);
await p.click('summary:has-text("SDK")'); await p.click('#btn-sdk'); await p.waitForTimeout(400);
console.log('badge', await p.isVisible('#sdk-badge'));
// 대시보드 카드 → 위젯
await p.keyboard.press('t'); await p.waitForTimeout(500);
await (await p.$('#eyeL')).screenshot({ path: 'out/s1_widget.png' });
// 메뉴 → 앱 → 목록 → 두 번째 실행
await p.keyboard.press('ArrowRight'); await p.waitForTimeout(150); await p.keyboard.press('t'); await p.waitForTimeout(450);
await (await p.$('#eyeL')).screenshot({ path: 'out/s2_applist.png' });
await p.keyboard.press('ArrowRight'); await p.waitForTimeout(150); await p.keyboard.press('t'); await p.waitForTimeout(800);
console.log('state', await p.textContent('#st-badge'));
await (await p.$('#eyeL')).screenshot({ path: 'out/s3_app.png' });
await p.keyboard.press('ArrowRight'); await p.waitForTimeout(200);
// 오버레이 (알림)
server.send(JSON.stringify({ t: 'overlay', fb: fb((x, y) => y > 46 && y < 62 && x > 10 && x < 118 && !(y > 49 && y < 59 && x > 14 && x < 114)), mask: fb((x, y) => y > 46 && y < 62 && x > 10 && x < 118) }));
await p.waitForTimeout(300);
await (await p.$('#eyeL')).screenshot({ path: 'out/s4_overlay.png' });
server.send(JSON.stringify({ t: 'overlay', fb: null }));
// 홈 (N 길게)
await p.keyboard.down('n'); await p.waitForTimeout(600); await p.keyboard.up('n'); await p.waitForTimeout(300);
console.log('after home', await p.textContent('#st-badge'));
console.log('msgs', JSON.stringify(got));
console.log('ERR', errs);
await b.close();

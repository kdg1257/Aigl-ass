// 가짜 AI로 질문·고개 들기·사진 질문·메뉴 흐름
import { chromium } from 'playwright';
const b = await chromium.launch({ args: ['--use-fake-ui-for-media-stream', '--use-fake-device-for-media-stream', '--autoplay-policy=no-user-gesture-required'] });
const ctx = await b.newContext({ viewport: { width: 1400, height: 1000 }, permissions: ['camera', 'microphone'] });
const p = await ctx.newPage();
const errs = [];
p.on('console', m => { if (m.type() === 'error' || m.type() === 'warning') errs.push(m.text()); });
p.on('requestfailed', r => errs.push('REQFAIL ' + r.url()));
p.on('response', r => { if (r.status() >= 400) errs.push('HTTP ' + r.status() + ' ' + r.url()); });
p.on('pageerror', e => errs.push('PAGEERR ' + e.message));
await p.goto((process.env.EMU_URL || 'http://localhost:8080/'));
await p.waitForTimeout(1500);
const st = () => p.textContent('#st-badge');
console.log('after boot', await st());
await p.screenshot({ path: 'out/e1_dash.png' });
// 질문: space hold
await p.keyboard.down(' '); await p.waitForTimeout(1500);
console.log('holding', await st());
await p.screenshot({ path: 'out/e2_listen.png' });
await p.keyboard.up(' '); await p.waitForTimeout(300);
console.log('released', await st());
await p.waitForTimeout(3500);
console.log('answer', await st());
await p.screenshot({ path: 'out/e3_answer.png' });
// 고개 들기
await p.keyboard.down('ArrowUp'); await p.waitForTimeout(200);
await p.screenshot({ path: 'out/e4_headup.png', clip: { x: 0, y: 50, width: 1100, height: 330 } });
await p.keyboard.up('ArrowUp');
// 닫고 사진 질문
await p.keyboard.press('d'); await p.waitForTimeout(500); console.log('after double', await st());
await p.keyboard.press('d'); await p.waitForTimeout(400); console.log('capture?', await st());
await p.waitForTimeout(800); console.log('photo wait', await st());
await p.waitForTimeout(3500); console.log('photo q', await st());
await p.waitForTimeout(3000); console.log('photo ans', await st());
await p.screenshot({ path: 'out/e5_photo.png' });
// 터치바 마우스: 밀기로 메뉴
const tb = await p.$('#touchbar'); const bb = await tb.boundingBox();
await p.mouse.move(bb.x + 50, bb.y + 30); await p.mouse.down(); await p.mouse.move(bb.x + 200, bb.y + 30, { steps: 5 }); await p.mouse.up();
await p.waitForTimeout(300); console.log('swipe', await st());
await p.screenshot({ path: 'out/e6_menu.png', clip: { x: 0, y: 50, width: 1100, height: 330 } });
// 마우스 탭 → 앱(없음) 토스트
await p.mouse.click(bb.x + 50, bb.y + 30); await p.waitForTimeout(500);
console.log('log:\n' + (await p.textContent('#log')).split('\n').slice(0, 40).join('\n'));
console.log('ERRORS', errs);
await b.close();

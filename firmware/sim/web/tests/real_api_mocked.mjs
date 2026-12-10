// 실제 API 경로: Anthropic/OpenAI 응답을 가로채서 헤더·본문·스트림·429·Wi-Fi 끊김·메모·배터리 확인
import { chromium } from 'playwright';
const b = await chromium.launch({ args: ['--use-fake-ui-for-media-stream', '--use-fake-device-for-media-stream'] });
const ctx = await b.newContext({ viewport: { width: 1400, height: 1000 }, permissions: ['camera', 'microphone'] });
const p = await ctx.newPage();
const errs = []; p.on('pageerror', e => errs.push('PAGEERR ' + e.message));
let claudeReq = null, sttCalls = 0;
await p.route('https://api.openai.com/**', async r => { sttCalls++; await r.fulfill({ status: 200, contentType: 'application/json', headers: { 'access-control-allow-origin': '*' }, body: JSON.stringify({ text: '에스프레소가 뭐야?' }) }); });
await p.route('https://api.anthropic.com/**', async r => {
  claudeReq = { headers: r.request().headers(), body: JSON.parse(r.request().postData()) };
  const ev = (t, d) => `event: ${t}\ndata: ${JSON.stringify(d)}\n\n`;
  let s = ev('message_start', { type: 'message_start', message: { id: 'm', content: [] } });
  s += ev('content_block_start', { type: 'content_block_start', index: 0, content_block: { type: 'thinking', thinking: '' } });
  s += ev('content_block_delta', { type: 'content_block_delta', index: 0, delta: { type: 'thinking_delta', thinking: '음…' } });
  s += ev('content_block_start', { type: 'content_block_start', index: 1, content_block: { type: 'text', text: '' } });
  for (const w of ['에스프레소는 ', '진한 ', '커피예요.']) s += ev('content_block_delta', { type: 'content_block_delta', index: 1, delta: { type: 'text_delta', text: w } });
  s += ev('message_delta', { type: 'message_delta', delta: { stop_reason: 'end_turn' } }) + ev('message_stop', { type: 'message_stop' });
  await r.fulfill({ status: 200, contentType: 'text/event-stream', headers: { 'access-control-allow-origin': '*' }, body: s });
});
await p.goto((process.env.EMU_URL || 'http://localhost:8080/'));
await p.waitForTimeout(1000);
await p.fill('#cfg-ai\\.key', 'sk-ant-test'); await p.press('#cfg-ai\\.key', 'Tab');
await p.fill('#cfg-stt\\.key', 'sk-test'); await p.press('#cfg-stt\\.key', 'Tab');
await p.click('body', { position: { x: 700, y: 900 } });
console.log('fake?', await p.isChecked('#opt-fake'));
await p.keyboard.down(' '); await p.waitForTimeout(1200); await p.keyboard.up(' ');
await p.waitForTimeout(1500);
console.log('state', await p.textContent('#st-badge'), 'stt', sttCalls);
console.log('answer', await p.evaluate(() => { const W = emu.W; const m = new Uint8Array(W.memory.buffer); let a = W.emu_answer(), e = a; while (m[e]) e++; return new TextDecoder().decode(m.subarray(a, e)); }));
console.log('hdrs', JSON.stringify(claudeReq && Object.fromEntries(Object.entries(claudeReq.headers).filter(([k]) => /anthropic|x-api/.test(k)))));
console.log('body', JSON.stringify({ ...claudeReq.body, system: claudeReq.body.system?.slice?.(0, 30) }));
// HTTP 오류
await p.unroute('https://api.anthropic.com/**');
await p.route('https://api.anthropic.com/**', r => r.fulfill({ status: 429, contentType: 'application/json', headers: { 'access-control-allow-origin': '*' }, body: '{"type":"error","error":{"type":"rate_limit_error","message":"x"}}' }));
await p.keyboard.down(' '); await p.waitForTimeout(800); await p.keyboard.up(' ');
await p.waitForTimeout(1200);
console.log('after 429', await p.textContent('#st-badge'));
await p.screenshot({ path: 'out/e7_429.png', clip: { x: 0, y: 50, width: 1100, height: 330 } });
// Wi-Fi 끊기
await p.click('#chk-wifi'); await p.waitForTimeout(3500);
await p.keyboard.down(' '); await p.waitForTimeout(800); await p.keyboard.up(' ');
await p.waitForTimeout(1500);
console.log('wifi off', await p.textContent('#st-badge'));
await p.screenshot({ path: 'out/e8_nowifi.png', clip: { x: 0, y: 50, width: 1100, height: 330 } });
await p.click('#chk-wifi');
// 메모 (N)
await p.waitForTimeout(3200);
await p.keyboard.down('n'); await p.waitForTimeout(1000); await p.keyboard.up('n'); await p.waitForTimeout(1200);
console.log('note', await p.textContent('#st-badge'));
await p.screenshot({ path: 'out/e9_note.png', clip: { x: 0, y: 50, width: 1100, height: 330 } });
// 배터리
await p.$eval('#rng-batt', el => { el.value = 10; el.dispatchEvent(new Event('input')); });
await p.waitForTimeout(300);
await p.screenshot({ path: 'out/e10_batt.png', clip: { x: 0, y: 50, width: 1100, height: 330 } });
console.log('ERR', errs);
await b.close();

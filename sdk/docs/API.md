# API 요약 (Python `aiglass` · TypeScript `@aiglass/sdk`)

두 라이브러리는 같은 프로토콜([`PROTOCOL.md`](../PROTOCOL.md))을 같은 이름으로 감쌉니다.
Python은 `snake_case`와 키워드 인자, TS는 `camelCase`와 옵션 객체를 씁니다.

## 연결

| Python | TypeScript | 설명 |
|---|---|---|
| `await Glasses.connect(url=None, app_id=, name=, version="0.1", permissions=[], token_store=None, pin=None)` | `await Glasses.connect({ url?, app: {id, name, ver?}, permissions?, tokenStore?, onPin?, timeout? })` | 연결 + 인증. 토큰이 없거나 무효면 PIN 페어링 |
| `FileTokenStore()` (기본, `~/.config/aiglass/tokens.json`, `AIGLASS_TOKENS`로 경로 변경) · `MemoryTokenStore()` | `fileTokenStore()` (`@aiglass/sdk/node`) · `LocalStorageTokenStore` (브라우저 기본) · `MemoryTokenStore` | 토큰 저장소 |
| `pin=terminal_pin` (기본) 또는 `async def pin(info) -> str` | `onPin: terminalPin` (Node) · `browserPin` (브라우저 기본) | PIN 입력 방법 |
| `await g.run_forever()` · `await g.close()` | `await g.closed` · `g.close()` | 대기 · 종료 |

URL 기본값은 환경변수 `AIGLASS_URL`, 없으면 `ws://aiglass.local/sdk`. 시뮬레이터는 `ws://localhost:8765/sdk`.

## 화면

| Python | TypeScript | 결과 |
|---|---|---|
| `await g.render(elements, focus=None, menu=None, raw=False)` 또는 `g.render(**ui.card(...))` | `await g.render(page \| elements)` | `{shown, layout}` |
| `await g.update(id="t", text="…")` · `g.update({...}, {...}, focus="x")` | `await g.update({id, ...} \| [...], {focus?, menu?, raw?})` | `{shown, layout}` |
| `await g.clear()` | `await g.clear()` | |
| `await g.launch(awake="auto")` · `await g.exit()` | `await g.launch({awake?})` · `await g.exit()` | 화면 가져오기 / 돌려주기 |

`layout`은 text 요소별 `{lines, visible, top}` — 긴 글을 직접 쪽 나눌 때 씁니다.

### `ui` 도우미 (요소 dict/객체를 만들어 줌)

| Python | TypeScript | |
|---|---|---|
| `ui.text(id, text, **props)` | `ui.text(id, text, props)` | 글 |
| `ui.list_(id, items, selected=0)` | `ui.list(id, items, props)` | 목록 |
| `ui.progress(id, value)` · `ui.icon(id, name)` | 같음 | 막대 · 12×12 아이콘 |
| `ui.image(id, data, iw, ih)` · `ui.from_pil(img)` · `ui.from_rgba(rgba, w, h)` · `ui.pack_bits(rows)` | `ui.image(id, bitmap)` · `ui.fromRGBA(...)` · `ui.fromImageSource(img)` · `ui.bitmap(w, h, fn)` | 1비트 그림 (디더링) |
| `ui.title_bar(t, right=)` · `ui.card(t, body)` · `ui.menu(t, items)` · `ui.big_number(v, caption)` · `ui.center(msg)` | `ui.titleBar` · `ui.card` · `ui.menu` · `ui.bigNumber` · `ui.center` | 자주 쓰는 화면 틀 (페이지 반환) |
| `ui.menu_item(id, label)` | `ui.menuItem(id, label)` | 앱 메뉴 항목 |

## 이벤트

```python
@g.on("input")            # {"g": "tap"|"double"|"long_start"|"long_end"|"swipe_fwd"|"swipe_back", "pad": 0..2}
async def _(ev): ...
g.on("list.select", fn)   # {"id", "index", "item"}
```
```ts
g.on('input', (e) => …);  const off = g.on('lifecycle', fn); off();
g.on('*', (msg) => …);    // 모든 이벤트
```
이벤트: `input` `head` `list.move` `list.select` `text.scroll` `menu.select` `lifecycle`
`device.status` `mic.stopped` `imu`. 핸들러 안에서 `await g.update()` 해도 됩니다(별도 태스크로 실행).

## 장치

| Python | TypeScript | 권한 |
|---|---|---|
| `await g.info()` | `await g.info()` | — |
| `async with g.mic(frame_ms=40) as m: async for pcm in m:` (bytes, S16LE 16 kHz) | `const m = await g.micStart(); for await (const pcm of m) …` (Int16Array) · `m.onData(fn)` · `await m.stop()` | `mic` |
| `jpeg = await g.capture(max_side=1024, quality=12)` | `const jpeg = await g.capture({maxSide, quality})` | `camera` |
| `await g.imu_start(hz)` + `@g.on("imu")` | `await g.imuStart(hz)` + `g.on('imu')` | `imu` |
| `await g.notify(title, body, ms)` | `await g.notify({title, body, ms})` | `notify` |
| `await g.widget(text)` | `await g.widget(text)` | `dashboard` |
| `await g.sound("ok")` | `await g.sound('ok')` | `sound` |
| `answer = await g.ask(q, photo=False, on_chunk=print)` | `await g.ask(q, {photo, onChunk})` | `ai` |
| `await g.ping()` | `await g.ping()` | — |

## 오류

요청이 실패하면 Python은 `AiGlassError(code, msg, data)`, TS는 `AiGlassError`를 던집니다.
`code`는 PROTOCOL.md §2.1 표(`not_foreground`, `rate_limited`, `not_permitted` …).
연결이 끊기면 대기 중인 요청은 모두 Python `ConnectionError`, TS `Error('연결 끊김 …')`로 끝납니다.

## 다른 언어

[`schema/protocol.schema.json`](../schema/protocol.schema.json)(JSON Schema 2020-12)으로 메시지를 검사할 수 있습니다.
`$defs/app`은 앱→안경 요청, `$defs/device`는 안경→앱 결과·이벤트입니다. 바이너리 프레임(오디오·JPEG)은 PROTOCOL.md §7.

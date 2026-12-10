# AiGlass Hub 프로토콜 v1

> 상태: **v1.0 (2026-12-10)** · 소유: WS5 · 기준 명세: `docs/ARCHITECTURE.md` §7.6
> 이 문서가 안경 펌웨어(`firmware/components/aiglass_sdk`), 참조 시뮬레이터(`sdk/python/aiglass/sim`), 클라이언트 SDK(`sdk/js`, `sdk/python`)의 **단일 기준**입니다. 기계용 스키마는 `sdk/schema/protocol.schema.json`.

## 0. 한눈에 보기

```
 ┌──────────── 휴대폰 · PC · 서버 ────────────┐            ┌────────── AiGlass 안경 ──────────┐
 │  여러분의 앱 (TypeScript / Python / 아무 언어) │  WebSocket  │  aiglass_sdk (펌웨어)             │
 │   ├ @aiglass/sdk  또는  aiglass (pip)        │ ◄────────► │   ├ 페이지 렌더러 (128×64 1bpp)   │
 │   └ 앱 로직, 인터넷 API, AI 호출 …           │  JSON+바이너리│   ├ 입력 → 이벤트                 │
 └──────────────────────────────────────────────┘            │   └ 마이크·카메라·IMU·알림        │
                                                              └──────────────────────────────────┘
```

- **앱은 안경 밖에서 실행**됩니다(휴대폰 브라우저, PC의 Node/Python, 클라우드 서버). 안경은 화면·입력·센서를 빌려 주는 단말입니다. 앱이 죽어도 안경은 영향을 받지 않습니다.
- 앱은 **화면을 픽셀이 아니라 "요소(element)" 목록으로 선언**합니다(text, list, image, progress, icon). 줄바꿈·스크롤·리스트 이동은 안경이 직접 처리해서 무선 지연 없이 반응합니다.
- 한 번에 **한 앱만 화면을 가집니다(foreground)**. 시스템 알림·배터리 경고·페어링 화면은 앱 위에 덮입니다.

## 1. 전송

| 항목 | 값 |
|---|---|
| 안경 | `ws://aiglass.local/sdk` (mDNS, 포트 80). mDNS가 안 되면 안경 메뉴 "정보"의 IP 사용 |
| 시뮬레이터 | `ws://localhost:8765/sdk` (브라우저 화면 `http://localhost:8765/`) |
| 서비스 검색 | mDNS `_aiglass._tcp` TXT `sdk=1`, `name=<기기 이름>` (권장) |
| 텍스트 프레임 | UTF-8 JSON 한 객체, ≤ 8 KiB |
| 바이너리 프레임 | 8바이트 헤더 + 데이터 (§7) |
| 동시 연결 | 최대 4개 앱, 앱 ID당 1개(같은 ID로 새로 연결하면 이전 연결 종료) |
| 생존 확인 | 안경이 10초마다 WebSocket ping, 30초 무응답이면 끊음 |
| 네트워크 | 사설 IP(RFC1918, 링크로컬)에서만 접속 허용 — 같은 Wi-Fi 또는 휴대폰 핫스팟 |

v2: BLE GATT(휴대폰 동반 앱이 같은 JSON/바이너리 프레임을 BLE로 중계). 메시지 형식은 동일.

## 2. 메시지 형식

```json
{ "v": 1, "t": "display.render", "id": 7, "...": "..." }
```

- `v` — 프로토콜 버전(항상 1). 생략 가능(1로 간주)
- `t` — 메시지 종류
- `id` — **요청**(앱 → 안경)에만, 1 이상 정수. 안경은 같은 `id`로 결과를 답함
- 결과: `{"t":"ok","id":7, ...결과 필드}` 또는 `{"t":"err","id":7,"code":"not_found","msg":"..."}`
- **이벤트**(안경 → 앱)에는 `id`가 없음. 단, 요청에 딸린 이벤트(`ai.chunk`)는 `req`에 요청 `id`
- 모르는 필드는 무시(앞으로 호환). 모르는 `t`는 `err unknown_type`

### 2.1 오류 코드

| code | 의미 |
|---|---|
| `bad_request` | 필드 누락·타입 오류·범위 초과 |
| `unknown_type` | 모르는 `t` |
| `version` | 지원 안 하는 `v` (응답에 `supported: [1]`) |
| `unauthorized` | 아직 페어링/인증 안 됨 |
| `not_permitted` | 권한 없음 (응답에 `perm`) |
| `not_foreground` | 화면을 가진 앱만 가능한 동작 |
| `busy` | 시스템이 바쁨(질문·녹음·설정·OTA 중), 또는 다른 요청 진행 중 |
| `rate_limited` | 속도 제한 초과 (응답에 `retry_ms`) |
| `too_large` | 크기 제한 초과 |
| `not_found` | 없는 요소 `id` |
| `bad_pin` | PIN 틀림 (응답에 `attempts_left`) |
| `locked` | PIN 5회 실패, 잠김 (응답에 `retry_s`) |
| `unsupported` | 이 기기에 없는 기능(예: devkit의 IMU) |
| `internal` | 안경 내부 오류 |

## 3. 연결과 페어링

```
앱                                   안경
 │── hello {app, perms, token?} ───►│
 │                                   ├─ 토큰 맞음 ──────────────► welcome
 │◄── pair.pin {digits:6, ttl_s} ────┤ 토큰 없음/틀림: 화면에 PIN + 앱 이름 + 요청 권한 표시
 │── pair {pin} ────────────────────►│
 │◄── welcome {token, granted, …} ───┤ (PIN 입력 = 사용자가 권한 승인)
```

### `hello` (앱 → 안경, 연결 후 첫 메시지, id 필수)

```json
{ "t": "hello", "id": 1, "v": 1,
  "app": { "id": "com.example.todo", "name": "할 일", "ver": "1.0.0" },
  "perms": ["mic", "notify"],
  "token": "q2bH…" }
```

- `app.id` — 소문자 역도메인 `^[a-z0-9]+(\.[a-z0-9_-]+)+$`, ≤ 64자. 토큰은 앱 ID에 묶임
- `app.name` — 런처·페어링 화면 이름, ≤ 12자(화면 폭)
- `perms` — 추가 권한(§3.1). `display`, `input`은 항상 포함
- 첫 메시지가 `hello`가 아니면 `err unauthorized` 후 끊음. `hello` 5초 안에 안 오면 끊음

### `pair.pin` (안경 → 앱, 이벤트)
`{"t":"pair.pin","digits":6,"ttl_s":60}` — 안경 화면에 6자리 PIN. 앱은 사용자에게 입력받아 `pair`를 보냄. 사용자가 안경에서 **두 번 탭(거절)** 하면 `err unauthorized` 후 끊김.

### `pair` (앱 → 안경)
`{"t":"pair","id":2,"pin":"483920"}` → 맞으면 `welcome`(아래), 틀리면 `err bad_pin {attempts_left}`. 5회 틀리면 60초 `locked`.

### `welcome` (안경 → 앱, `hello` 또는 `pair` 요청의 결과로 `t:"ok"` 대신 이 형태)

```json
{ "t": "welcome", "id": 2, "proto": 1,
  "token": "q2bH…",
  "granted": ["display", "input", "mic", "notify"],
  "device": { "model": "aiglass_v1", "fw": "1.0.0", "name": "AiGlass-3F2A",
              "display": { "w": 128, "h": 64, "eyes": 2 },
              "caps": ["mic", "camera", "imu", "speaker", "ai", "touch3"],
              "lang": "ko", "tz": "KST-9" },
  "state": "background" }
```

- `token`은 PIN 페어링 때만 들어 있음(앱이 저장해서 다음 `hello`에 사용). 토큰은 128비트 난수 base64url
- 안경은 토큰을 최대 4개 보관(NVS `sdk.tok.N`, 앱 ID + 토큰 해시 + 권한). 5번째 앱을 페어링하면 가장 오래 안 쓴 토큰을 지움. 메뉴 "앱 → 연결 관리"에서 삭제 가능
- `granted` — 실제 허용된 권한. 기기에 없는 기능(`caps`에 없음)의 권한은 빠짐
- 연결 직후 앱은 **background**. 화면을 가지려면 `app.launch` 또는 사용자가 런처에서 선택

### 3.1 권한

| perm | 허용하는 것 | 비고 |
|---|---|---|
| `display` | `display.*` | 기본 |
| `input` | `input`, `head`, `list.*`, `text.scroll`, `menu.select` 이벤트 | 기본 |
| `mic` | `mic.start/stop` | 사용 중 화면 오른쪽 위에 마이크 표시(끌 수 없음) |
| `camera` | `camera.capture` | **촬영 LED + 셔터음 강제**(끌 수 없음), 2초에 1장 |
| `imu` | `imu.start/stop` | 가속도 원값 |
| `notify` | `notify` | background에서도 가능 |
| `dashboard` | `dashboard.widget` | 대시보드 위젯 한 줄 |
| `sound` | `sound.play` | 시스템 효과음만 |
| `ai` | `ai.ask` | 안경에 저장된 사용자 Claude API 키로 호출(사용자 비용) |

## 4. 생명주기 (화면 소유권)

| 상태 | 뜻 |
|---|---|
| `background` | 연결됨, 화면 없음. `display.*`는 **저장만** 되고(`ok {shown:false}`), foreground가 되면 마지막 페이지가 바로 보임 |
| `foreground` | 화면과 입력을 가짐 |

### `app.launch` (앱 → 안경)
`{"t":"app.launch","id":5,"awake":"auto"}` → `ok {state:"foreground"}` 또는 `err busy`
- 시스템이 대시보드/화면꺼짐 상태이고 다른 앱이 foreground가 아닐 때만 성공. 질문·녹음·답변·메뉴·설정·OTA 중엔 `busy`
- 사용자가 직접 메뉴 **"앱" 런처**에서 고르면 언제든 foreground가 됨(`lifecycle reason:"launch"`)
- `awake`: `"auto"`(기본) — 30초 동안 입력·화면 갱신이 없으면 디스플레이 끔(고개 들기·탭으로 다시 켜짐, 그 탭은 앱에 안 감). `"always"` — foreground인 동안 켜둠(텔레프롬프터·자막용, 배터리 주의)

### `app.exit` (앱 → 안경)
foreground를 내려놓고 대시보드로. `ok {state:"background"}`

### `lifecycle` (안경 → 앱, 이벤트)
`{"t":"lifecycle","state":"foreground","reason":"launch"}`

| reason | 언제 |
|---|---|
| `launch` | `app.launch` 성공 또는 사용자가 런처에서 선택 |
| `home` | 사용자가 **뒤쪽 패드 길게**(시스템 홈) |
| `exit` | 사용자가 앱 메뉴에서 "앱 종료" |
| `app` | 앱이 `app.exit` |
| `system` | 시스템이 가져감(배터리 위험, OTA, 전원 끄기, 설정모드) |
| `replaced` | 다른 앱이 foreground가 됨 |

### 시스템 예약 제스처 (앱으로 안 감)
- **뒤쪽 패드(pad 2) 길게** → 홈(앱 background, 대시보드)
- **뒤쪽 패드(pad 2) 두 번 탭** → **앱 메뉴**(페이지 `menu` 항목 ≤ 6 + 시스템 항목 "홈", "앱 종료"). 앞뒤 스와이프로 이동, 탭 선택, 두 번 탭 닫기
- devkit_xiao(패드 1개 + 버튼 2개): 버튼A + 버튼B 동시 1초 = 홈, 버튼B 길게 = 앱 메뉴

## 5. 화면

### 5.1 좌표와 그리기 규칙
- 논리 화면 **128 × 64, 1비트**(켜짐 = 초록 빛, 꺼짐 = 투명). 원점 왼쪽 위. 양안 같은 화면(눈별 정렬은 시스템이 처리)
- 요소는 배열 순서대로 그림(뒤가 위). 각 요소는 **자기 상자 밖으로 절대 그리지 않음**(클리핑)
- 기본은 겹쳐 그리기(OR). `opaque: true`면 먼저 자기 상자를 지움
- 디자인 원칙은 `docs/DESIGN.md`(검은 배경, 큰 밝은 면 금지, 한 화면 한 가지 정보)

### 5.2 공통 필드 (모든 요소)

| 필드 | 타입 | 기본 | 설명 |
|---|---|---|---|
| `id` | str | 필수 | `^[A-Za-z0-9_-]{1,16}$`, 페이지 안에서 고유 |
| `type` | str | 필수 | `text` `list` `image` `progress` `icon` |
| `x`,`y` | int | 0 | −128..255 |
| `w`,`h` | int | 128, 64 | 0..128 / 0..64 |
| `border` | int | 0 | 0 또는 1(1픽셀 테두리) |
| `round` | int | 0 | 테두리 모서리 반지름 0..6 |
| `pad` | int | 0 | 안쪽 여백 0..8 |
| `opaque` | bool | false | 그리기 전에 상자 지움 |
| `invert` | bool | false | 다 그린 뒤 상자 전체 반전(강조) |
| `hidden` | bool | false | 안 그림 |

**내용 상자** = 상자에서 `border + pad`만큼 안쪽: `cx = x+b+p`, `cy = y+b+p`, `cw = w−2(b+p)`, `ch = h−2(b+p)`.

### 5.3 `text`

| 필드 | 타입 | 기본 | 설명 |
|---|---|---|---|
| `text` | str | "" | ≤ 1000자, `\n` 줄바꿈 |
| `font` | str | `normal` | `normal`(한글 12 px, 줄 간격 12) · `large`(숫자 전용 35 px: `0-9 : % - . /` 와 공백. 다른 글자가 있으면 요소 전체가 normal로 그려짐) |
| `align` | str | `left` | `left` `center` `right` (줄마다) |
| `valign` | str | `top` | `top` `middle` `bottom` (전체 줄이 상자에 다 들어갈 때만) |
| `scroll` | int | 0 | 맨 위에 보일 줄 번호 |

- 줄바꿈: 단어 단위, 한글 문장은 글자 단위(펌웨어 `hud_wrap` 규칙). 보이는 줄 수 = `max(1, (ch − 13) / 12 + 1)` → 전체 화면 **5줄 × 한글 약 10자**
- 넘치면 오른쪽 2픽셀에 스크롤바가 생기고 글 폭이 3픽셀 줄어듦
- **포커스된 text**가 넘치면 앞 스와이프 = 한 화면(보이는 줄 −1) 아래, 뒤 스와이프 = 위. 안경이 즉시 처리하고 `text.scroll` 이벤트를 보냄. 끝에서 더 밀면 `edge` 표시와 함께 `text.scroll`만 오고 움직이지 않음

### 5.4 `list`

| 필드 | 타입 | 기본 | 설명 |
|---|---|---|---|
| `items` | str[] | [] | ≤ 20개, 각 ≤ 40자. 폭을 넘으면 `…`로 자름 |
| `selected` | int | 0 | 선택 줄(반전 표시) |

- 줄 높이 12, 보이는 줄 = `max(1, ch / 12)`. 선택 줄이 항상 보이게 안경이 스크롤. 넘치면 스크롤바
- **포커스된 list**: 앞/뒤 스와이프 = 선택 이동(`list.move`), 탭 = `list.select`. 끝에서 멈춤(순환 안 함)

### 5.5 `image`

| 필드 | 타입 | 기본 | 설명 |
|---|---|---|---|
| `data` | str | 필수 | base64, **1비트 행 우선, MSB = 왼쪽, 행마다 바이트 단위 채움**. 1 = 켜짐 |
| `iw`,`ih` | int | 내용 상자 크기 | 이미지 크기, `ceil(iw/8)·ih ≤ 1024` 바이트 |

- 내용 상자 왼쪽 위에 그리고 넘치면 자름. 페이지당 이미지 ≤ 4개
- SDK가 PNG·캔버스·RGBA를 디더링해 이 형식으로 바꿔 줌(`ui.image.fromRGBA`)

### 5.6 `progress`
`value` 0..100 (기본 0). 내용 상자 테두리 + 1픽셀 띄우고 안을 비율만큼 채움.

### 5.7 `icon`
`name` — 내장 12 × 12 아이콘, 내용 상자 가운데. 목록(`sdk/assets/icons.txt`가 기준):
`mic camera battery wifi check cross up down left right play pause stop star heart bell clock music msg home gear warn info dot pin sun cloud rain`. 모르는 이름은 `dot`.

### 5.8 페이지 메시지

#### `display.render` — 페이지 전체 교체
```json
{ "t": "display.render", "id": 9,
  "elements": [
    { "id": "title", "type": "text", "x": 0, "y": 0, "w": 128, "h": 13, "text": "할 일 3개" },
    { "id": "todo", "type": "list", "y": 14, "h": 50, "items": ["우유 사기", "운동", "책 반납"] }
  ],
  "focus": "todo",
  "menu": [ { "id": "clear", "label": "완료 지우기" } ],
  "raw": false }
```
- `elements` ≤ 12개(이미지 ≤ 4), 텍스트 합계 ≤ 2000자
- `focus` — 입력을 받을 text/list 요소 id(없어도 됨)
- `menu` — 앱 메뉴 항목 ≤ 6, `label` ≤ 12자. 생략하면 이전 메뉴 유지 안 함(없음)
- `raw: true` — 안경이 스크롤·리스트 이동을 처리하지 않고 모든 제스처를 `input`으로 보냄(게임 등)
- 결과 `ok {shown, layout}` — `shown`: 지금 화면에 보이는지(foreground), `layout`: 이번에 그린 **text 요소별 줄 정보** `{"<id>": {"lines": 전체 줄 수, "visible": 보이는 줄 수, "top": 맨 위 줄}}` (텔레프롬프터처럼 스크롤을 앱이 계산할 때 사용. `display.update`는 바뀐 text 요소만)

#### `display.update` — 요소 일부 변경 (깜빡임 없음)
```json
{ "t": "display.update", "id": 10,
  "set": [ { "id": "title", "text": "할 일 2개" }, { "id": "todo", "items": ["운동", "책 반납"], "selected": 0 } ],
  "focus": "todo" }
```
- `set` 각 항목은 `id` + 바꿀 필드(`type` 제외 모두 가능). 한 메시지 안의 변경은 **한 번에** 반영
- 없는 id가 하나라도 있으면 아무것도 안 바꾸고 `err not_found`
- `focus`, `menu`, `raw`도 바꿀 수 있음

#### `display.clear`
모든 요소 제거(빈 화면).

#### 속도 제한
`display.*` 초당 20개, 화면은 최대 25 fps로 합쳐서 그림. 넘으면 `rate_limited`.

## 6. 입력 이벤트 (foreground일 때만)

```json
{ "t": "input", "g": "tap", "pad": 0 }
```

| 메시지 | 필드 | 설명 |
|---|---|---|
| `input` | `g`: `tap` `double` `long_start` `long_end` `swipe_fwd` `swipe_back`, `pad`: 0 앞 · 1 가운데 · 2 뒤 (스와이프는 `pad` 없음) | 포커스 요소가 처리하지 않은 제스처 |
| `head` | `state`: `up` `down` | 고개 들기/내리기 |
| `list.move` | `id`, `index` | 포커스 list 선택 이동 |
| `list.select` | `id`, `index`, `item` | 포커스 list에서 탭 |
| `text.scroll` | `id`, `top`, `lines`, `visible`, `edge`: `top`/`bottom`/null | 포커스 text 스크롤 |
| `menu.select` | `id` | 앱 메뉴 항목 선택 |

- 처리 순서: 시스템 예약 제스처 → (`raw`가 아니면) 포커스 요소 → 나머지는 `input`
- 포커스 list가 처리하는 것: `swipe_fwd`, `swipe_back`, `tap`. 포커스 text(넘칠 때): `swipe_fwd`, `swipe_back`
- devkit: 버튼A = `long_start/long_end` pad 0, 버튼B = `double` pad 0, 터치 T1 탭 = `tap` pad 0

## 7. 바이너리 프레임

```
 0      1      2      4             8
 ┌──────┬──────┬──────┬─────────────┬──────────────…
 │ kind │flags │stream│     seq     │ payload
 └──────┴──────┴──────┴─────────────┴──────────────…
  u8     u8     u16 LE  u32 LE
```

| kind | 내용 | seq |
|---|---|---|
| `0x01` | 오디오: PCM S16LE mono 16 kHz | 스트림 시작부터 샘플 번호 |
| `0x02` | JPEG 조각 | 바이트 오프셋 |

flags: bit0 `FIRST`, bit1 `LAST`. `stream` = `mic.start`/`camera.capture` 결과의 `stream`. 조각 payload ≤ 8 KiB.

## 8. 장치 기능

| 요청 | 필드 | 결과 / 이벤트 | 권한 · 조건 |
|---|---|---|---|
| `device.info` | — | `ok {model, fw, name, batt, charging, worn, temp_c, rssi, time, lang, tz}` (`batt` −1 = 모름) | — |
| `mic.start` | `frame_ms`: 20/40/100 (기본 40) | `ok {stream, rate:16000}` → 바이너리 kind 1 | `mic`, foreground. background가 되면 자동 정지(`mic.stopped {reason}`) |
| `mic.stop` | — | `ok` | |
| `camera.capture` | `max_side` 320..1600 (기본 1024), `quality` 5..40 (기본 12, 낮을수록 좋음) | `ok {stream, bytes, w, h}` 다음 바이너리 kind 2 조각들 | `camera`, foreground, 2초에 1번. LED·셔터음 강제 |
| `imu.start` | `hz` 1..25 (기본 10) | `ok` → `imu {ax, ay, az}` (단위 g) | `imu`, foreground |
| `imu.stop` | — | `ok` | |
| `notify` | `title` ≤ 16자, `body` ≤ 80자, `ms` 1000..8000 (기본 4000) | `ok` · 화면 아래쪽 토스트 | `notify`, 5초에 1번 |
| `dashboard.widget` | `text` ≤ 20자 (`""` = 지움) | `ok` · 대시보드 위젯 슬롯(최근 갱신 2개 표시) | `dashboard` |
| `sound.play` | `name`: `start` `ok` `error` `tick` | `ok` | `sound`, foreground |
| `ai.ask` | `q` ≤ 500자, `photo`: bool (기본 false, 찍으면 LED·셔터음) | `ai.chunk {req, text}` … → `ok {answer}` | `ai`, 한 번에 1개 |
| `ping` | — | `ok {time}` | — |

### 장치 상태 이벤트
`device.status {batt, charging, worn}` — 값이 바뀔 때(배터리는 5% 단위).

## 9. 제한 요약

| 항목 | 값 |
|---|---|
| 요소 / 이미지 | 페이지당 12 / 4 |
| 텍스트 | 요소 1000자, 페이지 2000자 |
| 리스트 | 20항목 × 40자 |
| 앱 메뉴 | 6항목 × 12자 |
| 이미지 데이터 | 1024 B (= 128×64) |
| JSON 프레임 | 8 KiB |
| display 요청 | 20/s |
| 알림 | 5 s에 1개 |
| 카메라 | 2 s에 1장 |

## 10. 보안
- 토큰 없는 연결은 `hello`/`pair` 외 모든 요청을 `unauthorized`로 거부
- PIN은 안경 화면에만 표시, 60초 유효, 5회 실패 시 60초 잠금
- 사설 IP에서만 접속. 평문 `ws://`이므로 **공용 Wi-Fi에서 쓰지 말 것** 안내(v2: BLE 암호화 링크 / `wss` 검토)
- 카메라 LED·셔터음, 마이크 표시는 SDK로 끌 수 없음
- 안경은 앱이 보낸 문자열을 그대로 그리기만 함(실행 없음)

## 11. 예시 대화

```
→ {"t":"hello","id":1,"app":{"id":"dev.demo.hello","name":"안녕","ver":"0.1"},"perms":[]}
← {"t":"pair.pin","digits":6,"ttl_s":60}
→ {"t":"pair","id":2,"pin":"483920"}
← {"t":"welcome","id":2,"proto":1,"token":"…","granted":["display","input"],"device":{…},"state":"background"}
→ {"t":"display.render","id":3,"elements":[{"id":"t","type":"text","text":"안녕하세요!","valign":"middle","align":"center"}]}
← {"t":"ok","id":3,"shown":false}
→ {"t":"app.launch","id":4}
← {"t":"ok","id":4,"state":"foreground"}
← {"t":"lifecycle","state":"foreground","reason":"launch"}
← {"t":"input","g":"tap","pad":0}
```

## 12. Even Realities Even Hub와 비교 (벤치마킹 메모)

| | Even Hub (G2) | AiGlass Hub |
|---|---|---|
| 앱 실행 위치 | 휴대폰 Even 앱 안 WebView | 휴대폰·PC·서버 어디서나(WebSocket) |
| 연결 | 휴대폰 ↔ 안경 BLE (앱은 브리지 사용) | 앱 ↔ 안경 Wi-Fi 직접 (v2 BLE 중계) |
| 화면 | 576×288 4비트 회색, 텍스트·리스트·이미지 컨테이너 | 128×64 1비트, text·list·image·progress·icon |
| 갱신 | 전체 재구성(깜빡임) + 텍스트만 부분 갱신 | 모든 요소 부분 갱신(`display.update`) |
| 입력 | 컨테이너 1개가 입력 캡처, 리스트 선택 이벤트 | `focus` 요소 1개, list/text 스크롤을 안경이 처리 |
| 메뉴 | 탭 후 길게 = contextual menu(앱 항목 ≤ 10) | 뒤쪽 패드 두 번 탭 = 앱 메뉴(≤ 6) |
| 위젯 | 대시보드 Widget(JSON 선언) | `dashboard.widget` 한 줄 |
| 센서 | 마이크, IMU (카메라 없음) | 마이크, **카메라**, IMU, 효과음, 내장 AI |
| 배포 | `.ehpk` 패키지 + 스토어 심사 | 필요 없음 — 내 PC·폰에서 실행하고 PIN으로 페어링(본인 사용 목적) |

구조 아이디어(앱은 밖, 안경은 단말 + 선언형 컨테이너)만 참고했고, 코드·이름·메시지 형식은 모두 새로 설계했습니다.

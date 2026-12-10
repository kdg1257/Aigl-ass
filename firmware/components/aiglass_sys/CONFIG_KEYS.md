# AiGlass 설정 키 (NVS 네임스페이스 `aiglass`)

명세 §7.1의 키 이름이 모두 15자 이하라 **축약 없이 그대로 NVS 키**로 씁니다. 매크로는 `aiglass_cfg.h`의 `CFG_*`.
정수는 쓰기·읽기 모두 범위로 잘립니다. 🔒 = 비밀값(설정 웹페이지가 값을 돌려주지 않고 "저장됨" 여부만 표시).

| 키 | 타입 | 기본값 | 범위 / 허용값 | 비고 |
|---|---|---|---|---|
| `wifi.N.ssid` (N=0..4) | str ≤32 | "" | | 0이 최우선 |
| `wifi.N.pass` 🔒 | str | "" | "" (개방) 또는 8~63자, 64자 hex | |
| `ai.key` 🔒 | str ≤256 | "" | | Anthropic API 키 |
| `ai.model` | str | `claude-opus-5-5` | | |
| `ai.effort` | str | `low` | low/medium/high/xhigh/max | |
| `ai.lang` | str | `ko` | | |
| `ai.sys` | str ≤1500 | "" | | 비면 기본 프롬프트 |
| `stt.provider` | str | `openai` | openai/google | |
| `stt.key` 🔒 | str | "" | | |
| `tts.provider` | str | `none` | none/openai/google | |
| `tts.key` 🔒 | str | "" | | |
| `disp.mode` | str | `binocular` | binocular/left/right | |
| `disp.bright` | int | 128 | 0~200 | 눈 보호 상한 200 |
| `disp.L.mirror` | int | 1 | 0/1 | 왼쪽은 거울상 |
| `disp.R.mirror` | int | 0 | 0/1 | 오른쪽은 반사 두 번이라 거울상 아님 (명세 v1.7) |
| `disp.L.rot` / `disp.R.rot` | int | 0 | 0/180 | 90 이상은 180으로 |
| `disp.L.dx` `disp.L.dy` `disp.R.dx` `disp.R.dy` | int | 0 | −8~8 | 양안 정렬 |
| `aud.vol` | int | 50 | 0~80 | 청력 보호 상한 80 |
| `pwr.autooff` | int (분) | 30 | 0~600 | 0 = 끄지 않음, USB 연결 중엔 동작 안 함 |
| `cam.keep` | int | 0 | 0/1 | 사진 보관 |
| `sys.tz` | str | `KST-9` | POSIX TZ | WS3 추가 |
| `ota.url` | str | "" | https URL | 온라인 업데이트 매니페스트, WS3 추가 |
| `sys.setup` | int | 0 | 0/1 | 설정 웹에서 저장하면 1 (0이면 부팅 시 설정모드), WS3 추가 |
| `sdk.tok.0` ~ `sdk.tok.3` 🔒 | str ≤128 | "" | | 개발자 SDK 페어링 토큰 (WS5가 씀) |

내부용 네임스페이스 `aiglass_rt`(빠른 재연결 캐시 `wifi_fast`)는 설정 초기화 대상이 아닙니다.

## OTA 매니페스트 (`ota.url`)
```json
{ "version": "1.0.1",
  "builds": { "aiglass_v1": "https://…/aiglass-aiglass_v1-app-1.0.1.bin",
              "devkit_xiao": "https://…/aiglass-devkit_xiao-app-1.0.1.bin" } }
```

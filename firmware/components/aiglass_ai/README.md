# aiglass_ai — Claude, STT, TTS 클라이언트 (WS4)

ESP32-S3에서 SDK 없이 `esp_http_client`로 직접 HTTPS를 부른다. 공개 API는 명세 §7.4 그대로이고 `include/aiglass_ai.h`에 있다.

| 함수 | 설명 |
|---|---|
| `ai_claude_ask(question, jpeg, len, on_text, ctx, &full)` | Claude Messages API 스트리밍. 글자가 오는 대로 `on_text` 호출. 사진이 있으면 이번 질문에만 base64 JPEG로 붙임 |
| `ai_claude_reset()` | 대화 기억(최근 3턴) 지우기 |
| `ai_stt_transcribe(pcm, samples, &text)` | 16kHz 녹음 → OpenAI 음성인식 (`stt.model`, 기본 gpt-4o-mini-transcribe) |
| `ai_tts_speak(text)` | `tts.provider` = none(기본) / openai / google |
| `ai_last_error()`, `ai_cancel()` | 한 줄 한국어 오류, 진행 중 요청 중단 |

## Claude 요청

- `POST https://api.anthropic.com/v1/messages`, 헤더 `x-api-key`, `anthropic-version`, `anthropic-beta: server-side-fallback-2026-07-01`
- 본문: `model` (기본 `claude-opus-5-5`), `max_tokens` 1024, `stream: true`, `thinking: {type: "adaptive"}`, `output_config.effort` (기본 low), `fallbacks: "default"`, HUD용 한국어 시스템 프롬프트(짧게, 마크다운 없이)
- 기록은 텍스트만 보관하고 사진은 현재 질문에만 넣는다 (메모리 절약, 사진 질문은 기록에 "[사진] " 표시)
- SSE: `text_delta`만 화면으로 보냄. 생각(thinking) 조각은 버림. `stop_reason: "refusal"`이면 받던 글을 지우고 "그 질문에는 답할 수 없어요."를 보여 줌 (`on_text`에 `\f`로 시작하는 조각 = 화면 지우고 다시)
- HTTP 오류는 "API 키 오류", "요청 한도 초과", "서버 혼잡, 잠시 후" 같은 한 줄로 바꿈

## 구조

`src/ai_json` (작은 JSON 토크나이저, 점 경로 조회), `src/ai_sse` (증분 SSE 파서), `src/ai_buf` (자라는 버퍼, JSON 이스케이프, base64), `src/ai_claude_req` (요청 본문, 기록, 스트림 이벤트 처리), `src/ai_port.h` (HTTP, 설정, 메모리 추상화). `port/ai_port_esp.c`가 ESP 구현, 시뮬레이터는 libcurl 구현.

## 설정 키

`ai.key`, `ai.model`, `ai.effort`, `ai.lang`, `ai.sys`, `stt.provider`, `stt.key`, `stt.model`, `tts.provider`, `tts.key`, `tts.voice` — 키는 NVS에 저장되고 설정 웹은 다시 보여 주지 않는다.

## 테스트

`firmware/sim/tests/test_ai.c` — 가짜 HTTP로 610개 검사 (JSON, SSE 조각 경계, 요청 본문, 거절, 폴백, 오류 메시지, multipart, WAV). ASan/UBSan 통과.

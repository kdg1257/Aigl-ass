/* 설정 키 (명세 §7.1). WS3의 CONFIG_KEYS.md 축약표가 나오면 여기만 고친다. */
#pragma once
#define AIK_API_KEY     "ai.key"
#define AIK_MODEL       "ai.model"
#define AIK_EFFORT      "ai.effort"
#define AIK_LANG        "ai.lang"
#define AIK_SYS         "ai.sys"
#define AIK_STT_PROV    "stt.provider"
#define AIK_STT_KEY     "stt.key"
#define AIK_STT_MODEL   "stt.model"     /* 선택, 명세 외 — 없으면 기본 모델 */
#define AIK_TTS_PROV    "tts.provider"
#define AIK_TTS_KEY     "tts.key"
#define AIK_TTS_VOICE   "tts.voice"     /* 선택, 명세 외 */

#define AI_DEFAULT_MODEL   "claude-opus-5-5"
#define AI_DEFAULT_EFFORT  "low"

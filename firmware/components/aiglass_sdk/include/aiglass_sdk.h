/*
 * aiglass_sdk — AiGlass Hub 개발자 SDK 서버 (ARCHITECTURE.md §7.6, sdk/PROTOCOL.md)
 *
 * 휴대폰·PC 의 앱이 ws://aiglass.local/sdk 로 붙어 화면(요소 목록)·입력·마이크·카메라·IMU·알림을 쓴다.
 * WS3 의 HTTP 서버(sys_httpd())에 /sdk 를 등록하고, 화면은 hud_gfx 로 그린다.
 *
 * 상태머신(WS4 main/app) 연동 — 아래 함수는 모두 아무 태스크에서 불러도 됨(내부 뮤텍스):
 *   sdk_set_app_cb(cb, ctx)   이벤트 콜백 등록 (WANTS_FOREGROUND / FRAME_READY / EXITED / DISCONNECTED / OVERLAY)
 *   sdk_foreground(true)      ST_APP 진입 (앱에 lifecycle foreground) / false = 이탈(홈 등)
 *   sdk_input(&d, id)         ST_APP 의 입력(+ 오버레이 중 두 번 탭). true = SDK 가 소비
 *   sdk_render(fb)            ST_APP 화면 그리기 (FRAME_READY 때)
 *   sdk_overlay(fb)           모든 화면 위에 덮어 그리기(알림 토스트, 페어링 PIN, 앱 마이크 표시)
 *   sdk_keep_awake()          true = ST_APP 자동 화면 꺼짐 금지(앱이 awake:"always")
 *   sdk_app_count/name/launch 메뉴 "앱" 런처
 *   sdk_widget_text(slot)     대시보드 위젯 2칸(최근 갱신 순), NULL = 없음
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "aiglass_events.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    SDK_APP_EVT_WANTS_FOREGROUND = 0,   /* 앱이 화면을 원함 → 가능하면 ST_APP 으로 가고 sdk_foreground(true) (500 ms 안에) */
    SDK_APP_EVT_FRAME_READY      = 1,   /* 앱 화면이 바뀜 → ST_APP 이면 sdk_render */
    SDK_APP_EVT_EXITED           = 2,   /* 앱이 화면을 내려놓음(app.exit, 앱 메뉴 "홈/앱 종료") → DASHBOARD */
    SDK_APP_EVT_DISCONNECTED     = 3,   /* foreground 앱 연결 끊김 → DASHBOARD */
    SDK_APP_EVT_OVERLAY          = 4,   /* 오버레이가 생기거나 사라짐 → 화면 켜고 다시 그림 */
} sdk_app_evt_t;

typedef void (*sdk_app_cb_t)(sdk_app_evt_t evt, void *ctx);

/* 시작: aiglass_sys_init() 뒤에 한 번. /sdk WebSocket 등록 + 작업 태스크 생성 */
esp_err_t   sdk_start(void);
void        sdk_stop(void);

void        sdk_set_app_cb(sdk_app_cb_t cb, void *ctx);
void        sdk_foreground(bool fg);
bool        sdk_input(const aiglass_evt_data_t *d, aiglass_evt_id_t id);
void        sdk_render(uint8_t *fb /* 1024 B, SSD1306 page 형식 = hud_fb_t.px */);
bool        sdk_overlay(uint8_t *fb);
bool        sdk_keep_awake(void);

int         sdk_app_count(void);              /* 페어링된(인증된) 연결 앱 수 */
const char *sdk_app_name(int i);              /* 런처 표시 이름, 범위 밖이면 "" */
void        sdk_launch(int i);                /* 사용자가 런처에서 선택 → WANTS_FOREGROUND */
const char *sdk_widget_text(int slot);        /* 0, 1 */

#ifdef __cplusplus
}
#endif

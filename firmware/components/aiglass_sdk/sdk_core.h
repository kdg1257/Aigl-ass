/* aiglass_sdk 내부: 플랫폼 독립 프로토콜 코어 (호스트 테스트 가능). ESP-IDF 연결은 sdk_esp.c.
 * 코어 함수는 스레드 안전하지 않음 — 포트(sdk_esp.c)가 뮤텍스로 감싸서 부른다. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "cJSON.h"
#include "hud_gfx.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SDK_MAX_CONN   4
#define SDK_TOKENS     4
#define SDK_PROTO      1

enum {   /* 권한 비트 */
    SDK_P_DISPLAY = 1 << 0, SDK_P_INPUT = 1 << 1, SDK_P_MIC = 1 << 2, SDK_P_CAMERA = 1 << 3, SDK_P_IMU = 1 << 4,
    SDK_P_NOTIFY = 1 << 5, SDK_P_DASHBOARD = 1 << 6, SDK_P_SOUND = 1 << 7, SDK_P_AI = 1 << 8,
};

typedef struct {
    /* 전송 */
    void    (*send_text)(int conn, const char *s);
    void    (*send_bin)(int conn, const uint8_t *b, size_t n);
    void    (*close)(int conn);
    /* 시스템 */
    int64_t (*now_ms)(void);
    void    (*random)(uint8_t *buf, size_t n);
    void    (*sha256)(const uint8_t *in, size_t n, uint8_t out[32]);
    bool    (*tok_get)(int slot, char *buf, size_t cap);     /* NVS sdk.tok.N */
    void    (*tok_set)(int slot, const char *val);           /* "" = 지움 */
    void    (*app_event)(int evt);                           /* sdk_app_evt_t → WS4 콜백 */
    void    (*device_info)(cJSON *out);                      /* model fw name batt charging worn temp_c rssi time lang tz */
    uint32_t caps;                                           /* 지원 권한 비트(SDK_P_MIC 등) */
    const char *model, *fw, *name;
    /* 장치 기능: 비동기. 결과는 sdk_core_* 콜백으로 */
    bool    (*mic_start)(int frame_ms);                      /* 프레임마다 sdk_core_audio() */
    void    (*mic_stop)(void);
    bool    (*camera_capture)(int conn, int rid, int max_side, int quality);   /* → sdk_core_camera_done() */
    bool    (*imu_start)(int hz);                            /* → sdk_core_imu() */
    void    (*imu_stop)(void);
    bool    (*ai_ask)(int conn, int rid, const char *q, bool photo);         /* → sdk_core_ai_chunk/done() */
    void    (*sound)(const char *name);
} sdk_port_t;

void sdk_core_init(const sdk_port_t *port);
void sdk_core_deinit(void);

/* 연결 */
bool sdk_core_open(int conn);                  /* false = 꽉 참(포트가 닫음) */
void sdk_core_closed(int conn);
void sdk_core_text(int conn, const char *json, size_t len);
void sdk_core_tick(void);                      /* 100 ms 마다: 시간 초과(hello 5 s, PIN 60 s, launch 500 ms, 토스트) */

/* 상태머신 쪽 (aiglass_sdk.h 의 같은 이름 함수가 부름) */
void        sdk_core_foreground(bool fg);
bool        sdk_core_input(const char *g, int pad);   /* g: tap double long_start long_end swipe_fwd swipe_back head_up head_down */
void        sdk_core_render(hud_fb_t *fb);
bool        sdk_core_overlay(hud_fb_t *fb);
bool        sdk_core_keep_awake(void);
int         sdk_core_app_count(void);
const char *sdk_core_app_name(int i);
void        sdk_core_launch(int i);
const char *sdk_core_widget_text(int slot);

/* 장치 결과 */
void sdk_core_audio(const int16_t *pcm, size_t samples);
void sdk_core_camera_done(int conn, int rid, const uint8_t *jpeg, size_t len, int w, int h, const char *err_code);
void sdk_core_imu(float ax, float ay, float az);
void sdk_core_ai_chunk(int conn, int rid, const char *text);
void sdk_core_ai_done(int conn, int rid, const char *answer, const char *err_code);
void sdk_core_device_status(int batt, bool charging, bool worn);
void sdk_core_system_takeover(void);           /* 배터리 위험·OTA·전원 끄기: foreground 앱을 reason "system" 으로 내림 */

#ifdef __cplusplus
}
#endif

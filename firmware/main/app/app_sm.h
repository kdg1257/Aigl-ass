/*
 * AiGlass 앱 상태머신 (명세 v1.x §7.5) — 하드웨어·네트워크와 분리된 순수 로직.
 * 입력(app_ev_t)과 현재 시각을 받아 상태를 바꾸고, 부수효과는 app_ops_t 콜백으로 요청한다.
 * 기기(app_ctrl.c + FreeRTOS)와 PC 시뮬레이터, 호스트 테스트가 같은 코드를 쓴다.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    ST_BOOT = 0,     /* 로고 0.5초 */
    ST_OFF,          /* 화면 꺼짐 */
    ST_DASH,         /* 대시보드: 시간·배터리·Wi-Fi·마지막 답 */
    ST_LISTEN,       /* 녹음 중 */
    ST_CAPTURE,      /* 찰칵 */
    ST_PHOTO_WAIT,   /* 사진 찍음, 3초 안에 길게 누르면 음성 질문, 아니면 "이게 뭐야?" */
    ST_THINK,        /* STT + Claude 대기 */
    ST_ANSWER,       /* 답 스트리밍/표시 */
    ST_MENU,
    ST_ADJUST,       /* 밝기/볼륨 값 조절 */
    ST_ALIGN,        /* 양안 정렬 */
    ST_SETUP,        /* 설정 모드(SoftAP) */
    ST_INFO,
    ST_OTA,          /* 업데이트 진행 */
    ST_ERROR,
    ST_BYE,          /* 끄는 중 */
    ST_NOTE,         /* 빠른 메모 녹음 (뒤쪽 패드 길게) */
    ST_APP,          /* SDK 앱(WS5)이 화면을 잡음 — 입력은 앱으로 */
    ST__COUNT
} app_state_t;

typedef enum {
    /* aiglass_sys 이벤트 (§7.2) */
    IN_TAP = 0, IN_DOUBLE, IN_LONG_START, IN_LONG_END, IN_SWIPE_FWD, IN_SWIPE_BACK,
    IN_HEAD_UP, IN_HEAD_DOWN, IN_WORN, IN_REMOVED, IN_BATT_LOW, IN_BATT_CRIT, IN_CHARGING,
    IN_WIFI_UP, IN_WIFI_DOWN, IN_CFG_CHANGED, IN_OTA_AVAIL, IN_POWER_OFF_REQ,
    IN_SETUP_STARTED, IN_SETUP_STOPPED, IN_TIME_SYNCED, IN_OTA_PROGRESS,
    /* 작업 결과 (컨트롤러 → 상태머신). job 번호가 맞을 때만 반영 */
    IN_REC_DONE,     /* value = 녹음 ms */
    IN_PHOTO_DONE, IN_PHOTO_FAIL,
    IN_STT_DONE,     /* text = 인식 결과 */
    IN_AI_TEXT,      /* text = 스트리밍 조각 ("\f"로 시작하면 지우고 다시) */
    IN_AI_DONE,      /* text = 최종 답 */
    IN_FAIL,         /* text = 한 줄 오류 */
    IN_MIC_LEVEL,    /* value = 0..100 */
    IN_TEMP,         /* value = 칩 온도 °C */
    IN_BATT,         /* value = 배터리 % (-1 모름), pad = 1이면 추정값(게이지 없음) */
    IN_APP_START,    /* SDK 앱이 화면 점유 시작 */
    IN_APP_END,      /* SDK 앱 종료/연결 끊김 */
    IN_APP_DIRTY,    /* SDK 앱 화면 갱신 요청 */
    IN_OVERLAY,      /* SDK 오버레이(알림 토스트, 페어링 PIN 등) value 1=보임 0=사라짐 */
    IN__COUNT
} app_in_t;

typedef struct {
    app_in_t in;
    int32_t  value;
    int32_t  pad;       /* 터치 패드 (0=앞 … 2=뒤) */
    uint32_t job;
    const char *text;   /* 상태머신은 복사만 함 (소유권 없음) */
} app_ev_t;

/* 부수효과 — 컨트롤러/시뮬레이터/테스트가 구현. 모두 즉시 리턴(블로킹 작업은 컨트롤러가 작업 태스크로) */
typedef struct {
    void *ctx;
    void (*mic_start)(void *ctx, uint32_t job);              /* 녹음 시작 (최대 15초 후 스스로 멈추고 REC_DONE) */
    void (*mic_stop)(void *ctx);                             /* → REC_DONE */
    void (*capture)(void *ctx, uint32_t job, uint16_t max_side); /* 촬영 LED는 BSP가 강제 */
    /* STT(녹음이 있으면) → Claude(사진 있으면 같이). question==NULL이면 녹음 STT 결과 사용 */
    void (*ask)(void *ctx, uint32_t job, bool use_audio, bool use_photo, const char *question);
    void (*cancel)(void *ctx);                               /* 진행 중 녹음/요청 중단, 사진 폐기 */
    void (*sound)(void *ctx, const char *name);              /* "start","ok","error","shutter","boot" */
    void (*speak)(void *ctx, const char *text);              /* TTS (tts.provider=none이면 무시) */
    void (*screen)(void *ctx, bool on);                      /* 패널 전원 + sys_screen_state */
    void (*brightness)(void *ctx, int level);
    void (*volume)(void *ctx, int pct);
    void (*save_int)(void *ctx, const char *key, int32_t v);
    void (*save_str)(void *ctx, const char *key, const char *v);
    int32_t (*load_int)(void *ctx, const char *key, int32_t def);
    const char *(*load_str)(void *ctx, const char *key, const char *def);
    void (*eye_preview)(void *ctx, int eye, int dx, int dy, int rot); /* 정렬 화면 실시간 (rot 0/180) */
    void (*disp_mode)(void *ctx, int mode);                  /* 0 양안, 1 왼쪽, 2 오른쪽 */
    void (*setup)(void *ctx, bool start);
    void (*setup_info)(void *ctx, char *ssid, char *pass, char *url, char *pin); /* 각 버퍼 ≥ 33 */
    void (*ota_start)(void *ctx);
    void (*power_off)(void *ctx);
    void (*activity)(void *ctx);
    void (*reset_chat)(void *ctx);
    void (*transcribe)(void *ctx, uint32_t job);             /* 녹음 → STT만 → IN_STT_DONE (메모용) */
    void (*app_input)(void *ctx, app_in_t in, int pad);       /* ST_APP에서 입력 전달 (WS5 SDK) */
    int  (*app_count)(void *ctx);
    const char *(*app_name)(void *ctx, int i);
    void (*app_launch)(void *ctx, int i);                     /* → SDK가 화면 요청 → IN_APP_START */
    const char *(*widget)(void *ctx, int slot);              /* 대시보드 앱 위젯 0..1 (NULL=없음) */
    bool (*app_keep_awake)(void *ctx);                        /* ST_APP에서 true면 화면 자동 꺼짐 없음 */
} app_ops_t;

#define APP_ANS_MAX   1536
#define APP_Q_MAX     256

typedef struct app_sm_s {
    app_state_t st, prev_menu_st;
    uint32_t t_enter, t_input, now;
    uint32_t job;
    bool dirty;
    /* 세션 데이터 */
    bool have_photo, use_audio;
    uint32_t rec_start;
    int mic_level;
    char question[APP_Q_MAX];
    char answer[APP_ANS_MAX];
    size_t ans_len;
    bool ans_done;
    int page, pages;               /* pages = screens_answer_pages(answer) */
    uint32_t page_shown_at;
    uint32_t manual_until;         /* 수동 넘김 후 자동 넘김 정지 */
    char last_answer[160];
    char err[64];
    /* 대시보드 */
    char notes[3][120];            /* 최신이 0 */
    int  note_count;
    int  dash_card;                /* 아래쪽 카드: 0 마지막 답, 1.. 메모 */
    bool head_up;                  /* 답변 중 고개 들기 → 질문(맥락) 표시 */
    char toast[48];
    uint32_t toast_until;
    /* 시스템 상태 */
    int battery;                   /* -1 모름 */
    bool batt_est;                 /* 추정값 → 화면에 "~80%" */
    bool batt_low, charging, wifi, time_ok, ota_avail, hot, worn;
    int temp_c, ota_pct;
    uint32_t last_sec;
    /* 메뉴 */
    int menu_idx;
    bool applist;                  /* 메뉴가 '앱' 목록을 보여 주는 중 */
    int adj_item;                  /* 0 밝기, 1 볼륨 */
    int adj_value;
    int align_field;               /* 0 L.dx 1 L.dy 2 R.dx 3 R.dy 4 L.rot 5 R.rot */
    int align_v[6];
    int disp_mode;
    char setup_ssid[33], setup_pass[33], setup_url[33], setup_pin[33];
    bool setup_ready;
    bool setup_from_menu;          /* 메뉴에서 들어왔으면 닫을 때 메뉴로, 첫 부팅·외부 진입이면 대시보드로 */
    bool powered_off;              /* BYE에서 power_off 한 번만 */
    bool overlay;                  /* SDK 오버레이 표시 중 → 자동 꺼짐 보류 */
    bool app_dim;                  /* ST_APP인데 무입력 30초로 화면만 끈 상태 */
    uint32_t app_active_at;        /* ST_APP 마지막 입력/프레임 */
    app_ops_t ops;
} app_sm_t;

/* 메뉴 */
typedef enum { MENU_APPS = 0, MENU_BRIGHT, MENU_VOLUME, MENU_MODE, MENU_ALIGN, MENU_NEWCHAT, MENU_SETUP, MENU_INFO, MENU_OFF, MENU__COUNT } menu_item_t;
extern const char *const APP_MENU_LABELS[MENU__COUNT];

/* 시간 상수 (ms) */
#define T_BOOT          500
#define T_DASH          5000
#define T_CAPTURE       400
#define T_PHOTO_WAIT    3000
#define T_LISTEN_MAX    15000
#define T_THINK_MAX     60000
#define T_ANSWER_IDLE   20000
#define T_PAGE          3500
#define T_MENU_IDLE     15000
#define T_ERROR         3000
#define T_BYE           1200
#define T_MIN_REC       350
#define T_TOAST         1500
#define T_APP_IDLE      30000
#define ALIGN_FIELDS    6
#define PAD_REAR        2          /* 뒤쪽 패드: 길게 = 메모, ST_APP에서는 홈 */

void app_sm_init(app_sm_t *sm, const app_ops_t *ops, uint32_t now);
void app_sm_handle(app_sm_t *sm, const app_ev_t *ev, uint32_t now);
void app_sm_tick(app_sm_t *sm, uint32_t now);

const char *app_state_name(app_state_t st);

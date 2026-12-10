/* 상태머신 호스트 테스트 (WS4) — 가짜 ops로 부수효과를 기록하고 흐름을 검사한다. */
#include "tinytest.h"
#include "app_sm.h"
#include "screens.h"
#include "hud_gfx.h"
#include <stdlib.h>

/* ── 가짜 ops ─────────────────────────────────────── */
typedef struct {
    char log[4096];
    uint32_t last_job;
    bool use_audio, use_photo;
    char question[128];
    int cancels, screen_on, power_off, app_inputs, last_app_in, last_app_pad, launched;
    int saved_int[8]; char saved_key[8][24]; int nsaved;
    char saved_str[32];
    int napps;
    const char *widgets[2];
    const char *wifi_ssid;
} fake_t;

static fake_t F_;

static void lg(const char *s) { strncat(F_.log, s, sizeof F_.log - strlen(F_.log) - 2); strcat(F_.log, ","); }
static void f_mic_start(void *c, uint32_t job) { F_.last_job = job; lg("mic_start"); }
static void f_mic_stop(void *c) { lg("mic_stop"); }
static void f_capture(void *c, uint32_t job, uint16_t s) { F_.last_job = job; lg(s == 640 ? "capture640" : "capture"); }
static void f_ask(void *c, uint32_t job, bool a, bool p, const char *q)
{ F_.last_job = job; F_.use_audio = a; F_.use_photo = p; snprintf(F_.question, sizeof F_.question, "%s", q ? q : ""); lg("ask"); }
static void f_cancel(void *c) { F_.cancels++; lg("cancel"); }
static void f_sound(void *c, const char *n) { char b[32]; snprintf(b, sizeof b, "snd:%s", n); lg(b); }
static void f_speak(void *c, const char *t) { lg("speak"); }
static void f_screen(void *c, bool on) { F_.screen_on = on; lg(on ? "scr_on" : "scr_off"); }
static void f_bright(void *c, int v) { lg("bright"); }
static void f_volume(void *c, int v) { lg("volume"); }
static void f_save_int(void *c, const char *k, int32_t v)
{ if (F_.nsaved < 8) { snprintf(F_.saved_key[F_.nsaved], 24, "%s", k); F_.saved_int[F_.nsaved++] = v; } lg("save_int"); }
static void f_save_str(void *c, const char *k, const char *v) { snprintf(F_.saved_str, sizeof F_.saved_str, "%s=%s", k, v); lg("save_str"); }
static int32_t f_load_int(void *c, const char *k, int32_t d) { return d; }
static const char *f_load_str(void *c, const char *k, const char *d) { if (!strcmp(k, "wifi.0.ssid")) return F_.wifi_ssid; return d; }
static int last_rot[2];
static void f_eye(void *c, int e, int dx, int dy, int rot) { last_rot[e] = rot; lg("eye"); }
static bool keep_awake;
static bool f_keep(void *c) { return keep_awake; }
static void f_mode(void *c, int m) { lg("mode"); }
static void f_setup(void *c, bool on) { lg(on ? "setup_on" : "setup_off"); }
static void f_setup_info(void *c, char *a, char *b, char *u, char *p) { strcpy(a, "AiGlass-1"); strcpy(b, "pw"); strcpy(u, "http://192.168.4.1"); strcpy(p, "123456"); }
static void f_ota(void *c) { lg("ota"); }
static void f_power_off(void *c) { F_.power_off++; lg("power_off"); }
static void f_reset(void *c) { lg("reset_chat"); }
static void f_transcribe(void *c, uint32_t job) { F_.last_job = job; lg("transcribe"); }
static void f_app_input(void *c, app_in_t in, int pad) { F_.app_inputs++; F_.last_app_in = in; F_.last_app_pad = pad; }
static int f_app_count(void *c) { return F_.napps; }
static const char *f_app_name(void *c, int i) { return i == 0 ? "번역" : "내비"; }
static void f_launch(void *c, int i) { F_.launched = i + 1; lg("launch"); }
static const char *f_widget(void *c, int s) { return F_.widgets[s]; }

static const app_ops_t OPS = {
    .mic_start = f_mic_start, .mic_stop = f_mic_stop, .capture = f_capture, .ask = f_ask, .cancel = f_cancel,
    .sound = f_sound, .speak = f_speak, .screen = f_screen, .brightness = f_bright, .volume = f_volume,
    .save_int = f_save_int, .save_str = f_save_str, .load_int = f_load_int, .load_str = f_load_str,
    .eye_preview = f_eye, .disp_mode = f_mode, .setup = f_setup, .setup_info = f_setup_info, .ota_start = f_ota,
    .power_off = f_power_off, .reset_chat = f_reset, .transcribe = f_transcribe,
    .app_input = f_app_input, .app_count = f_app_count, .app_name = f_app_name, .app_launch = f_launch, .widget = f_widget, .app_keep_awake = f_keep,
};

static app_sm_t SM;
static uint32_t T;

static void ev(app_in_t in, int32_t value, int pad, uint32_t job, const char *text)
{
    app_ev_t e = { .in = in, .value = value, .pad = pad, .job = job, .text = text };
    app_sm_handle(&SM, &e, T);
}
static void in0(app_in_t in) { ev(in, 0, 0, 0, NULL); }
static void adv(uint32_t ms) { for (uint32_t i = 0; i < ms; i += 50) { T += 50; app_sm_tick(&SM, T); } }
static bool logged(const char *s) { return strstr(F_.log, s) != NULL; }
static void clear_log(void) { F_.log[0] = 0; }

/* 부팅 후 대시보드에서 시작 */
static void boot(void)
{
    memset(&F_, 0, sizeof F_);
    F_.wifi_ssid = "MyWiFi";
    T = 1000;
    app_sm_init(&SM, &OPS, T);
    adv(T_BOOT + 50);
}

/* 끝까지 답 받기 */
static void answer(const char *text)
{
    ev(IN_AI_TEXT, 0, 0, SM.job, text);
    ev(IN_AI_DONE, 0, 0, SM.job, text);
}

/* ── 테스트 ───────────────────────────────────────── */
static void test_boot(void)
{
    boot();
    CHECK(SM.st == ST_DASH);
    CHECK(F_.screen_on);
    CHECK(logged("snd:boot"));
    adv(T_DASH + 100);
    CHECK(SM.st == ST_OFF);
    CHECK(!F_.screen_on);

    /* Wi-Fi 설정 없으면 설정 모드로 */
    memset(&F_, 0, sizeof F_);
    F_.wifi_ssid = "";
    T = 1000;
    app_sm_init(&SM, &OPS, T);
    adv(T_BOOT + 50);
    CHECK(SM.st == ST_SETUP);
    CHECK(logged("setup_on"));
    ev(IN_SETUP_STARTED, 0, 0, 0, NULL);
    CHECK(SM.setup_ready);
    CHECK_STR(SM.setup_pin, "123456");
    in0(IN_DOUBLE);
    CHECK(logged("setup_off"));
    CHECK(SM.st == ST_DASH);          /* 첫 부팅 설정 모드 → 닫으면 대시보드 */
    /* 메뉴에서 들어간 설정 모드 → 닫으면 메뉴 */
    in0(IN_SWIPE_FWD);
    while (SM.menu_idx != MENU_SETUP) in0(IN_SWIPE_FWD);
    in0(IN_TAP);
    CHECK(SM.st == ST_SETUP);
    ev(IN_SETUP_STARTED, 0, 0, 0, NULL);
    in0(IN_DOUBLE);
    CHECK(SM.st == ST_MENU);
}

static void test_push_to_talk(void)
{
    boot();
    in0(IN_LONG_START);
    CHECK(SM.st == ST_LISTEN);
    CHECK(logged("snd:start"));
    CHECK(logged("mic_start"));
    uint32_t job = F_.last_job;
    adv(1200);
    in0(IN_LONG_END);
    CHECK(logged("mic_stop"));
    ev(IN_REC_DONE, 1200, 0, job, NULL);
    CHECK(SM.st == ST_THINK);
    CHECK(F_.use_audio && !F_.use_photo);
    CHECK_STR(F_.question, "");
    ev(IN_STT_DONE, 0, 0, job, "오늘 날씨 어때?");
    CHECK_STR(SM.question, "오늘 날씨 어때?");
    ev(IN_AI_TEXT, 0, 0, job, "맑고 ");
    CHECK(SM.st == ST_ANSWER);
    ev(IN_AI_TEXT, 0, 0, job, "따뜻해요.");
    CHECK_STR(SM.answer, "맑고 따뜻해요.");
    ev(IN_AI_DONE, 0, 0, job, "맑고 따뜻해요.");
    CHECK(SM.ans_done);
    CHECK_STR(SM.last_answer, "맑고 따뜻해요.");
    CHECK(logged("snd:ok"));
    CHECK(logged("speak"));
    adv(T_ANSWER_IDLE + 100);
    CHECK(SM.st == ST_OFF);
}

static void test_short_press_cancels(void)
{
    boot();
    in0(IN_LONG_START);
    uint32_t job = F_.last_job;
    in0(IN_LONG_END);
    ev(IN_REC_DONE, 120, 0, job, NULL);
    CHECK(SM.st == ST_DASH);
    CHECK(F_.cancels == 1);
    CHECK(!logged("ask"));
}

static void test_stale_results_ignored(void)
{
    boot();
    in0(IN_LONG_START);
    uint32_t job1 = F_.last_job;
    in0(IN_LONG_END);
    ev(IN_REC_DONE, 1000, 0, job1, NULL);
    CHECK(SM.st == ST_THINK);
    /* 생각 중에 다시 길게 → 새 질문, 이전 작업 취소 */
    in0(IN_LONG_START);
    CHECK(SM.st == ST_LISTEN);
    CHECK(F_.cancels >= 1);
    ev(IN_AI_TEXT, 0, 0, job1, "옛날 답");
    CHECK(SM.st == ST_LISTEN);
    CHECK(SM.answer[0] == 0);
    ev(IN_FAIL, 0, 0, job1, "옛날 오류");
    CHECK(SM.st == ST_LISTEN);
}

static void test_photo_default_question(void)
{
    boot();
    in0(IN_DOUBLE);
    CHECK(SM.st == ST_CAPTURE);
    CHECK(logged("snd:shutter"));
    CHECK(logged("capture"));
    ev(IN_PHOTO_DONE, 0, 0, F_.last_job, NULL);
    adv(T_CAPTURE + 50);
    CHECK(SM.st == ST_PHOTO_WAIT);
    adv(T_PHOTO_WAIT + 50);
    CHECK(SM.st == ST_THINK);
    CHECK(F_.use_photo && !F_.use_audio);
    CHECK_STR(F_.question, "이게 뭐야?");
    answer("빨간 머그컵이에요.");
    CHECK(SM.st == ST_ANSWER);
    CHECK(!SM.have_photo);
}

static void test_photo_voice_question(void)
{
    boot();
    in0(IN_DOUBLE);
    ev(IN_PHOTO_DONE, 0, 0, F_.last_job, NULL);
    adv(T_CAPTURE + 50);
    in0(IN_LONG_START);
    CHECK(SM.st == ST_LISTEN);
    CHECK(SM.have_photo);
    uint32_t job = F_.last_job;
    in0(IN_LONG_END);
    ev(IN_REC_DONE, 900, 0, job, NULL);
    CHECK(SM.st == ST_THINK);
    CHECK(F_.use_photo && F_.use_audio);

    /* 사진 기다리는 중 두 번 탭 → 바로 질문 */
    boot();
    in0(IN_DOUBLE);
    ev(IN_PHOTO_DONE, 0, 0, F_.last_job, NULL);
    adv(T_CAPTURE + 50);
    in0(IN_DOUBLE);
    CHECK(SM.st == ST_THINK);
    CHECK_STR(F_.question, "이게 뭐야?");

    /* 카메라 실패 */
    boot();
    in0(IN_DOUBLE);
    ev(IN_PHOTO_FAIL, 0, 0, F_.last_job, "카메라 오류");
    CHECK(SM.st == ST_ERROR);
    CHECK(logged("snd:error"));
    adv(T_ERROR + 100);
    CHECK(SM.st == ST_OFF);
}

static void test_follow_up_and_refusal(void)
{
    boot();
    in0(IN_LONG_START);
    in0(IN_LONG_END);
    ev(IN_REC_DONE, 1000, 0, F_.last_job, NULL);
    ev(IN_AI_TEXT, 0, 0, SM.job, "부분 ");
    ev(IN_AI_TEXT, 0, 0, SM.job, "\f그 질문에는 답할 수 없어요.");
    CHECK_STR(SM.answer, "그 질문에는 답할 수 없어요.");
    ev(IN_AI_DONE, 0, 0, SM.job, NULL);
    CHECK_STR(SM.answer, "그 질문에는 답할 수 없어요.");
    /* 답 보는 중 길게 → 이어서 질문 */
    in0(IN_LONG_START);
    CHECK(SM.st == ST_LISTEN);
    in0(IN_LONG_END);
    ev(IN_REC_DONE, 800, 0, F_.last_job, NULL);
    CHECK(SM.st == ST_THINK);
    ev(IN_FAIL, 0, 0, SM.job, "네트워크 연결 안 됨");
    CHECK(SM.st == ST_ERROR);
    CHECK_STR(SM.err, "네트워크 연결 안 됨");
}

static const char *LONG_ANSWER =
    "에스프레소는 곱게 간 원두에 뜨거운 물을 높은 압력으로 짧게 통과시켜 뽑은 진한 커피예요. "
    "보통 9기압 정도에서 25초쯤 추출하고, 위에 크레마라는 갈색 거품이 생겨요. "
    "라떼나 카푸치노 같은 음료의 바탕이 되고, 한 잔에 카페인은 60밀리그램 정도예요. "
    "쓴맛이 강하면 분쇄를 굵게, 시큼하면 곱게 조절해 보세요.";

static void test_paging(void)
{
    boot();
    in0(IN_LONG_START);
    in0(IN_LONG_END);
    ev(IN_REC_DONE, 1000, 0, F_.last_job, NULL);
    answer(LONG_ANSWER);
    CHECK(SM.pages >= 2);
    CHECK(SM.page == 0);
    /* 자동 넘김 */
    adv(T_PAGE + 100);
    CHECK(SM.page == 1);
    /* 스와이프 뒤로 → 수동 모드, 자동 넘김 정지 */
    in0(IN_SWIPE_BACK);
    CHECK(SM.page == 0);
    adv(T_PAGE + 100);
    CHECK(SM.page == 0);
    /* 탭 = 다음 쪽 */
    in0(IN_TAP);
    CHECK(SM.page == 1);
    /* 마지막 쪽에서 탭 = 닫기 */
    while (SM.page + 1 < SM.pages) in0(IN_TAP);
    CHECK(SM.st == ST_ANSWER);
    in0(IN_TAP);
    CHECK(SM.st == ST_OFF);
}

static void test_head_up_context(void)
{
    boot();
    in0(IN_LONG_START);
    in0(IN_LONG_END);
    ev(IN_REC_DONE, 1000, 0, F_.last_job, NULL);
    ev(IN_STT_DONE, 0, 0, SM.job, "에스프레소가 뭐야?");
    answer(LONG_ANSWER);
    in0(IN_HEAD_UP);
    CHECK(SM.head_up);
    CHECK(SM.st == ST_ANSWER);
    in0(IN_HEAD_DOWN);
    CHECK(!SM.head_up);
    /* 두 번 탭 = 닫기 */
    in0(IN_DOUBLE);
    CHECK(SM.st == ST_OFF);
    /* 꺼진 상태에서 고개 들기 = 대시보드, 숙이면 다시 꺼짐 */
    in0(IN_HEAD_UP);
    CHECK(SM.st == ST_DASH);
    in0(IN_HEAD_DOWN);
    CHECK(SM.st == ST_OFF);
}

static void test_quick_note_and_cards(void)
{
    boot();
    F_.widgets[1] = "서울 3°C 맑음";
    ev(IN_LONG_START, 0, PAD_REAR, 0, NULL);
    CHECK(SM.st == ST_NOTE);
    uint32_t job = F_.last_job;
    ev(IN_LONG_END, 0, PAD_REAR, 0, NULL);
    ev(IN_REC_DONE, 1500, 0, job, NULL);
    CHECK(logged("transcribe"));
    CHECK(!logged("ask"));
    ev(IN_STT_DONE, 0, 0, job, "우유 사기");
    CHECK(SM.st == ST_DASH);
    CHECK_STR(SM.notes[0], "우유 사기");
    CHECK(SM.note_count == 1);
    CHECK(SM.dash_card == 1);
    CHECK_STR(SM.toast, "메모 저장됨");
    adv(T_TOAST + 100);
    CHECK(SM.toast[0] == 0);
    /* 카드: 0 마지막 답, 1 메모, 2 위젯 → 탭으로 순환 */
    in0(IN_TAP);
    CHECK(SM.dash_card == 2);
    in0(IN_TAP);
    CHECK(SM.dash_card == 0);
    /* 메모는 3개까지, 최신이 앞 */
    for (int i = 0; i < 3; i++) {
        char t[16]; snprintf(t, sizeof t, "메모%d", i);
        ev(IN_LONG_START, 0, PAD_REAR, 0, NULL);
        ev(IN_LONG_END, 0, PAD_REAR, 0, NULL);
        ev(IN_REC_DONE, 1000, 0, F_.last_job, NULL);
        ev(IN_STT_DONE, 0, 0, F_.last_job, t);
    }
    CHECK(SM.note_count == 3);
    CHECK_STR(SM.notes[0], "메모2");
    CHECK_STR(SM.notes[2], "메모0");
    /* 빈 인식 → 오류 */
    ev(IN_LONG_START, 0, PAD_REAR, 0, NULL);
    ev(IN_LONG_END, 0, PAD_REAR, 0, NULL);
    ev(IN_REC_DONE, 1000, 0, F_.last_job, NULL);
    ev(IN_STT_DONE, 0, 0, F_.last_job, "");
    CHECK(SM.st == ST_ERROR);
}

static void test_menu_adjust_align(void)
{
    boot();
    in0(IN_SWIPE_FWD);
    CHECK(SM.st == ST_MENU);
    CHECK(SM.menu_idx == MENU_APPS);
    /* 앱 없음 → 토스트 */
    in0(IN_TAP);
    CHECK(SM.st == ST_MENU);
    CHECK_STR(SM.toast, "연결된 앱 없음");
    /* 밝기 */
    in0(IN_SWIPE_FWD);
    CHECK(SM.menu_idx == MENU_BRIGHT);
    in0(IN_TAP);
    CHECK(SM.st == ST_ADJUST);
    CHECK(SM.adj_value == 128);
    in0(IN_SWIPE_FWD);
    CHECK(SM.adj_value == 148);
    CHECK(logged("bright"));
    in0(IN_TAP);
    CHECK(SM.st == ST_MENU);
    CHECK(F_.nsaved == 1 && !strcmp(F_.saved_key[0], "disp.bright") && F_.saved_int[0] == 148);
    /* 볼륨: 끝에서 한 번 더 → 0 */
    in0(IN_SWIPE_FWD);
    in0(IN_TAP);
    CHECK(SM.adj_item == 1);
    for (int i = 0; i < 3; i++) in0(IN_SWIPE_FWD);
    CHECK(SM.adj_value == 80);
    in0(IN_SWIPE_FWD);
    CHECK(SM.adj_value == 0);
    in0(IN_DOUBLE);
    CHECK(SM.st == ST_MENU);
    /* 화면 모드 */
    in0(IN_SWIPE_FWD);
    CHECK(SM.menu_idx == MENU_MODE);
    in0(IN_TAP);
    CHECK(SM.disp_mode == 1);
    CHECK_STR(F_.saved_str, "disp.mode=left");
    /* 정렬 */
    in0(IN_SWIPE_FWD);
    in0(IN_TAP);
    CHECK(SM.st == ST_ALIGN);
    in0(IN_SWIPE_BACK);
    CHECK(SM.align_v[0] == -1);
    CHECK(logged("eye"));
    in0(IN_TAP);
    for (int i = 0; i < 9; i++) in0(IN_SWIPE_FWD);
    CHECK(SM.align_v[1] == -8);   /* 8에서 넘치면 -8 */
    /* 회전 칸 (5번째 = 왼눈, 6번째 = 오른눈): 밀면 0 ↔ 180 */
    in0(IN_TAP); in0(IN_TAP); in0(IN_TAP);
    CHECK(SM.align_field == 4);
    in0(IN_SWIPE_FWD);
    CHECK(SM.align_v[4] == 180 && last_rot[0] == 180);
    in0(IN_TAP);
    in0(IN_SWIPE_BACK); in0(IN_SWIPE_BACK);
    CHECK(SM.align_v[5] == 0 && last_rot[1] == 0);
    in0(IN_TAP);
    CHECK(SM.align_field == 0);
    F_.nsaved = 0;
    in0(IN_DOUBLE);
    CHECK(F_.nsaved == 6);
    CHECK(!strcmp(F_.saved_key[4], "disp.L.rot") && F_.saved_int[4] == 180);
    CHECK(SM.st == ST_MENU);
    /* 메뉴 방치 → 꺼짐 */
    adv(T_MENU_IDLE + 100);
    CHECK(SM.st == ST_OFF);
    /* 끄기 */
    in0(IN_TAP);          /* 켜기 */
    in0(IN_SWIPE_BACK);   /* 메뉴 열기 */
    in0(IN_SWIPE_BACK);   /* 첫 항목에서 뒤로 → 마지막(끄기) */
    CHECK(SM.menu_idx == MENU_OFF);
    in0(IN_TAP);
    CHECK(SM.st == ST_BYE);
    adv(T_BYE + 100);
    CHECK(F_.power_off == 1);
}

static void test_sdk_app(void)
{
    boot();
    F_.napps = 2;
    in0(IN_SWIPE_FWD);
    in0(IN_TAP);
    CHECK(SM.applist);
    in0(IN_SWIPE_FWD);
    in0(IN_TAP);
    CHECK(F_.launched == 2);
    ev(IN_APP_START, 0, 0, 0, NULL);
    CHECK(SM.st == ST_APP);
    in0(IN_TAP);
    CHECK(F_.app_inputs == 1 && F_.last_app_in == IN_TAP);
    ev(IN_DOUBLE, 0, PAD_REAR, 0, NULL);   /* 뒤쪽 두 번 = 앱 메뉴 (SDK가 그림) */
    CHECK(F_.app_inputs == 2 && F_.last_app_pad == PAD_REAR);
    ev(IN_LONG_START, 0, PAD_REAR, 0, NULL);   /* 홈 */
    CHECK(SM.st == ST_DASH);
    CHECK(F_.last_app_in == IN_APP_END);
    /* 질문 중에는 앱이 화면을 못 뺏음 */
    in0(IN_LONG_START);
    ev(IN_APP_START, 0, 0, 0, NULL);
    CHECK(SM.st == ST_LISTEN);
    /* 연결 끊김 → 대시보드 */
    boot();
    ev(IN_APP_START, 0, 0, 0, NULL);
    ev(IN_APP_END, 0, 0, 0, NULL);
    CHECK(SM.st == ST_DASH);
}

static void test_sdk_overlay_and_dim(void)
{
    /* 오버레이(알림)가 오면 꺼진 화면을 켜고, 떠 있는 동안 대시보드가 안 꺼짐 */
    boot();
    adv(T_DASH + 100);
    CHECK(SM.st == ST_OFF);
    ev(IN_OVERLAY, 1, 0, 0, NULL);
    CHECK(SM.st == ST_DASH && F_.screen_on);
    adv(T_DASH * 3);
    CHECK(SM.st == ST_DASH);
    ev(IN_OVERLAY, 0, 0, 0, NULL);
    adv(T_DASH - 500);
    CHECK(SM.st == ST_DASH);
    adv(1000);
    CHECK(SM.st == ST_OFF);

    /* 앱 화면: 30초 무입력이면 화면만 끄고, 탭은 화면만 켬 (앱에 안 넘김) */
    boot();
    keep_awake = false;
    ev(IN_APP_START, 0, 0, 0, NULL);
    CHECK(SM.st == ST_APP);
    adv(T_APP_IDLE - 1000);
    CHECK(!SM.app_dim);
    ev(IN_APP_DIRTY, 0, 0, 0, NULL);   /* 프레임 갱신 = 활동 */
    adv(T_APP_IDLE - 1000);
    CHECK(!SM.app_dim);
    adv(1500);
    CHECK(SM.app_dim && !F_.screen_on && SM.st == ST_APP);
    ev(IN_APP_DIRTY, 0, 0, 0, NULL);   /* 꺼진 동안 프레임은 안 깨움 */
    CHECK(SM.app_dim);
    int before = F_.app_inputs;
    in0(IN_TAP);
    CHECK(!SM.app_dim && F_.screen_on);
    CHECK(F_.app_inputs == before);
    in0(IN_TAP);
    CHECK(F_.app_inputs == before + 1);
    /* 다시 꺼진 뒤 홈 제스처 → 대시보드, 화면 켜짐 */
    adv(T_APP_IDLE + 100);
    CHECK(SM.app_dim);
    ev(IN_LONG_START, 0, PAD_REAR, 0, NULL);
    CHECK(SM.st == ST_DASH && !SM.app_dim && F_.screen_on);
    /* keep_awake(텔레프롬프터 등)면 안 꺼짐 */
    keep_awake = true;
    ev(IN_APP_START, 0, 0, 0, NULL);
    adv(T_APP_IDLE * 2);
    CHECK(!SM.app_dim);
    /* 오버레이는 꺼진 앱 화면도 켬 */
    keep_awake = false;
    adv(T_APP_IDLE + 100);
    CHECK(SM.app_dim);
    ev(IN_OVERLAY, 1, 0, 0, NULL);
    CHECK(!SM.app_dim && F_.screen_on);
    keep_awake = false;
}

static void test_system_events(void)
{
    boot();
    adv(T_DASH + 100);
    CHECK(SM.st == ST_OFF);
    ev(IN_BATT_LOW, 9, 0, 0, NULL);
    CHECK(SM.st == ST_DASH);
    CHECK(SM.batt_low && SM.battery == 9);
    ev(IN_BATT, 80, 1, 0, NULL);
    CHECK(SM.batt_est && SM.battery == 80);
    ev(IN_BATT, 80, 0, 0, NULL);
    CHECK(!SM.batt_est);
    ev(IN_TEMP, 72, 0, 0, NULL);
    CHECK(SM.hot);
    clear_log();
    in0(IN_DOUBLE);
    CHECK(logged("capture640"));
    ev(IN_TEMP, 82, 0, 0, NULL);
    CHECK(SM.st == ST_ERROR);
    ev(IN_BATT_CRIT, 3, 0, 0, NULL);
    CHECK(SM.st == ST_ERROR);
    boot();
    in0(IN_LONG_START);
    ev(IN_REMOVED, 0, 0, 0, NULL);
    CHECK(SM.st == ST_OFF);
    CHECK(F_.cancels >= 1);
    ev(IN_WORN, 0, 0, 0, NULL);
    CHECK(SM.st == ST_DASH);
    ev(IN_OTA_PROGRESS, 30, 0, 0, NULL);
    CHECK(SM.st == ST_OTA && SM.ota_pct == 30);
    ev(IN_OTA_PROGRESS, -1, 0, 0, NULL);
    CHECK(SM.st == ST_ERROR);
    ev(IN_POWER_OFF_REQ, 0, 0, 0, NULL);
    CHECK(SM.st == ST_BYE);
}

/* 모든 상태를 그려도 죽지 않고, 꺼짐 외에는 뭔가 그려지는지 */
static void test_render_all(void)
{
    static hud_fb_t fb;
    screens_env_t env = { .time_valid = true, .year = 2026, .mon = 12, .day = 10, .wday = 4, .hour = 9, .min = 41, .fw_ver = "1.0.0", .dev_id = "3F2A", .rssi = -55 };
    boot();
    F_.napps = 1;
    F_.widgets[0] = "주가 +1.2%";
    snprintf(SM.notes[0], sizeof SM.notes[0], "우유 사기");
    SM.note_count = 1;
    snprintf(SM.answer, sizeof SM.answer, "%s", LONG_ANSWER);
    snprintf(SM.question, sizeof SM.question, "질문");
    SM.head_up = true;
    snprintf(SM.toast, sizeof SM.toast, "메모 저장됨");
    for (int st = 0; st < ST__COUNT; st++) {
        for (int card = 0; card < 3; card++) {
            SM.st = (app_state_t)st;
            SM.dash_card = card;
            SM.applist = card == 1;
            screens_render(&fb, &SM, &env);
            if (st != ST_OFF) CHECK(hud_count_on(&fb) > 20);
        }
    }
}

int main(void)
{
    RUN(test_boot);
    RUN(test_push_to_talk);
    RUN(test_short_press_cancels);
    RUN(test_stale_results_ignored);
    RUN(test_photo_default_question);
    RUN(test_photo_voice_question);
    RUN(test_follow_up_and_refusal);
    RUN(test_paging);
    RUN(test_head_up_context);
    RUN(test_quick_note_and_cards);
    RUN(test_menu_adjust_align);
    RUN(test_sdk_app);
    RUN(test_sdk_overlay_and_dim);
    RUN(test_system_events);
    RUN(test_render_all);
    return TT_END();
}

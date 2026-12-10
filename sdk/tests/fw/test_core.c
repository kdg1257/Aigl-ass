/* aiglass_sdk 프로토콜 코어 호스트 테스트 (가짜 포트). make -C sdk/tests/fw */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sdk_core.h"

static char sent[256][4096];
static int  sent_conn[256], nsent;
static uint8_t lastbin[9000]; static size_t lastbin_n; static int nbin;
static int closed_conn = -1;
static int64_t now = 1000;
static char toks[4][160];
static int events[64], nev;
static bool mic_on;

static void f_send_text(int c, const char *s) { assert(nsent < 256); snprintf(sent[nsent], sizeof sent[0], "%s", s); sent_conn[nsent++] = c; }
static void f_send_bin(int c, const uint8_t *b, size_t n) { (void)c; memcpy(lastbin, b, n < sizeof lastbin ? n : sizeof lastbin); lastbin_n = n; nbin++; }
static void f_close(int c) { closed_conn = c; }
static int64_t f_now(void) { return now; }
static void f_random(uint8_t *b, size_t n) { static uint8_t x = 7; for (size_t i = 0; i < n; i++) b[i] = (x = (uint8_t)(x * 31 + 11)); }
static void f_sha(const uint8_t *in, size_t n, uint8_t out[32]) { uint32_t h = 2166136261u; for (size_t i = 0; i < n; i++) h = (h ^ in[i]) * 16777619u; for (int i = 0; i < 32; i++) { out[i] = (uint8_t)(h >> (8 * (i & 3))); h = h * 16777619u + (uint32_t)i; } }
static bool f_tok_get(int s, char *b, size_t cap) { snprintf(b, cap, "%s", toks[s]); return true; }
static void f_tok_set(int s, const char *v) { snprintf(toks[s], sizeof toks[s], "%s", v); }
static void f_evt(int e) { events[nev++ % 64] = e; }
static void f_info(cJSON *o) { cJSON_AddNumberToObject(o, "batt", 80); cJSON_AddStringToObject(o, "lang", "ko"); cJSON_AddStringToObject(o, "tz", "KST-9"); cJSON_AddNumberToObject(o, "time", 1); }
static bool f_mic_start(int fm) { (void)fm; mic_on = true; return true; }
static void f_mic_stop(void) { mic_on = false; }
static bool f_cam(int c, int r, int m, int q) { (void)c; (void)r; (void)m; (void)q; return true; }
static bool f_imu(int hz) { (void)hz; return true; }
static void f_imu_stop(void) {}
static bool f_ai(int c, int r, const char *q, bool p) { (void)c; (void)r; (void)q; (void)p; return true; }
static void f_sound(const char *n) { (void)n; }

static const sdk_port_t PORT = {
    f_send_text, f_send_bin, f_close, f_now, f_random, f_sha, f_tok_get, f_tok_set, f_evt, f_info,
    SDK_P_MIC | SDK_P_CAMERA | SDK_P_IMU | SDK_P_SOUND | SDK_P_AI, "test", "1.0.0", "AiGlass-TEST",
    f_mic_start, f_mic_stop, f_cam, f_imu, f_imu_stop, f_ai, f_sound,
};

static void tx(int c, const char *j) { sdk_core_text(c, j, strlen(j)); }
static const char *last(void) { return nsent ? sent[nsent - 1] : ""; }
static bool any_since(int from, const char *needle) { for (int i = from; i < nsent; i++) if (strstr(sent[i], needle)) return true; return false; }
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n  last: %s\n", __FILE__, __LINE__, #c, last()); exit(1); } } while (0)

static char pin_from_overlay(void) { return 0; }

int main(void)
{
    sdk_core_init(&PORT);
    /* 1. 페어링 */
    CHECK(sdk_core_open(1));
    tx(1, "{\"t\":\"hello\",\"id\":1,\"v\":1,\"app\":{\"id\":\"dev.test.app\",\"name\":\"테스트\"},\"perms\":[\"mic\",\"notify\",\"camera\",\"dashboard\"]}");
    CHECK(strstr(last(), "\"pair.pin\""));
    hud_fb_t fb; hud_clear(&fb);
    CHECK(sdk_core_overlay(&fb) && hud_count_on(&fb) > 100);   /* PIN 화면 */
    tx(1, "{\"t\":\"pair\",\"id\":2,\"pin\":\"000000\"}");
    CHECK(strstr(last(), "bad_pin") && strstr(last(), "\"attempts_left\":4"));
    /* PIN 은 화면에만 있으므로 코어 내부를 흉내: 같은 난수열로 계산 */
    extern void sdk_test_peek_pin(char out[7]);
    char pin[7]; sdk_test_peek_pin(pin);
    char buf[256]; snprintf(buf, sizeof buf, "{\"t\":\"pair\",\"id\":3,\"pin\":\"%s\"}", pin);
    tx(1, buf);
    CHECK(strstr(last(), "\"welcome\"") && strstr(last(), "\"token\"") && strstr(last(), "\"granted\":[\"display\",\"input\",\"mic\",\"camera\",\"notify\",\"dashboard\"]"));
    char token[64] = { 0 };
    sscanf(strstr(last(), "\"token\":\"") + 9, "%63[^\"]", token);
    CHECK(strlen(token) == 22);
    CHECK(toks[0][0] && strstr(toks[0], "dev.test.app|"));

    /* 2. 화면 + launch */
    tx(1, "{\"t\":\"display.render\",\"id\":4,\"elements\":[{\"id\":\"title\",\"type\":\"text\",\"h\":13,\"text\":\"할 일\"},{\"id\":\"l\",\"type\":\"list\",\"y\":14,\"h\":50,\"items\":[\"가\",\"나\",\"다\"]}],\"focus\":\"l\",\"menu\":[{\"id\":\"save\",\"label\":\"저장\"}]}");
    CHECK(strstr(last(), "\"ok\"") && strstr(last(), "\"shown\":false") && strstr(last(), "\"layout\":{\"title\":{\"lines\":1,\"visible\":1,\"top\":0}}"));
    nev = 0;
    tx(1, "{\"t\":\"app.launch\",\"id\":5}");
    CHECK(nev == 1 && events[0] == 0);   /* WANTS_FOREGROUND */
    int from = nsent;
    sdk_core_foreground(true);
    CHECK(any_since(from, "\"lifecycle\",\"state\":\"foreground\",\"reason\":\"launch\"") && any_since(from, "\"id\":5,\"state\":\"foreground\""));
    hud_clear(&fb); sdk_core_render(&fb); CHECK(hud_count_on(&fb) > 50);

    /* 3. 입력 */
    sdk_core_input("swipe_fwd", -1); CHECK(strstr(last(), "{\"t\":\"list.move\",\"id\":\"l\",\"index\":1}"));
    sdk_core_input("tap", 0); CHECK(strstr(last(), "\"list.select\"") && strstr(last(), "\"item\":\"나\""));
    sdk_core_input("double", 1); CHECK(strstr(last(), "{\"t\":\"input\",\"g\":\"double\",\"pad\":1}"));
    sdk_core_input("head_up", 0); CHECK(strstr(last(), "{\"t\":\"head\",\"state\":\"up\"}"));

    /* 4. 앱 메뉴 → 저장 → 다시 메뉴 → 홈 */
    from = nsent;
    CHECK(sdk_core_input("double", 2));
    CHECK(nsent == from);   /* 앱에 안 감 */
    sdk_core_input("tap", 0); CHECK(strstr(last(), "{\"t\":\"menu.select\",\"id\":\"save\"}"));
    sdk_core_input("double", 2); sdk_core_input("swipe_fwd", -1);
    nev = 0;
    sdk_core_input("tap", 0);
    CHECK(strstr(last(), "\"reason\":\"home\"") && nev == 1 && events[0] == 2);   /* EXITED */

    /* 5. 런처에서 다시 → 토큰으로 두 번째 연결 */
    CHECK(sdk_core_app_count() == 1 && !strcmp(sdk_core_app_name(0), "테스트"));
    sdk_core_launch(0); sdk_core_foreground(true); CHECK(strstr(last(), "\"foreground\""));
    CHECK(sdk_core_open(2));
    snprintf(buf, sizeof buf, "{\"t\":\"hello\",\"id\":1,\"app\":{\"id\":\"dev.test.other\",\"name\":\"B\"},\"token\":\"%s\"}", token);
    tx(2, buf); CHECK(strstr(last(), "pair.pin"));   /* 다른 앱 ID 의 토큰은 무효 */
    sdk_core_closed(2);
    CHECK(sdk_core_open(3));
    snprintf(buf, sizeof buf, "{\"t\":\"hello\",\"id\":1,\"app\":{\"id\":\"dev.test.app\",\"name\":\"테스트\"},\"perms\":[\"mic\"],\"token\":\"%s\"}", token);
    tx(3, buf); CHECK(strstr(last(), "\"welcome\"") && !strstr(last(), "\"token\""));
    CHECK(closed_conn == 1);   /* 같은 앱 ID 이전 연결 닫음 */
    sdk_core_closed(1);
    CHECK(events[(nev - 1) % 64] == 3);   /* foreground 앱 끊김 → DISCONNECTED */

    /* 6. launch 시간 초과 → busy */
    tx(3, "{\"t\":\"app.launch\",\"id\":9}");
    now += 600; sdk_core_tick();
    CHECK(strstr(last(), "\"id\":9") && strstr(last(), "busy"));

    /* 7. 권한·오류 */
    tx(3, "{\"t\":\"notify\",\"id\":10,\"title\":\"x\"}"); CHECK(strstr(last(), "not_permitted") && strstr(last(), "\"perm\":\"notify\""));
    tx(3, "{\"t\":\"nope\",\"id\":11}"); CHECK(strstr(last(), "unknown_type"));
    tx(3, "{\"t\":\"display.update\",\"id\":12,\"set\":[{\"id\":\"ghost\"}]}"); CHECK(strstr(last(), "not_found"));
    tx(3, "{\"v\":2,\"t\":\"ping\",\"id\":13}"); CHECK(strstr(last(), "\"version\""));
    tx(3, "{\"t\":\"mic.start\",\"id\":14}"); CHECK(strstr(last(), "not_foreground"));

    /* 8. 마이크 */
    sdk_core_launch(0); sdk_core_foreground(true);
    tx(3, "{\"t\":\"mic.start\",\"id\":15,\"frame_ms\":20}"); CHECK(strstr(last(), "\"stream\"") && mic_on);
    int16_t pcm[320]; for (int i = 0; i < 320; i++) pcm[i] = (int16_t)(i - 160);
    sdk_core_audio(pcm, 320); CHECK(lastbin_n == 8 + 640 && lastbin[0] == 1 && lastbin[1] == 1);
    sdk_core_audio(pcm, 320); CHECK(lastbin[1] == 0 && lastbin[4] == 64 && lastbin[5] == 1);   /* seq 320 */
    hud_clear(&fb); CHECK(sdk_core_overlay(&fb));   /* 마이크 표시 */
    sdk_core_foreground(false); CHECK(!mic_on && any_since(nsent - 3, "mic.stopped"));

    /* 9. 수동 rate limit */
    sdk_core_launch(0); sdk_core_foreground(true);
    int rl = 0; for (int i = 0; i < 25; i++) { tx(3, "{\"t\":\"display.clear\",\"id\":20}"); if (strstr(last(), "rate_limited")) rl++; }
    CHECK(rl == 6);   /* 같은 1초 안: 7번의 display.update 1개 + 19개 허용 */

    /* 10. 페어링 거절(두 번 탭) */
    CHECK(sdk_core_open(4));
    tx(4, "{\"t\":\"hello\",\"id\":1,\"app\":{\"id\":\"dev.test.c\",\"name\":\"C\"}}");
    closed_conn = -1;
    CHECK(sdk_core_input("double", 0) && closed_conn == 4);
    sdk_core_closed(4);

    /* 11. hello 시간 초과 */
    CHECK(sdk_core_open(5)); now += 6000; closed_conn = -1; sdk_core_tick(); CHECK(closed_conn == 5);
    (void)pin_from_overlay;
    sdk_core_deinit();
    printf("test_core: all passed (%d messages)\n", nsent);
    return 0;
}

/*
 * AiGlass PC 시뮬레이터 — 기기와 같은 앱 코드(main/app, main/ui, aiglass_ai) + Mock BSP/sys.
 *
 *   ./aiglass_sim                       SDL 창(있으면) — 키: 스페이스 누르는 동안=길게(말하기), T=탭, D=두번탭,
 *                                       →/←=스와이프, ↑/↓=고개 들기/내리기, N=뒤쪽 패드 길게(메모), Q=종료
 *   ./aiglass_sim --shots out/          데모 시나리오를 돌리며 화면별 PNG 저장 (펀딩 페이지·문서용)
 *   ./aiglass_sim --script "tap;wait 500;shot dash;long 1500;wait 4000;shot answer"
 * API 키(ANTHROPIC_API_KEY, OPENAI_API_KEY 환경변수 또는 sim.ini)가 없으면 가짜 AI 응답을 씀(--fake-ai 강제).
 */
#include "aiglass_events.h"
#include "aiglass_sys.h"
#include "app_ctrl.h"
#include "sim.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef AIGLASS_SIM_SDL
#include <SDL.h>
#endif

static const char *s_out = "shots";
static int s_scale = 4;

static void post(aiglass_evt_id_t id, int pad, int value) { aiglass_evt_post(id, pad, value); }

static void wait_ms(int ms) { usleep((useconds_t)ms * 1000); }

static void shot(const char *name)
{
    wait_ms(120);   /* UI 태스크가 그릴 시간 */
    char path[512];
    snprintf(path, sizeof path, "%s/%s.png", s_out, name);
    sim_png_write(path, g_sim_fb, s_scale, false);
    fprintf(stderr, "[shot] %s  (state %s)\n", path, app_state_name(app_ctrl_sm()->st));
}

/* 스크립트: 세미콜론 구분. tap|double|long <ms>|note <ms>|fwd|back|up|down|wait <ms>|shot <name>|evt <id> <value> */
static void run_script(const char *script)
{
    char *s = strdup(script), *save = NULL;
    for (char *tok = strtok_r(s, ";", &save); tok; tok = strtok_r(NULL, ";", &save)) {
        while (*tok == ' ') tok++;
        char cmd[16] = "", arg[128] = "";
        int v = 0;
        sscanf(tok, "%15s %127s %d", cmd, arg, &v);
        if (!strncmp(tok, "say ", 4)) setenv("AIGLASS_SIM_QUESTION", tok + 4, 1);   /* 가짜 STT 결과 */
        else if (!strcmp(cmd, "tap")) post(AIGLASS_EVT_TOUCH_TAP, 0, 0);
        else if (!strcmp(cmd, "double")) post(AIGLASS_EVT_TOUCH_DOUBLE, 0, 0);
        else if (!strcmp(cmd, "fwd")) post(AIGLASS_EVT_TOUCH_SWIPE_FWD, 0, 0);
        else if (!strcmp(cmd, "back")) post(AIGLASS_EVT_TOUCH_SWIPE_BACK, 0, 0);
        else if (!strcmp(cmd, "up")) post(AIGLASS_EVT_HEAD_UP, 0, 25);
        else if (!strcmp(cmd, "down")) post(AIGLASS_EVT_HEAD_DOWN, 0, 0);
        else if (!strcmp(cmd, "long") || !strcmp(cmd, "note")) {
            int pad = cmd[0] == 'n' ? 2 : 0, ms = atoi(arg) ? atoi(arg) : 1500;
            post(AIGLASS_EVT_TOUCH_LONG_START, pad, 0);
            wait_ms(ms);
            post(AIGLASS_EVT_TOUCH_LONG_END, pad, ms);
        } else if (!strcmp(cmd, "press")) post(AIGLASS_EVT_TOUCH_LONG_START, atoi(arg), 0);
        else if (!strcmp(cmd, "release")) post(AIGLASS_EVT_TOUCH_LONG_END, atoi(arg), 0);
        else if (!strcmp(cmd, "wait")) wait_ms(atoi(arg));
        else if (!strcmp(cmd, "shot")) shot(arg);
        else if (!strcmp(cmd, "evt")) post((aiglass_evt_id_t)atoi(arg), 0, v);
        else if (cmd[0]) fprintf(stderr, "알 수 없는 명령: %s\n", cmd);
    }
    free(s);
}

static const char *DEMO =
    /* 부팅 → 대시보드 */
    "wait 200;shot 00_boot;wait 700;shot 01_dashboard;"
    /* 길게 눌러 말하기 → 생각 → 스트리밍 답 */
    "press 0;wait 1200;shot 02_listening;wait 600;release 0;wait 250;shot 03_thinking;"
    "wait 1600;shot 04_answer_streaming;wait 2500;shot 05_answer;up;wait 150;shot 06_answer_headup;down;wait 100;"
    /* 두 번 탭 = 닫기, 꺼진 상태에서 두 번 탭 = 사진 질문 */
    "double;wait 300;double;wait 150;shot 07_capture;wait 450;shot 08_photo_wait;wait 3200;shot 09_photo_thinking;wait 3800;shot 10_photo_answer;"
    /* 긴 답: 쪽 넘김 (탭 = 다음 쪽) */
    "double;wait 200;say 에스프레소가 뭐야?;long 1200;wait 2600;shot 11_long_answer_p1;fwd;wait 150;shot 12_long_answer_p2;double;wait 200;"
    /* 메뉴 (0 앱, 1 밝기 … 4 정렬, 6 설정, 7 정보) */
    "tap;fwd;wait 150;shot 13_menu;tap;wait 100;shot 14_menu_no_apps;wait 1500;fwd;tap;wait 120;shot 15_brightness;fwd;wait 100;shot 16_brightness_up;tap;wait 100;"
    "fwd;fwd;fwd;tap;wait 120;shot 17_align;fwd;fwd;tap;fwd;wait 100;shot 18_align_adjust;double;wait 100;"
    "fwd;fwd;tap;wait 300;shot 19_setup;double;wait 100;fwd;tap;wait 120;shot 20_info;double;double;wait 150;"
    /* 빠른 메모 (뒤쪽 패드 길게) → 대시보드 카드 */
    "say 내일 아침 9시 치과 예약;press 2;wait 1200;shot 21_quicknote;wait 300;release 2;wait 1200;shot 22_note_saved;wait 1600;shot 23_dashboard_note;"
    "tap;wait 150;shot 24_dashboard_card_answer;"
    /* 시스템 이벤트 */
    "evt 10 12;wait 150;shot 25_battery_low;"
    "evt 21 42;wait 150;shot 26_ota;";

#ifdef AIGLASS_SIM_SDL
static void run_sdl(void)
{
    if (SDL_Init(SDL_INIT_VIDEO) != 0) { fprintf(stderr, "SDL 실패: %s\n", SDL_GetError()); return; }
    int S = 6;
    SDL_Window *w = SDL_CreateWindow("AiGlass HUD 시뮬레이터", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 128 * S, 64 * S, 0);
    SDL_Renderer *r = SDL_CreateRenderer(w, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    bool space = false, quit = false;
    while (!quit) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) quit = true;
            else if (e.type == SDL_KEYDOWN && !e.key.repeat) {
                switch (e.key.keysym.sym) {
                case SDLK_SPACE: space = true; post(AIGLASS_EVT_TOUCH_LONG_START, 0, 0); break;
                case SDLK_n: post(AIGLASS_EVT_TOUCH_LONG_START, 2, 0); break;
                case SDLK_t: post(AIGLASS_EVT_TOUCH_TAP, 0, 0); break;
                case SDLK_d: post(AIGLASS_EVT_TOUCH_DOUBLE, 0, 0); break;
                case SDLK_RIGHT: post(AIGLASS_EVT_TOUCH_SWIPE_FWD, 0, 0); break;
                case SDLK_LEFT: post(AIGLASS_EVT_TOUCH_SWIPE_BACK, 0, 0); break;
                case SDLK_UP: post(AIGLASS_EVT_HEAD_UP, 0, 25); break;
                case SDLK_DOWN: post(AIGLASS_EVT_HEAD_DOWN, 0, 0); break;
                case SDLK_q: case SDLK_ESCAPE: quit = true; break;
                }
            } else if (e.type == SDL_KEYUP) {
                if (e.key.keysym.sym == SDLK_SPACE && space) { space = false; post(AIGLASS_EVT_TOUCH_LONG_END, 0, 0); }
                if (e.key.keysym.sym == SDLK_n) post(AIGLASS_EVT_TOUCH_LONG_END, 2, 0);
            }
        }
        SDL_SetRenderDrawColor(r, 4, 8, 6, 255);
        SDL_RenderClear(r);
        int g = 80 + g_sim_brightness * 175 / 200;
        SDL_SetRenderDrawColor(r, 40, g, 90, 255);
        if (g_sim_disp_on)
            for (int y = 0; y < 64; y++)
                for (int x = 0; x < 128; x++)
                    if (g_sim_fb[(y >> 3) * 128 + x] & (1 << (y & 7))) { SDL_Rect q = { x * S, y * S, S - 1, S - 1 }; SDL_RenderFillRect(r, &q); }
        SDL_RenderPresent(r);
        SDL_Delay(16);
    }
    SDL_Quit();
}
#endif

int main(int argc, char **argv)
{
    const char *script = NULL;
    bool shots = false, force_fake = false;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--shots") && i + 1 < argc) { shots = true; s_out = argv[++i]; }
        else if (!strcmp(argv[i], "--script") && i + 1 < argc) script = argv[++i];
        else if (!strcmp(argv[i], "--fake-ai")) force_fake = true;
        else if (!strcmp(argv[i], "--scale") && i + 1 < argc) s_scale = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--config") && i + 1 < argc) sim_cfg_load_file(argv[++i]);
        else if (!strcmp(argv[i], "--photo") && i + 1 < argc) g_sim_photo = argv[++i];
        else if (!strcmp(argv[i], "--quiet")) g_sim_quiet = true;
        else { fprintf(stderr, "사용법: %s [--shots DIR] [--script S] [--fake-ai] [--config sim.ini] [--photo x.jpg] [--scale N]\n", argv[0]); return 2; }
    }
    sim_cfg_load_file("sim.ini");
    aiglass_sys_init();
    const char *k = cfg_get_str("ai.key", "");
    g_sim_fake_ai = force_fake || !k[0] || shots;
    if (g_sim_fake_ai) fprintf(stderr, "[sim] 가짜 AI 응답 사용 (실제 Claude: ANTHROPIC_API_KEY + OPENAI_API_KEY 설정)\n");
    if (shots) { mkdir(s_out, 0755); setenv("AIGLASS_SIM_TIME", "2026-12-10 09:41", 0); }
    app_ctrl_start();
    if (g_sim_fake_ai) {   /* 가짜 모드: 키 확인을 통과하도록 더미 키 (실제 요청은 나가지 않음) */
        if (!cfg_get_str("ai.key", "")[0]) cfg_set_str("ai.key", "sim-fake");
        if (!cfg_get_str("stt.key", "")[0]) cfg_set_str("stt.key", "sim-fake");
    }
    if (shots) { run_script(DEMO); return 0; }
    if (script) { run_script(script); return 0; }
#ifdef AIGLASS_SIM_SDL
    if (getenv("DISPLAY") || getenv("WAYLAND_DISPLAY")) { run_sdl(); return 0; }
#endif
    fprintf(stderr, "SDL 창을 열 수 없음 — --shots 또는 --script 를 쓰세요\n");
    return 1;
}

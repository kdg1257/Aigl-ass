#include "screens.h"
#include "../app/app_sm.h"
#include <stdio.h>
#include <string.h>

#define F (&font_ko12)
#define FH 13

static const char *const WDAY[7] = { "일", "월", "화", "수", "목", "금", "토" };

/* ── 아이콘 ─────────────────────────────────────── */
static void icon_battery(hud_fb_t *fb, int x, int y, int pct, bool charging)
{
    hud_rect(fb, x, y, 15, 8);
    hud_fill(fb, x + 15, y + 2, 2, 4, true);
    if (pct >= 0) {
        int w = (pct * 11 + 50) / 100;
        if (w) hud_fill(fb, x + 2, y + 2, w, 4, true);
    } else {
        hud_text(fb, F, x + 4, y - 3, "?");
    }
    if (charging) {   /* 번개 — 배터리 위에 반전 */
        static const int8_t bolt[][2] = { {8,1},{7,2},{6,3},{5,4},{6,4},{7,4},{8,4},{9,4},{8,5},{7,6},{6,7} };
        for (size_t i = 0; i < sizeof bolt / sizeof bolt[0]; i++) hud_pixel(fb, x + bolt[i][0], y + bolt[i][1], !hud_get(fb, x + bolt[i][0], y + bolt[i][1]));
    }
}

static void icon_wifi(hud_fb_t *fb, int x, int y, bool on, int rssi)
{
    if (!on) {
        hud_line(fb, x + 2, y + 1, x + 9, y + 8); hud_line(fb, x + 9, y + 1, x + 2, y + 8);
        return;
    }
    int bars = rssi == 0 ? 3 : rssi > -60 ? 3 : rssi > -72 ? 2 : 1;
    for (int b = 0; b < 3; b++) {
        int h = 3 + b * 3;
        if (b < bars) hud_fill(fb, x + b * 4, y + 9 - h, 3, h, true);
        else hud_rect(fb, x + b * 4, y + 9 - h, 3, h);
    }
}

static void icon_mic(hud_fb_t *fb, int x, int y)   /* 약 18x26 */
{
    hud_round_rect(fb, x + 4, y, 10, 16, 5, true);
    for (int a = 0; a <= 8; a++) {   /* U자 받침 */
        hud_pixel(fb, x, y + 9 + a / 2, true);
        hud_pixel(fb, x + 17, y + 9 + a / 2, true);
    }
    hud_line(fb, x, y + 13, x + 4, y + 19); hud_line(fb, x + 17, y + 13, x + 13, y + 19);
    hud_hline(fb, x + 4, x + 13, y + 19);
    hud_vline(fb, x + 8, y + 20, y + 23); hud_vline(fb, x + 9, y + 20, y + 23);
    hud_hline(fb, x + 4, x + 13, y + 24);
}

static void icon_camera(hud_fb_t *fb, int x, int y, int s)   /* s=1: 16x11, s=2: 32x22 */
{
    hud_round_rect(fb, x, y + 2 * s, 16 * s, 9 * s, 2 * s, false);
    hud_fill(fb, x + 5 * s, y, 6 * s, 2 * s, true);
    hud_circle(fb, x + 8 * s, y + 6 * s, 3 * s - (s > 1), false);
    hud_pixel(fb, x + 13 * s, y + 4 * s, true);
}

static void icon_glasses(hud_fb_t *fb, int cx, int y)
{
    hud_round_rect(fb, cx - 30, y, 24, 14, 5, false);
    hud_round_rect(fb, cx + 6, y, 24, 14, 5, false);
    hud_round_rect(fb, cx - 29, y + 1, 22, 12, 4, false);
    hud_round_rect(fb, cx + 7, y + 1, 22, 12, 4, false);
    hud_line(fb, cx - 6, y + 4, cx - 3, y + 2); hud_line(fb, cx - 3, y + 2, cx + 3, y + 2); hud_line(fb, cx + 3, y + 2, cx + 6, y + 4);
    hud_hline(fb, cx - 38, cx - 31, y + 3); hud_hline(fb, cx + 31, cx + 38, y + 3);
    /* HUD 반사 표시 (오른쪽 렌즈 안의 작은 글줄) */
    hud_hline(fb, cx + 11, cx + 22, y + 5); hud_hline(fb, cx + 11, cx + 18, y + 8);
}

/* 반전 알약: 글자를 먼저 그린 영역을 뒤집고 모서리를 둥글게 깎는다 */
static void invert_round(hud_fb_t *fb, int x, int y, int w, int h)
{
    hud_invert(fb, x, y, w, h);
    static const int8_t c[3][2] = { {0,0},{1,0},{0,1} };
    for (int i = 0; i < 3; i++) {
        hud_pixel(fb, x + c[i][0], y + c[i][1], false);
        hud_pixel(fb, x + w - 1 - c[i][0], y + c[i][1], false);
        hud_pixel(fb, x + c[i][0], y + h - 1 - c[i][1], false);
        hud_pixel(fb, x + w - 1 - c[i][0], y + h - 1 - c[i][1], false);
    }
}

static void title_bar(hud_fb_t *fb, const char *t)
{
    hud_text(fb, F, 0, 0, t);
    for (int x = 0; x < HUD_W; x += 2) hud_pixel(fb, x, 13, true);   /* 점선 */
}

/* 한 줄에 맞춰 자르고 … 붙이기 */
static void text_fit(hud_fb_t *fb, int x, int y, int w, const char *s)
{
    if (hud_text_width(F, s) <= w) { hud_text(fb, F, x, y, s); return; }
    char buf[192];
    size_t n = 0;
    int ell = hud_text_width(F, "…");
    const char *p = s;
    while (*p) {
        const char *q = p;
        hud_utf8_next(&q);
        if (hud_text_width_n(F, s, (size_t)(q - s)) + ell > w || (size_t)(q - s) >= sizeof buf - 4) break;
        p = q;
    }
    n = (size_t)(p - s);
    memcpy(buf, s, n);
    strcpy(buf + n, "…");
    for (char *c = buf; *c; c++) if (*c == '\n') *c = ' ';
    hud_text(fb, F, x, y, buf);
}

static void draw_lines(hud_fb_t *fb, const char *text, int x, int y, int w, int max_lines, int pitch)
{
    hud_line_t L[8];
    int n = hud_wrap(F, text, w, L, max_lines < 8 ? max_lines : 8);
    char buf[192];
    for (int i = 0; i < n; i++) {
        size_t l = L[i].len < sizeof buf - 1 ? L[i].len : sizeof buf - 1;
        memcpy(buf, text + L[i].off, l); buf[l] = 0;
        hud_text(fb, F, x, y + i * pitch, buf);
    }
}

static void progress_bar(hud_fb_t *fb, int x, int y, int w, int h, int pct)
{
    hud_round_rect(fb, x, y, w, h, h / 2 > 3 ? 3 : h / 2, false);
    int fw = (w - 4) * (pct < 0 ? 0 : pct > 100 ? 100 : pct) / 100;
    if (fw > 0) hud_fill(fb, x + 2, y + 2, fw, h - 4, true);
}

/* ── 답변 레이아웃 (상태머신도 페이지 수 계산에 사용) ── */
#define ANS_MAX_LINES 64
int screens_answer_pages(const char *text)
{
    static hud_line_t L[ANS_MAX_LINES];
    int n = hud_wrap(F, text, ANS_WIDTH, L, ANS_MAX_LINES);
    return n == 0 ? 1 : (n + ANS_LINES - 1) / ANS_LINES;
}

/* ── 화면별 ─────────────────────────────────────── */
static void scr_boot(hud_fb_t *fb)
{
    icon_glasses(fb, 64, 12);
    hud_text_center(fb, F, 36, "AiGlass");
}

static void scr_dash(hud_fb_t *fb, const app_sm_t *sm, const screens_env_t *e)
{
    char b[48];
    if (e->time_valid) {
        snprintf(b, sizeof b, "%d/%d (%s)", e->mon, e->day, WDAY[e->wday % 7]);
        hud_text(fb, F, 0, 0, b);
        snprintf(b, sizeof b, "%02d:%02d", e->hour, e->min);
    } else {
        hud_text(fb, F, 0, 0, sm->wifi ? "시간 맞추는 중" : "");
        strcpy(b, "--:--");
    }
    icon_wifi(fb, 92, 1, sm->wifi, e->rssi);
    icon_battery(fb, 109, 2, sm->battery, sm->charging);
    int w = hud_text_width(&font_num30, b);
    hud_text(fb, &font_num30, (HUD_W - w) / 2, 12, b);
    /* 아래 카드 줄: 경고가 우선, 아니면 탭으로 넘기는 카드(마지막 답 / 메모 / 앱 위젯) */
    if (sm->battery >= 0 && (sm->batt_low || sm->battery <= 15)) {
        snprintf(b, sizeof b, "배터리 %s%d%% · 충전 필요", sm->batt_est ? "~" : "", sm->battery);
        hud_text_center(fb, F, 51, b);
        return;
    }
    if (sm->ota_avail && sm->dash_card == 0) {
        hud_text_center(fb, F, 51, "업데이트 있음 · 메뉴>정보");
        return;
    }
    const char *tag = NULL, *body = NULL;
    int card = sm->dash_card, ncards = 1 + sm->note_count;
    int widgets[2], nw = 0;
    for (int i = 0; i < 2 && sm->ops.widget; i++) if (sm->ops.widget(sm->ops.ctx, i)) widgets[nw++] = i;
    ncards += nw;
    if (card >= ncards) card = 0;
    if (card == 0) { tag = "AI"; body = sm->last_answer[0] ? sm->last_answer : NULL; }
    else if (card <= sm->note_count) { tag = "메모"; body = sm->notes[card - 1]; }
    else { tag = "앱"; body = sm->ops.widget(sm->ops.ctx, widgets[card - 1 - sm->note_count]); }
    if (!body) { hud_text_center(fb, F, 51, "길게 눌러 질문하기"); }
    else {
        /* 태그는 반전 알약, 내용은 한 줄 */
        int tw = hud_text_width(F, tag) + 4;
        hud_text(fb, F, 2, 50, tag);
        invert_round(fb, 0, 50, tw, 13);
        text_fit(fb, tw + 3, 51, HUD_W - tw - 3 - (ncards > 1 ? 4 : 0), body);
    }
    if (ncards > 1) {   /* 오른쪽 세로 점: 카드 위치 */
        int y0 = 63 - ncards * 3;
        for (int i = 0; i < ncards; i++) {
            if (i == card) hud_fill(fb, HUD_W - 2, y0 + i * 3, 2, 2, true);
            else hud_pixel(fb, HUD_W - 1, y0 + i * 3, true);
        }
    }
}

static void icon_pen(hud_fb_t *fb, int x, int y)   /* 약 18x24 메모 아이콘 */
{
    hud_rect(fb, x, y + 2, 14, 20);
    for (int i = 0; i < 4; i++) hud_hline(fb, x + 3, x + 10, y + 7 + i * 4);
    for (int i = 0; i < 10; i++) { hud_pixel(fb, x + 8 + i / 2 + 3, y + 20 - i, true); hud_pixel(fb, x + 9 + i / 2 + 3, y + 20 - i, true); }
}

static void level_meter(hud_fb_t *fb, int lv)
{
    for (int i = 0; i < 12; i++) {
        int shape = 100 - (i - 6) * (i - 6) * 6;
        int h = 2 + (lv * shape / 100) * 22 / 100;
        if (h < 2) h = 2;
        hud_fill(fb, 38 + i * 7, 40 - h / 2, 4, h, true);
    }
}

static void scr_note(hud_fb_t *fb, const app_sm_t *sm)
{
    icon_pen(fb, 8, 8);
    hud_text(fb, F, 36, 2, "메모하는 중");
    level_meter(fb, sm->mic_level);
    char b[24];
    uint32_t ms = sm->now - sm->rec_start;
    snprintf(b, sizeof b, "%u.%u초", (unsigned)(ms / 1000), (unsigned)(ms / 100 % 10));
    hud_text(fb, F, 36, 51, b);
    hud_text_right(fb, F, HUD_W, 51, "떼면 저장");
}

static void scr_app_placeholder(hud_fb_t *fb)
{
    title_bar(fb, "앱");
    hud_text_center(fb, F, 26, "앱 화면 기다리는 중");
    hud_text_center(fb, F, 51, "뒤쪽 길게 = 홈");
}

static void scr_listen(hud_fb_t *fb, const app_sm_t *sm)
{
    icon_mic(fb, 6, 8);
    hud_text(fb, F, 36, 2, sm->have_photo ? "사진에 대해 질문" : "듣고 있어요");
    if (sm->have_photo) icon_camera(fb, 6, 50, 1);
    level_meter(fb, sm->mic_level);
    char b[24];
    uint32_t ms = sm->now - sm->rec_start;
    snprintf(b, sizeof b, "%u.%u초", (unsigned)(ms / 1000), (unsigned)(ms / 100 % 10));
    hud_text(fb, F, 36, 51, b);
    hud_text_right(fb, F, HUD_W, 51, "떼면 전송");
}

static void scr_capture(hud_fb_t *fb, const app_sm_t *sm)
{
    icon_camera(fb, 48, 8, 2);
    if (sm->have_photo) {
        hud_text_center(fb, F, 40, "찰칵!");
        for (int a = 0; a < 8; a++) {   /* 플래시 선 */
            static const int8_t d[8][2] = { {-1,-1},{0,-1},{1,-1},{1,0},{1,1},{0,1},{-1,1},{-1,0} };
            hud_line(fb, 64 + d[a][0] * 22, 19 + d[a][1] * 14, 64 + d[a][0] * 27, 19 + d[a][1] * 17);
        }
    } else {
        hud_text_center(fb, F, 40, "촬영 중");
    }
}

static void scr_photo_wait(hud_fb_t *fb, const app_sm_t *sm)
{
    icon_camera(fb, 0, 2, 2);
    hud_text(fb, F, 38, 2, "사진 찍었어요");
    hud_text(fb, F, 38, 18, "길게 눌러");
    hud_text(fb, F, 38, 31, "질문하기");
    int left = (int)(T_PHOTO_WAIT - (sm->now - sm->t_enter) + 999) / 1000;
    if (left < 0) left = 0;
    char b[40];
    snprintf(b, sizeof b, "%d초 뒤 \"이게 뭐야?\"", left);
    hud_text_center(fb, F, 51, b);
}

static void scr_think(hud_fb_t *fb, const app_sm_t *sm)
{
    if (sm->question[0]) {
        hud_text(fb, F, 0, 0, "Q.");
        draw_lines(fb, sm->question, 14, 0, HUD_W - 14, 3, 12);
    } else {
        hud_text_center(fb, F, 12, sm->have_photo ? "사진 보는 중" : "듣고 이해하는 중");
    }
    /* 점 3개 물결 */
    int ph = (int)(sm->now / 160) % 6;
    for (int i = 0; i < 3; i++) {
        int up = (ph == i || ph == i + 1) ? 3 : 0;
        hud_circle(fb, 52 + i * 12, 52 - up, 2, true);
    }
}

static void scr_answer(hud_fb_t *fb, const app_sm_t *sm)
{
    static hud_line_t L[ANS_MAX_LINES];
    int n = hud_wrap(F, sm->answer, ANS_WIDTH, L, ANS_MAX_LINES);
    int pages = n == 0 ? 1 : (n + ANS_LINES - 1) / ANS_LINES;
    int page = sm->page < pages ? sm->page : pages - 1;
    char buf[192];
    int last_x = 0, last_y = 0;
    for (int i = 0; i < ANS_LINES; i++) {
        int li = page * ANS_LINES + i;
        if (li >= n) break;
        size_t l = L[li].len < sizeof buf - 1 ? L[li].len : sizeof buf - 1;
        memcpy(buf, sm->answer + L[li].off, l); buf[l] = 0;
        last_x = hud_text(fb, F, 0, i * ANS_LINE_PITCH, buf);
        last_y = i * ANS_LINE_PITCH;
    }
    if (pages > 1) {   /* 스크롤바 */
        int h = HUD_H / pages; if (h < 6) h = 6;
        int y0 = (HUD_H - h) * page / (pages - 1);
        for (int y = 0; y < HUD_H; y += 2) hud_pixel(fb, HUD_W - 2, y, true);
        hud_fill(fb, HUD_W - 3, y0, 3, h, true);
    }
    if (!sm->ans_done && page == pages - 1 && (sm->now / 400) % 2 == 0)   /* 받는 중 커서 */
        hud_fill(fb, last_x + 2, last_y + 3, 5, 9, true);
    if (sm->head_up && sm->question[0]) {   /* 고개 들면 위쪽에 질문(맥락) 카드 */
        hud_fill(fb, 0, 0, HUD_W, 27, false);
        hud_text(fb, F, 3, 1, "Q.");
        draw_lines(fb, sm->question, 17, 1, HUD_W - 20, 2, 12);
        invert_round(fb, 0, 0, HUD_W, 27);
    }
}

static void menu_value(const app_sm_t *sm, int item, char *b, size_t n)
{
    b[0] = 0;
    if (item == MENU_MODE) snprintf(b, n, "%s", sm->disp_mode == 1 ? "왼쪽" : sm->disp_mode == 2 ? "오른쪽" : "양안");
    else if (item == MENU_BRIGHT && sm->ops.load_int) snprintf(b, n, "%d%%", (int)sm->ops.load_int(sm->ops.ctx, "disp.bright", 128) * 100 / 200);
    else if (item == MENU_VOLUME && sm->ops.load_int) snprintf(b, n, "%d%%", (int)sm->ops.load_int(sm->ops.ctx, "aud.vol", 50));
}

static void scr_applist(hud_fb_t *fb, const app_sm_t *sm)
{
    title_bar(fb, "앱");
    int n = sm->ops.app_count ? sm->ops.app_count(sm->ops.ctx) : 0;
    char b[24];
    if (n <= 0) { hud_text_center(fb, F, 28, "연결된 앱 없음"); return; }
    snprintf(b, sizeof b, "%d/%d", sm->menu_idx + 1, n);
    hud_text_right(fb, F, HUD_W, 0, b);
    for (int r = -1; r <= 1; r++) {
        if (n < 3 && r != 0 && (n == 1 || r == -1)) continue;   /* 2개면 아래로 */
        int idx = (sm->menu_idx + r + n) % n;
        int y = 30 + r * 16;
        const char *nm = sm->ops.app_name ? sm->ops.app_name(sm->ops.ctx, idx) : NULL;
        text_fit(fb, 6, y, HUD_W - 12, nm ? nm : "?");
        if (r == 0) invert_round(fb, 0, y - 2, HUD_W, 16);
    }
}

static void scr_menu(hud_fb_t *fb, const app_sm_t *sm)
{
    if (sm->applist) { scr_applist(fb, sm); return; }
    title_bar(fb, "메뉴");
    char b[24];
    snprintf(b, sizeof b, "%d/%d", sm->menu_idx + 1, MENU__COUNT);
    hud_text_right(fb, F, HUD_W, 0, b);
    /* 가운데가 선택된 3줄 창 */
    for (int r = -1; r <= 1; r++) {
        int idx = (sm->menu_idx + r + MENU__COUNT) % MENU__COUNT;
        int y = 30 + r * 16;
        hud_text(fb, F, 6, y, APP_MENU_LABELS[idx]);
        menu_value(sm, idx, b, sizeof b);
        if (b[0]) hud_text_right(fb, F, HUD_W - 6, y, b);
        if (r == 0) invert_round(fb, 0, y - 2, HUD_W, 16);
    }
}

static void scr_adjust(hud_fb_t *fb, const app_sm_t *sm)
{
    title_bar(fb, sm->adj_item == 0 ? "밝기" : "볼륨");
    int pct = sm->adj_item == 0 ? sm->adj_value * 100 / 200 : sm->adj_value;
    char b[16];
    snprintf(b, sizeof b, "%d%%", pct);
    hud_text_center(fb, F, 20, b);
    progress_bar(fb, 4, 36, 120, 10, sm->adj_item == 0 ? sm->adj_value * 100 / 200 : sm->adj_value * 100 / 80);
    hud_text_center(fb, F, 51, "밀어서 조절 · 탭 저장");
}

static void scr_align(hud_fb_t *fb, const app_sm_t *sm)
{
    /* 양쪽 눈에 같은 십자선 → 겹쳐 보이도록 오프셋 조절 */
    hud_hline(fb, 40, 88, 32); hud_vline(fb, 64, 8, 56);
    hud_circle(fb, 64, 32, 12, false);
    hud_rect(fb, 0, 0, HUD_W, HUD_H);
    static const char *const names[ALIGN_FIELDS] = { "왼눈 좌우", "왼눈 상하", "오른눈 좌우", "오른눈 상하", "왼눈 회전", "오른눈 회전" };
    char b[32];
    if (sm->align_field >= 4) snprintf(b, sizeof b, "%s %d°", names[sm->align_field], sm->align_v[sm->align_field]);
    else snprintf(b, sizeof b, "%s %+d", names[sm->align_field], sm->align_v[sm->align_field]);
    hud_fill(fb, 1, 47, HUD_W - 2, 15, false);   /* 테두리 안쪽 여백 */
    hud_text_center(fb, F, 48, b);
    hud_text(fb, F, 3, 2, "정렬");
    char pg[16];
    snprintf(pg, sizeof pg, "%d/%d", sm->align_field + 1, ALIGN_FIELDS);
    hud_text_right(fb, F, HUD_W - 3, 2, pg);
}

static void scr_setup(hud_fb_t *fb, const app_sm_t *sm)
{
    title_bar(fb, "설정 모드");
    hud_text_right(fb, F, HUD_W, 0, "두번탭 닫기");
    if (!sm->setup_ready) { hud_text_center(fb, F, 28, "준비 중…"); return; }
    char b[64];
    snprintf(b, sizeof b, "Wi-Fi %s", sm->setup_ssid);  text_fit(fb, 0, 16, HUD_W, b);
    snprintf(b, sizeof b, "비번 %s", sm->setup_pass);    text_fit(fb, 0, 28, HUD_W, b);
    text_fit(fb, 0, 40, HUD_W, sm->setup_url[0] ? sm->setup_url + (strncmp(sm->setup_url, "http://", 7) ? 0 : 7) : "192.168.4.1");
    snprintf(b, sizeof b, "PIN %s", sm->setup_pin);     hud_text(fb, F, 0, 52, b);
}

static void scr_info(hud_fb_t *fb, const app_sm_t *sm, const screens_env_t *e)
{
    title_bar(fb, "정보");
    char b[64];
    snprintf(b, sizeof b, "v%s  ID %s", e->fw_ver ? e->fw_ver : "?", e->dev_id ? e->dev_id : "?");
    text_fit(fb, 0, 16, HUD_W, b);
    if (sm->battery >= 0) snprintf(b, sizeof b, "배터리 %s%d%%%s", sm->batt_est ? "~" : "", sm->battery, sm->charging ? " 충전중" : "");
    else snprintf(b, sizeof b, "배터리 -%s", sm->charging ? " 충전중" : "");
    hud_text(fb, F, 0, 28, b);
    if (sm->wifi) snprintf(b, sizeof b, "Wi-Fi %d dBm  %d°C", e->rssi, sm->temp_c);
    else snprintf(b, sizeof b, "Wi-Fi 끊김  %d°C", sm->temp_c);
    hud_text(fb, F, 0, 40, b);
    hud_text(fb, F, 0, 52, sm->ota_avail ? "업데이트: 탭" : "최신 버전");
}

static void scr_ota(hud_fb_t *fb, const app_sm_t *sm)
{
    title_bar(fb, "업데이트");
    char b[24];
    snprintf(b, sizeof b, "%d%%", sm->ota_pct);
    hud_text_center(fb, F, 20, b);
    progress_bar(fb, 4, 36, 120, 10, sm->ota_pct);
    hud_text_center(fb, F, 51, "끄지 마세요");
}

static void scr_error(hud_fb_t *fb, const app_sm_t *sm)
{
    /* 경고 삼각형 */
    for (int y = 0; y < 20; y++) { hud_pixel(fb, 12 - y * 12 / 20, 6 + y, true); hud_pixel(fb, 12 + y * 12 / 20, 6 + y, true); }
    hud_hline(fb, 0, 24, 26);
    hud_vline(fb, 12, 12, 19); hud_vline(fb, 13, 12, 19);
    hud_fill(fb, 12, 22, 2, 2, true);
    draw_lines(fb, sm->err, 30, 2, HUD_W - 30, 5, 12);
}

static void scr_bye(hud_fb_t *fb)
{
    icon_glasses(fb, 64, 12);
    hud_text_center(fb, F, 36, "안녕히 계세요");
}

void screens_render(hud_fb_t *fb, const void *smv, const screens_env_t *e)
{
    const app_sm_t *sm = smv;
    hud_clear(fb);
    switch (sm->st) {
    case ST_BOOT:       scr_boot(fb); break;
    case ST_OFF:        break;
    case ST_DASH:       scr_dash(fb, sm, e); break;
    case ST_LISTEN:     scr_listen(fb, sm); break;
    case ST_CAPTURE:    scr_capture(fb, sm); break;
    case ST_PHOTO_WAIT: scr_photo_wait(fb, sm); break;
    case ST_THINK:      scr_think(fb, sm); break;
    case ST_ANSWER:     scr_answer(fb, sm); break;
    case ST_MENU:       scr_menu(fb, sm); break;
    case ST_ADJUST:     scr_adjust(fb, sm); break;
    case ST_ALIGN:      scr_align(fb, sm); break;
    case ST_SETUP:      scr_setup(fb, sm); break;
    case ST_INFO:       scr_info(fb, sm, e); break;
    case ST_OTA:        scr_ota(fb, sm); break;
    case ST_ERROR:      scr_error(fb, sm); break;
    case ST_BYE:        scr_bye(fb); break;
    case ST_NOTE:       scr_note(fb, sm); break;
    case ST_APP:        scr_app_placeholder(fb); break;
    default: break;
    }
    if (sm->toast[0] && sm->st != ST_OFF) {   /* 토스트: 아래쪽 반전 알약 */
        int w = hud_text_width(F, sm->toast) + 12;
        if (w > HUD_W) w = HUD_W;
        int x = (HUD_W - w) / 2;
        hud_fill(fb, 0, 48, HUD_W, 16, false);   /* 아래 줄 전체를 비우고 */
        hud_text(fb, F, x + 6, 50, sm->toast);
        invert_round(fb, x, 49, w, 15);
    }
}

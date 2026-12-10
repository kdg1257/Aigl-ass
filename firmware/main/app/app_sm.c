#include "app_sm.h"
#include "app_keys.h"
#include "../ui/screens.h"
#include <stdio.h>
#include <string.h>

const char *const APP_MENU_LABELS[MENU__COUNT] = {
    "앱", "밝기", "볼륨", "화면 모드", "양안 정렬", "새 대화", "설정 모드", "정보", "끄기",
};

static const char *const ST_NAMES[ST__COUNT] = {
    "BOOT", "OFF", "DASH", "LISTEN", "CAPTURE", "PHOTO_WAIT", "THINK", "ANSWER",
    "MENU", "ADJUST", "ALIGN", "SETUP", "INFO", "OTA", "ERROR", "BYE", "NOTE", "APP",
};

const char *app_state_name(app_state_t st) { return st < ST__COUNT ? ST_NAMES[st] : "?"; }

#define OP(sm, name, ...) do { if ((sm)->ops.name) (sm)->ops.name((sm)->ops.ctx, ##__VA_ARGS__); } while (0)

static void go(app_sm_t *sm, app_state_t st)
{
    app_state_t old = sm->st;
    sm->st = st;
    sm->t_enter = sm->now;
    sm->dirty = true;
    if (sm->app_dim && st != ST_APP) { sm->app_dim = false; old = ST_OFF; }   /* 앱 화면만 꺼져 있었음 → 다시 켬 */
    if (st == ST_APP && old != ST_APP) sm->app_active_at = sm->now;
    bool was_off = (old == ST_OFF), is_off = (st == ST_OFF);
    if (was_off != is_off || old == ST_BOOT) OP(sm, screen, !is_off);
}

static void copy_str(char *dst, size_t n, const char *src)
{
    if (!src) src = "";
    size_t l = strlen(src);
    if (l >= n) {
        l = n - 1;
        while (l > 0 && ((unsigned char)src[l] & 0xC0) == 0x80) l--;   /* UTF-8 경계 */
    }
    memcpy(dst, src, l);
    dst[l] = 0;
}

static uint32_t new_job(app_sm_t *sm) { return ++sm->job; }
static void toast(app_sm_t *sm, const char *t);

static void fail(app_sm_t *sm, const char *msg)
{
    copy_str(sm->err, sizeof sm->err, msg && msg[0] ? msg : "오류");
    OP(sm, sound, "error");
    go(sm, ST_ERROR);
}

static void cancel_all(app_sm_t *sm)
{
    new_job(sm);              /* 이후 도착하는 결과 무시 */
    OP(sm, cancel);
    sm->have_photo = false;
}

static void start_listen(app_sm_t *sm, bool keep_photo)
{
    bool photo = keep_photo && sm->have_photo;
    uint32_t job = new_job(sm);
    if (sm->st == ST_THINK || sm->st == ST_ANSWER) OP(sm, cancel);
    sm->have_photo = photo;
    sm->rec_start = sm->now;
    sm->mic_level = 0;
    OP(sm, sound, "start");
    OP(sm, mic_start, job);
    go(sm, ST_LISTEN);
}

static void start_capture(app_sm_t *sm)
{
    uint32_t job = new_job(sm);
    if (sm->st == ST_THINK || sm->st == ST_ANSWER) OP(sm, cancel);
    sm->have_photo = false;
    OP(sm, sound, "shutter");     /* 촬영 알림음 + LED(BSP) — 끌 수 없음 */
    OP(sm, capture, job, sm->hot ? 640 : 1024);
    go(sm, ST_CAPTURE);
}

static void start_think(app_sm_t *sm, bool use_audio, const char *question)
{
    sm->question[0] = 0;
    if (question) copy_str(sm->question, sizeof sm->question, question);
    sm->ans_len = 0;
    sm->answer[0] = 0;
    sm->ans_done = false;
    sm->page = 0;
    sm->pages = 1;
    OP(sm, ask, sm->job, use_audio, sm->have_photo, question);
    go(sm, ST_THINK);
}

static void recompute_pages(app_sm_t *sm)
{
    sm->pages = screens_answer_pages(sm->answer);
    if (sm->pages < 1) sm->pages = 1;
}

static void append_answer(app_sm_t *sm, const char *chunk)
{
    if (!chunk) return;
    if (chunk[0] == '\f') { sm->ans_len = 0; sm->answer[0] = 0; sm->page = 0; chunk++; }
    size_t l = strlen(chunk);
    if (sm->ans_len + l >= sizeof sm->answer) l = sizeof sm->answer - 1 - sm->ans_len;
    memcpy(sm->answer + sm->ans_len, chunk, l);
    sm->ans_len += l;
    sm->answer[sm->ans_len] = 0;
    recompute_pages(sm);
    sm->dirty = true;
}

static void enter_answer(app_sm_t *sm)
{
    if (sm->st != ST_ANSWER) {
        sm->head_up = false;
        sm->page = 0;
        sm->page_shown_at = sm->now;
        sm->manual_until = 0;
        go(sm, ST_ANSWER);
    }
}

static void to_dash(app_sm_t *sm) { go(sm, ST_DASH); }

static void toast(app_sm_t *sm, const char *t)
{
    copy_str(sm->toast, sizeof sm->toast, t);
    sm->toast_until = sm->now + T_TOAST;
    sm->dirty = true;
}

static void start_note(app_sm_t *sm)
{
    uint32_t job = new_job(sm);
    sm->have_photo = false;
    sm->rec_start = sm->now;
    sm->mic_level = 0;
    sm->question[0] = 0;
    OP(sm, sound, "start");
    OP(sm, mic_start, job);
    go(sm, ST_NOTE);
}

static void save_note(app_sm_t *sm, const char *text)
{
    if (!text || !text[0]) return;
    memmove(sm->notes[1], sm->notes[0], sizeof sm->notes[0] * 2);
    copy_str(sm->notes[0], sizeof sm->notes[0], text);
    if (sm->note_count < 3) sm->note_count++;
    sm->dash_card = 1;     /* 새 메모를 대시보드에 */
}

static int widget_count(const app_sm_t *sm)
{
    int n = 0;
    for (int i = 0; i < 2 && sm->ops.widget; i++) if (sm->ops.widget(sm->ops.ctx, i)) n++;
    return n;
}
static int dash_cards(const app_sm_t *sm) { return 1 + sm->note_count + widget_count(sm); }

static void off(app_sm_t *sm)
{
    if (sm->st == ST_LISTEN || sm->st == ST_THINK || sm->st == ST_CAPTURE || sm->st == ST_PHOTO_WAIT) cancel_all(sm);
    go(sm, ST_OFF);
}

/* ── 메뉴 ─────────────────────────────────────────── */
static const char *const ALIGN_KEYS[ALIGN_FIELDS] = { AK_DISP_L_DX, AK_DISP_L_DY, AK_DISP_R_DX, AK_DISP_R_DY, AK_DISP_L_ROT, AK_DISP_R_ROT };
static int align_load(app_sm_t *sm, int i) { return sm->ops.load_int ? sm->ops.load_int(sm->ops.ctx, ALIGN_KEYS[i], 0) : 0; }
static void align_preview(app_sm_t *sm, int eye, const int *v)   /* v = align_v 형식 */
{ OP(sm, eye_preview, eye, v[eye * 2], v[eye * 2 + 1], v[4 + eye]); }

static const char *mode_key_value(int m) { return m == 1 ? "left" : m == 2 ? "right" : "binocular"; }

static void open_menu(app_sm_t *sm) { sm->menu_idx = 0; sm->applist = false; go(sm, ST_MENU); }
static int app_count(app_sm_t *sm) { return sm->ops.app_count ? sm->ops.app_count(sm->ops.ctx) : 0; }

static int wrap_i(int v, int lo, int hi) { if (v > hi) return lo; if (v < lo) return hi; return v; }

static void menu_select(app_sm_t *sm)
{
    switch ((menu_item_t)sm->menu_idx) {
    case MENU_APPS:
        if (app_count(sm) == 0) { toast(sm, "연결된 앱 없음"); break; }
        sm->applist = true;
        sm->menu_idx = 0;
        sm->dirty = true;
        break;
    case MENU_BRIGHT:
        sm->adj_item = 0;
        sm->adj_value = sm->ops.load_int ? sm->ops.load_int(sm->ops.ctx, AK_DISP_BRIGHT, 128) : 128;
        go(sm, ST_ADJUST);
        break;
    case MENU_VOLUME:
        sm->adj_item = 1;
        sm->adj_value = sm->ops.load_int ? sm->ops.load_int(sm->ops.ctx, AK_AUD_VOL, 50) : 50;
        go(sm, ST_ADJUST);
        break;
    case MENU_MODE:
        sm->disp_mode = (sm->disp_mode + 1) % 3;
        OP(sm, disp_mode, sm->disp_mode);
        OP(sm, save_str, AK_DISP_MODE, mode_key_value(sm->disp_mode));
        sm->dirty = true;     /* 메뉴에 남아서 현재 모드 표시 */
        break;
    case MENU_ALIGN:
        for (int i = 0; i < ALIGN_FIELDS; i++) sm->align_v[i] = align_load(sm, i);
        sm->align_field = 0;
        go(sm, ST_ALIGN);
        break;
    case MENU_NEWCHAT:
        OP(sm, reset_chat);
        sm->last_answer[0] = 0;
        OP(sm, sound, "ok");
        to_dash(sm);
        break;
    case MENU_SETUP:
        sm->setup_ready = false;
        sm->setup_from_menu = true;
        OP(sm, setup, true);
        go(sm, ST_SETUP);
        break;
    case MENU_INFO:
        go(sm, ST_INFO);
        break;
    case MENU_OFF:
        go(sm, ST_BYE);
        break;
    default: break;
    }
}

static void adjust_step(app_sm_t *sm, int dir)
{
    if (sm->adj_item == 0) {
        int v = sm->adj_value + dir * 20;
        if (v > 200) v = dir > 0 && sm->adj_value >= 200 ? 20 : 200;   /* 끝에서 한 번 더 → 처음 (스와이프 한 방향뿐인 devkit용) */
        if (v < 20) v = 20;
        sm->adj_value = v;
        OP(sm, brightness, v);
    } else {
        int v = sm->adj_value + dir * 10;
        if (v > 80) v = dir > 0 && sm->adj_value >= 80 ? 0 : 80;
        if (v < 0) v = 0;
        sm->adj_value = v;
        OP(sm, volume, v);
        OP(sm, sound, "ok");
    }
    sm->dirty = true;
}

static void adjust_save(app_sm_t *sm)
{
    OP(sm, save_int, sm->adj_item == 0 ? AK_DISP_BRIGHT : AK_AUD_VOL, sm->adj_value);
    go(sm, ST_MENU);
}

static void align_step(app_sm_t *sm, int dir)
{
    int f = sm->align_field;
    if (f >= 4) sm->align_v[f] = sm->align_v[f] == 180 ? 0 : 180;   /* 회전: 0 ↔ 180 */
    else {
        int v = sm->align_v[f] + dir;
        if (v > 8) v = -8;
        if (v < -8) v = 8;
        sm->align_v[f] = v;
    }
    align_preview(sm, f >= 4 ? f - 4 : f / 2, sm->align_v);
    sm->dirty = true;
}

static void align_save(app_sm_t *sm)
{
    for (int i = 0; i < ALIGN_FIELDS; i++) OP(sm, save_int, ALIGN_KEYS[i], sm->align_v[i]);
    OP(sm, sound, "ok");
    go(sm, ST_MENU);
}

static void align_revert(app_sm_t *sm)   /* 저장 안 한 미리보기 되돌림 */
{
    int v[ALIGN_FIELDS];
    for (int i = 0; i < ALIGN_FIELDS; i++) v[i] = align_load(sm, i);
    for (int e = 0; e < 2; e++) align_preview(sm, e, v);
}

/* ── 공개 API ─────────────────────────────────────── */
void app_sm_init(app_sm_t *sm, const app_ops_t *ops, uint32_t now)
{
    memset(sm, 0, sizeof *sm);
    if (ops) sm->ops = *ops;
    sm->now = sm->t_enter = sm->t_input = now;
    sm->battery = -1;
    sm->worn = true;
    sm->st = ST_BOOT;
    sm->dirty = true;
    sm->pages = 1;
    const char *m = sm->ops.load_str ? sm->ops.load_str(sm->ops.ctx, AK_DISP_MODE, "binocular") : "binocular";
    sm->disp_mode = !strcmp(m, "left") ? 1 : !strcmp(m, "right") ? 2 : 0;
    OP(sm, sound, "boot");
}

static bool is_user_input(app_in_t in) { return in <= IN_HEAD_UP; }

void app_sm_handle(app_sm_t *sm, const app_ev_t *ev, uint32_t now)
{
    sm->now = now;
    app_in_t in = ev->in;

    /* 작업 결과: 오래된 job 무시 */
    if (in >= IN_REC_DONE && in <= IN_FAIL && ev->job != sm->job) return;

    if (is_user_input(in)) { sm->t_input = now; OP(sm, activity); }

    /* 상태 무관 시스템 이벤트 */
    switch (in) {
    case IN_BATT_LOW:   sm->batt_low = true; sm->battery = ev->value; OP(sm, sound, "error"); sm->dirty = true;
                        if (sm->st == ST_OFF) to_dash(sm);
                        return;
    case IN_BATT_CRIT:  cancel_all(sm); sm->battery = ev->value; copy_str(sm->err, sizeof sm->err, "배터리 부족 — 곧 꺼져요");
                        OP(sm, sound, "error"); go(sm, ST_ERROR); return;
    case IN_BATT:       if (sm->battery != ev->value || sm->batt_est != (ev->pad != 0)) { sm->battery = ev->value; sm->batt_est = ev->pad != 0; sm->dirty = true; } return;
    case IN_CHARGING:   sm->charging = ev->value != 0; sm->dirty = true; if (sm->st == ST_OFF && sm->charging) to_dash(sm); return;
    case IN_WIFI_UP:    sm->wifi = true; sm->dirty = true; return;
    case IN_WIFI_DOWN:  sm->wifi = false; sm->dirty = true; return;
    case IN_TIME_SYNCED: sm->time_ok = true; sm->dirty = true; return;
    case IN_OTA_AVAIL:  sm->ota_avail = true; sm->dirty = true; return;
    case IN_OTA_PROGRESS:
        sm->ota_pct = ev->value;
        if (ev->value < 0) { fail(sm, "업데이트 실패"); return; }
        if (sm->st != ST_OTA) go(sm, ST_OTA);
        sm->dirty = true;
        return;
    case IN_POWER_OFF_REQ: cancel_all(sm); go(sm, ST_BYE); return;
    case IN_CFG_CHANGED: sm->dirty = true; return;
    case IN_MIC_LEVEL:  sm->mic_level = ev->value; if (sm->st == ST_LISTEN) sm->dirty = true; return;
    case IN_TEMP:
        sm->temp_c = ev->value;
        sm->hot = ev->value >= 70;
        if (ev->value >= 80 && sm->st != ST_ERROR && sm->st != ST_BYE) {
            cancel_all(sm);
            copy_str(sm->err, sizeof sm->err, "기기가 뜨거워요. 잠시 쉬어요");
            OP(sm, sound, "error");
            go(sm, ST_ERROR);
        }
        return;
    case IN_REMOVED:    sm->worn = false; if (sm->st != ST_SETUP && sm->st != ST_OTA && sm->st != ST_BYE) off(sm); return;
    case IN_WORN:       sm->worn = true; if (sm->st == ST_OFF) to_dash(sm); return;
    case IN_SETUP_STARTED:
        if (sm->ops.setup_info) sm->ops.setup_info(sm->ops.ctx, sm->setup_ssid, sm->setup_pass, sm->setup_url, sm->setup_pin);
        sm->setup_ready = true;
        if (sm->st != ST_SETUP) { sm->setup_from_menu = false; go(sm, ST_SETUP); }
        sm->dirty = true;
        return;
    case IN_SETUP_STOPPED: if (sm->st == ST_SETUP) to_dash(sm); return;
    case IN_APP_START:
        if (sm->st == ST_LISTEN || sm->st == ST_THINK || sm->st == ST_NOTE) return;   /* 질문 중엔 양보 안 함 */
        if (sm->st == ST_SETUP || sm->st == ST_OTA || sm->st == ST_BYE) return;
        go(sm, ST_APP);
        return;
    case IN_APP_END:   if (sm->st == ST_APP) to_dash(sm); return;
    case IN_APP_DIRTY:
        if (sm->st == ST_APP) { sm->dirty = true; if (!sm->app_dim) sm->app_active_at = now; }   /* 꺼진 동안 프레임은 깨우지 않음 (주의 끌기는 오버레이로) */
        return;
    case IN_OVERLAY:
        sm->overlay = ev->value != 0;
        sm->dirty = true;
        if (sm->overlay) {
            if (sm->st == ST_OFF) to_dash(sm);
            else if (sm->st == ST_APP && sm->app_dim) { sm->app_dim = false; sm->app_active_at = now; OP(sm, screen, true); }
        } else if (sm->st == ST_DASH) sm->t_enter = now;   /* 사라진 뒤 대시보드 5초 더 */
        return;
    default: break;
    }

    switch (sm->st) {
    case ST_BOOT:
        if (in == IN_TAP || in == IN_HEAD_UP) to_dash(sm);
        else if (in == IN_LONG_START) start_listen(sm, false);
        break;

    case ST_OFF:
    case ST_DASH:
        /* 고개 들기 = 대시보드, 탭 = (꺼져 있으면 켜기 / 켜져 있으면 아래 카드 넘김), 두 번 탭 = 사진 질문,
         * 길게 = 질문(앞 패드) / 메모(뒤 패드), 스와이프 = 메뉴 */
        if (in == IN_HEAD_UP) { if (sm->st == ST_OFF) to_dash(sm); }
        else if (in == IN_TAP) {
            if (sm->st == ST_OFF) to_dash(sm);
            else { sm->dash_card = (sm->dash_card + 1) % dash_cards(sm); sm->t_enter = now; sm->dirty = true; }
        }
        else if (in == IN_HEAD_DOWN && sm->st == ST_DASH) off(sm);
        else if (in == IN_LONG_START) { if (ev->pad == PAD_REAR) start_note(sm); else start_listen(sm, false); }
        else if (in == IN_DOUBLE) start_capture(sm);
        else if (in == IN_SWIPE_FWD || in == IN_SWIPE_BACK) open_menu(sm);
        break;

    case ST_NOTE:
        if (in == IN_LONG_END) { OP(sm, mic_stop); sm->dirty = true; }
        else if (in == IN_REC_DONE) {
            if (ev->value < T_MIN_REC) { cancel_all(sm); to_dash(sm); }
            else { OP(sm, transcribe, sm->job); copy_str(sm->question, sizeof sm->question, "…"); sm->dirty = true; }
        }
        else if (in == IN_STT_DONE) {
            if (ev->text && ev->text[0]) { save_note(sm, ev->text); OP(sm, sound, "ok"); to_dash(sm); toast(sm, "메모 저장됨"); }
            else fail(sm, "말소리를 못 들었어요");
        }
        else if (in == IN_FAIL) fail(sm, ev->text);
        else if (in == IN_TAP || in == IN_DOUBLE) { cancel_all(sm); to_dash(sm); }
        break;

    case ST_APP:
        /* 뒤쪽 패드 길게 = 홈(예약), 나머지는 SDK 앱으로 */
        if (in == IN_LONG_START && ev->pad == PAD_REAR) { OP(sm, app_input, IN_APP_END, PAD_REAR); to_dash(sm); }
        else if (sm->app_dim) {   /* 화면만 꺼진 상태: 탭/고개 들기 등은 화면만 켜고 앱에는 안 넘김 */
            if (is_user_input(in)) { sm->app_dim = false; sm->app_active_at = now; OP(sm, screen, true); sm->dirty = true; }
        }
        else if (in <= IN_HEAD_DOWN) { sm->app_active_at = now; OP(sm, app_input, in, ev->pad); }
        break;

    case ST_LISTEN:
        if (in == IN_LONG_END) {
            OP(sm, mic_stop);   /* REC_DONE이 오면 THINK로 */
            sm->use_audio = true;
            sm->dirty = true;
        } else if (in == IN_REC_DONE) {
            if (ev->value < T_MIN_REC && !sm->have_photo) { cancel_all(sm); to_dash(sm); }  /* 실수로 짧게 */
            else start_think(sm, ev->value >= T_MIN_REC, ev->value >= T_MIN_REC ? NULL : "이게 뭐야?");
        } else if (in == IN_FAIL) fail(sm, ev->text);
        else if (in == IN_TAP || in == IN_DOUBLE) { cancel_all(sm); to_dash(sm); }
        break;

    case ST_CAPTURE:
        if (in == IN_PHOTO_DONE) { sm->have_photo = true; sm->t_enter = now; sm->dirty = true; }
        else if (in == IN_PHOTO_FAIL || in == IN_FAIL) fail(sm, ev->text ? ev->text : "카메라 오류");
        else if (in == IN_LONG_START && sm->have_photo) start_listen(sm, true);
        break;

    case ST_PHOTO_WAIT:
        if (in == IN_LONG_START) start_listen(sm, true);
        else if (in == IN_TAP) { cancel_all(sm); to_dash(sm); }
        else if (in == IN_DOUBLE) start_think(sm, false, "이게 뭐야?");
        break;

    case ST_THINK:
    case ST_ANSWER:
        if (in == IN_STT_DONE) { copy_str(sm->question, sizeof sm->question, ev->text); sm->dirty = true; }
        else if (in == IN_AI_TEXT) { append_answer(sm, ev->text); enter_answer(sm); }
        else if (in == IN_AI_DONE) {
            if (ev->text) { sm->ans_len = 0; sm->answer[0] = 0; append_answer(sm, ev->text); }
            sm->ans_done = true;
            sm->have_photo = false;          /* 사진은 답 후 폐기 (cam.keep=0) */
            copy_str(sm->last_answer, sizeof sm->last_answer, sm->answer);
            enter_answer(sm);
            sm->t_input = now;               /* 20초 타이머 시작 */
            OP(sm, sound, "ok");
            OP(sm, speak, sm->answer);
        } else if (in == IN_FAIL) fail(sm, ev->text);
        /* Even 계열 제스처: 길게 = 이어서 질문, 탭 = 다음 쪽(마지막 쪽이면 닫기),
         * 스와이프 = 앞/뒤 쪽, 두 번 탭 = 닫기, 고개 들기 = 질문(맥락) 보기 */
        else if (in == IN_LONG_START) start_listen(sm, false);
        else if (in == IN_DOUBLE) { if (sm->st == ST_THINK) cancel_all(sm); off(sm); }
        else if (sm->st == ST_THINK && in == IN_TAP) { cancel_all(sm); to_dash(sm); }
        else if (sm->st == ST_ANSWER && in == IN_HEAD_UP) { sm->head_up = true; sm->dirty = true; }
        else if (sm->st == ST_ANSWER && in == IN_HEAD_DOWN) { if (sm->head_up) { sm->head_up = false; sm->dirty = true; } }
        else if (sm->st == ST_ANSWER && in == IN_TAP && sm->page + 1 >= sm->pages && sm->ans_done) off(sm);
        else if (sm->st == ST_ANSWER && (in == IN_TAP || in == IN_SWIPE_FWD || in == IN_SWIPE_BACK)) {
            int p = sm->page + (in == IN_SWIPE_BACK ? -1 : 1);
            if (p >= sm->pages) p = in == IN_TAP ? sm->pages - 1 : 0;
            if (p < 0) p = sm->pages - 1;
            sm->page = p;
            sm->page_shown_at = now;
            sm->manual_until = now + 10000;
            sm->dirty = true;
        }
        break;

    case ST_MENU:
        if (sm->applist) {
            int n = app_count(sm);
            if (n == 0) { sm->applist = false; sm->dirty = true; break; }
            if (in == IN_SWIPE_FWD) { sm->menu_idx = wrap_i(sm->menu_idx + 1, 0, n - 1); sm->dirty = true; }
            else if (in == IN_SWIPE_BACK) { sm->menu_idx = wrap_i(sm->menu_idx - 1, 0, n - 1); sm->dirty = true; }
            else if (in == IN_TAP) { OP(sm, app_launch, sm->menu_idx); toast(sm, "앱 여는 중…"); }
            else if (in == IN_DOUBLE) { sm->applist = false; sm->menu_idx = MENU_APPS; sm->dirty = true; }
            break;
        }
        if (in == IN_SWIPE_FWD) { sm->menu_idx = wrap_i(sm->menu_idx + 1, 0, MENU__COUNT - 1); sm->dirty = true; }
        else if (in == IN_SWIPE_BACK) { sm->menu_idx = wrap_i(sm->menu_idx - 1, 0, MENU__COUNT - 1); sm->dirty = true; }
        else if (in == IN_TAP) menu_select(sm);
        else if (in == IN_DOUBLE) to_dash(sm);
        break;

    case ST_ADJUST:
        if (in == IN_SWIPE_FWD) adjust_step(sm, +1);
        else if (in == IN_SWIPE_BACK) adjust_step(sm, -1);
        else if (in == IN_TAP || in == IN_DOUBLE) adjust_save(sm);
        break;

    case ST_ALIGN:
        if (in == IN_SWIPE_FWD) align_step(sm, +1);
        else if (in == IN_SWIPE_BACK) align_step(sm, -1);
        else if (in == IN_TAP) { sm->align_field = (sm->align_field + 1) % ALIGN_FIELDS; sm->dirty = true; }
        else if (in == IN_DOUBLE) align_save(sm);
        break;

    case ST_SETUP:
        if (in == IN_DOUBLE) { OP(sm, setup, false); if (sm->setup_from_menu) go(sm, ST_MENU); else to_dash(sm); }
        break;

    case ST_INFO:
        if (in == IN_TAP && sm->ota_avail) { OP(sm, ota_start); sm->ota_pct = 0; go(sm, ST_OTA); }
        else if (in == IN_TAP || in == IN_DOUBLE) go(sm, ST_MENU);
        break;

    case ST_ERROR:
        if (in == IN_TAP || in == IN_DOUBLE) off(sm);
        else if (in == IN_LONG_START) start_listen(sm, false);
        break;

    case ST_OTA:
    case ST_BYE:
    default:
        break;
    }
}

void app_sm_tick(app_sm_t *sm, uint32_t now)
{
    sm->now = now;
    if (sm->toast[0] && now >= sm->toast_until) { sm->toast[0] = 0; sm->dirty = true; }
    uint32_t el = now - sm->t_enter, idle = now - sm->t_input;
    switch (sm->st) {
    case ST_BOOT:
        if (el >= T_BOOT) {
            const char *ssid = sm->ops.load_str ? sm->ops.load_str(sm->ops.ctx, AK_WIFI0_SSID, "") : "x";
            if (!ssid || !ssid[0]) { sm->setup_ready = false; sm->setup_from_menu = false; OP(sm, setup, true); go(sm, ST_SETUP); }   /* 첫 실행 */
            else to_dash(sm);
        }
        break;
    case ST_DASH:
        if (el >= T_DASH && idle >= T_DASH && !sm->overlay) off(sm);
        else if (now / 1000 != sm->last_sec) { sm->last_sec = now / 1000; sm->dirty = true; }  /* 시계 */
        break;
    case ST_NOTE:
    case ST_LISTEN:
        if (sm->mic_level || (now - sm->rec_start) % 250 < 20) sm->dirty = true;   /* 레벨·시간 표시 */
        if (now - sm->rec_start > T_LISTEN_MAX + 2000) { OP(sm, mic_stop); }       /* 안전장치 */
        break;
    case ST_CAPTURE:
        if (sm->have_photo && el >= T_CAPTURE) go(sm, ST_PHOTO_WAIT);
        else if (!sm->have_photo && el >= 8000) fail(sm, "카메라 응답 없음");
        break;
    case ST_PHOTO_WAIT:
        if (el >= T_PHOTO_WAIT) start_think(sm, false, "이게 뭐야?");
        else if (now / 1000 != sm->last_sec) { sm->last_sec = now / 1000; sm->dirty = true; }  /* 카운트다운 */
        break;
    case ST_THINK:
        sm->dirty = true;    /* 점 애니메이션 */
        if (el >= T_THINK_MAX) { cancel_all(sm); fail(sm, "응답 시간 초과"); }
        break;
    case ST_ANSWER:
        if (now >= sm->manual_until && sm->page + 1 < sm->pages && now - sm->page_shown_at >= T_PAGE) {
            sm->page++;
            sm->page_shown_at = now;
            sm->dirty = true;
        }
        if (sm->ans_done && idle >= T_ANSWER_IDLE) off(sm);
        else if (!sm->ans_done && el >= T_THINK_MAX) { cancel_all(sm); fail(sm, "응답 시간 초과"); }
        break;
    case ST_MENU: case ST_ADJUST: case ST_ALIGN: case ST_INFO:
        if (idle >= T_MENU_IDLE) {
            if (sm->st == ST_ALIGN) align_revert(sm);
            off(sm);
        }
        break;
    case ST_ERROR:
        if (el >= T_ERROR) off(sm);
        break;
    case ST_APP:
        if (!sm->app_dim && !sm->overlay && now - sm->app_active_at >= T_APP_IDLE
            && !(sm->ops.app_keep_awake && sm->ops.app_keep_awake(sm->ops.ctx))) {
            sm->app_dim = true;
            OP(sm, screen, false);
        }
        break;
    case ST_BYE:
        if (el >= T_BYE && !sm->powered_off) { sm->powered_off = true; OP(sm, power_off); }   /* 한 번만 */
        break;
    default:
        break;
    }
}

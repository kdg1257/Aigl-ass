/* AiGlass Hub — 페이지 모델 + 렌더러 (PROTOCOL.md §5, §6)
 *
 * 하드웨어·ESP-IDF 의존 없음(cJSON + hud_gfx만) → 호스트에서 테스트하고
 * Python 참조 시뮬레이터(sdk/python/aiglass/sim/page.py)와 픽셀 단위로 비교한다.
 * 이 파일의 규칙을 바꾸면 page.py 도 똑같이 바꾸고 sdk/tests/parity 를 돌릴 것.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "cJSON.h"
#include "hud_gfx.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SDK_MAX_EL        12
#define SDK_MAX_IMG       4
#define SDK_MAX_ITEMS     20
#define SDK_MAX_MENU      6
#define SDK_ID_LEN        16
#define SDK_TEXT_MAX      1000   /* 글자(코드포인트) */
#define SDK_PAGE_TEXT_MAX 2000
#define SDK_ITEM_MAX      40
#define SDK_MENU_LABEL_MAX 12
#define SDK_IMG_MAX_BYTES 1024
#define SDK_WRAP_MAX      128    /* 텍스트 요소 최대 줄 수 */

#define SDK_TEXT_PITCH    12     /* normal 줄 간격 */
#define SDK_LIST_PITCH    12
#define SDK_ICON_SIZE     12

typedef enum { SDK_EL_TEXT, SDK_EL_LIST, SDK_EL_IMAGE, SDK_EL_PROGRESS, SDK_EL_ICON } sdk_el_type_t;
typedef enum { SDK_FONT_NORMAL, SDK_FONT_LARGE } sdk_font_t;
typedef enum { SDK_AL_LEFT, SDK_AL_CENTER, SDK_AL_RIGHT } sdk_align_t;
typedef enum { SDK_VA_TOP, SDK_VA_MIDDLE, SDK_VA_BOTTOM } sdk_valign_t;

typedef struct {
    char    id[SDK_ID_LEN + 1];
    uint8_t type;
    int16_t x, y, w, h;
    uint8_t border, round, pad;
    bool    opaque, invert, hidden;
    /* text */
    char   *text;
    uint8_t font, align, valign;
    int16_t scroll;
    /* list */
    char   *items[SDK_MAX_ITEMS];
    uint8_t n_items;
    int16_t selected;
    int16_t list_top;            /* 런타임: 첫 보이는 줄 */
    /* image */
    uint8_t *img;
    uint16_t img_len;
    uint16_t iw, ih;
    bool     iw_set, ih_set;
    /* progress */
    uint8_t value;
    /* icon */
    uint8_t icon;
} sdk_el_t;

typedef struct {
    char id[SDK_ID_LEN + 1];
    char label[SDK_MENU_LABEL_MAX * 4 + 1];
} sdk_menu_item_t;

typedef struct {
    sdk_el_t el[SDK_MAX_EL];
    int      n;
    int      focus;              /* -1 = 없음 */
    bool     raw;
    sdk_menu_item_t menu[SDK_MAX_MENU];
    int      n_menu;
} sdk_page_t;

/* 오류: code 는 PROTOCOL.md §2.1 의 문자열, msg 는 사람이 읽는 설명 */
typedef struct { const char *code; char msg[96]; } sdk_err_t;

void sdk_page_init(sdk_page_t *p);
void sdk_page_free(sdk_page_t *p);

/* display.render / display.update / display.clear. 실패 시 페이지는 그대로(원자적) */
bool sdk_page_render_msg(sdk_page_t *p, const cJSON *msg, sdk_err_t *err);
bool sdk_page_update_msg(sdk_page_t *p, const cJSON *msg, sdk_err_t *err);
void sdk_page_clear(sdk_page_t *p);

/* 화면 그리기 (fb 를 지우고 전체를 다시 그림) */
void sdk_page_draw(const sdk_page_t *p, hud_fb_t *fb);

/* 입력 처리. 제스처 g: "tap" "double" "long_start" "long_end" "swipe_fwd" "swipe_back", pad 0..2 (스와이프는 -1)
 * 반환: 앱에 보낼 이벤트 JSON(호출자가 cJSON_Delete) 또는 NULL(보낼 것 없음).
 * *redraw = 화면이 바뀌었으면 true */
cJSON *sdk_page_input(sdk_page_t *p, const char *g, int pad, bool *redraw);

/* text 요소 i 의 줄 정보 (display 결과의 layout) */
void sdk_page_text_info(const sdk_page_t *p, int i, int *lines, int *visible, int *top);

/* 아이콘 이름 → 번호 (모르면 dot) */
int sdk_icon_index(const char *name);
const uint16_t *sdk_icon_rows(int idx);   /* 12행, 비트 11 = 왼쪽 */

/* 공용 그리기 도우미 (오버레이에서도 사용) */
void sdk_draw_text_clipped(hud_fb_t *fb, const hud_font_t *f, int x, int y, const char *s, size_t n);
int  sdk_fdiv(int a, int b);   /* 내림 나눗셈 (Python // 와 같음) */

#ifdef __cplusplus
}
#endif

/* parity 하네스: cases.json 의 각 케이스를 sdk_page.c 로 실행하고 결과·프레임버퍼를 출력.
 * 같은 출력을 Python(page.py)이 만들고 test_parity.py 가 비교한다. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sdk_page.h"

static char *slurp(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) { perror(path); exit(2); }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    char *b = malloc((size_t)n + 1);
    if (fread(b, 1, (size_t)n, f) != (size_t)n) exit(2);
    b[n] = 0; fclose(f);
    return b;
}

int main(int argc, char **argv)
{
    cJSON *root = cJSON_Parse(slurp(argc > 1 ? argv[1] : "cases.json"));
    if (!root) { fprintf(stderr, "bad json\n"); return 2; }
    const cJSON *c;
    cJSON_ArrayForEach(c, root) {
        printf("CASE %s\n", cJSON_GetObjectItem(c, "name")->valuestring);
        sdk_page_t p; sdk_page_init(&p);
        hud_fb_t fb;
        const cJSON *op;
        cJSON_ArrayForEach(op, cJSON_GetObjectItem(c, "ops")) {
            const char *t = cJSON_GetObjectItem(op, "t")->valuestring;
            sdk_err_t err = { 0 };
            if (!strcmp(t, "display.render")) printf("render %s\n", sdk_page_render_msg(&p, op, &err) ? "ok" : err.code);
            else if (!strcmp(t, "display.update")) printf("update %s\n", sdk_page_update_msg(&p, op, &err) ? "ok" : err.code);
            else if (!strcmp(t, "display.clear")) { sdk_page_clear(&p); printf("clear ok\n"); }
            else if (!strcmp(t, "input")) {
                const cJSON *pad = cJSON_GetObjectItem(op, "pad");
                bool redraw;
                cJSON *ev = sdk_page_input(&p, cJSON_GetObjectItem(op, "g")->valuestring, pad ? pad->valueint : 0, &redraw);
                char *s = ev ? cJSON_PrintUnformatted(ev) : NULL;
                printf("input %s %s\n", redraw ? "redraw" : "same", s ? s : "null");
                free(s); cJSON_Delete(ev);
            } else if (!strcmp(t, "frame")) {
                sdk_page_draw(&p, &fb);
                printf("fb ");
                for (int i = 0; i < HUD_FB_SIZE; i++) printf("%02x", fb.px[i]);
                printf("\n");
            }
        }
        sdk_page_free(&p);
    }
    cJSON_Delete(root);
    return 0;
}

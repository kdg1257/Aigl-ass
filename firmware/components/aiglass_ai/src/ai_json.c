#include "ai_json.h"
#include <stdlib.h>
#include <string.h>

static int alloc_tok(aj_tok_t *t, int *n, int max, aj_type_t type, int start, int parent)
{
    if (*n >= max) return -1;
    aj_tok_t *k = &t[*n];
    k->type = type; k->start = start; k->end = -1; k->size = 0; k->parent = parent;
    return (*n)++;
}

int aj_parse(const char *js, size_t len, aj_tok_t *t, int max)
{
    int n = 0, cur = -1;   /* cur = 열린 컨테이너 */
    bool expect_key = false;
    for (size_t i = 0; i < len; i++) {
        char c = js[i];
        switch (c) {
        case '{': case '[': {
            int k = alloc_tok(t, &n, max, c == '{' ? AJ_OBJ : AJ_ARR, (int)i, cur);
            if (k < 0) return -2;
            if (cur >= 0 && (t[cur].type == AJ_ARR || !expect_key)) t[cur].size += t[cur].type == AJ_ARR;
            cur = k;
            expect_key = (c == '{');
            break;
        }
        case '}': case ']': {
            if (cur < 0) return -1;
            if ((c == '}') != (t[cur].type == AJ_OBJ)) return -1;
            t[cur].end = (int)i + 1;
            cur = t[cur].parent;
            /* 값 끝 → 부모가 객체면 다음은 키 */
            expect_key = false;
            break;
        }
        case '"': {
            size_t s = ++i;
            for (; i < len && js[i] != '"'; i++)
                if (js[i] == '\\') { i++; if (i >= len) return -1; }
            if (i >= len) return -1;
            int k = alloc_tok(t, &n, max, AJ_STR, (int)s, cur);
            if (k < 0) return -2;
            t[k].end = (int)i;
            if (cur >= 0) {
                if (t[cur].type == AJ_OBJ) {
                    if (expect_key) { t[cur].size++; expect_key = false; }
                } else t[cur].size++;
            }
            break;
        }
        case ':':
            expect_key = false;
            break;
        case ',':
            if (cur >= 0 && t[cur].type == AJ_OBJ) expect_key = true;
            break;
        case ' ': case '\t': case '\r': case '\n':
            break;
        default: {   /* 숫자/true/false/null */
            size_t s = i;
            while (i < len && !strchr(",]} \t\r\n:", js[i])) i++;
            int k = alloc_tok(t, &n, max, AJ_PRIM, (int)s, cur);
            if (k < 0) return -2;
            t[k].end = (int)i;
            if (cur >= 0 && t[cur].type == AJ_ARR) t[cur].size++;
            i--;
        }
        }
    }
    if (cur >= 0) return -1;   /* 닫히지 않음 */
    return n;
}

/* 토큰 i와 그 하위 전체를 건너뛴 다음 인덱스 */
static int skip(const aj_tok_t *t, int n, int i)
{
    int j = i + 1;
    while (j < n && t[j].start < t[i].end && t[i].type <= AJ_ARR) j++;
    return j;
}

bool aj_eq(const char *js, const aj_tok_t *tok, const char *s)
{
    size_t l = strlen(s);
    return tok->type == AJ_STR && (size_t)(tok->end - tok->start) == l && memcmp(js + tok->start, s, l) == 0;
}

int aj_find(const char *js, const aj_tok_t *t, int n, int from, const char *path)
{
    int cur = from;
    char seg[48];
    while (*path && cur >= 0 && cur < n) {
        const char *dot = strchr(path, '.');
        size_t sl = dot ? (size_t)(dot - path) : strlen(path);
        if (sl >= sizeof seg) return -1;
        memcpy(seg, path, sl); seg[sl] = 0;
        path += sl + (dot ? 1 : 0);
        int next = -1;
        if (t[cur].type == AJ_OBJ) {
            int j = cur + 1;
            for (int k = 0; k < t[cur].size && j < n; k++) {
                int val = j + 1;
                if (aj_eq(js, &t[j], seg)) { next = val; break; }
                j = skip(t, n, val);
            }
        } else if (t[cur].type == AJ_ARR) {
            int idx = atoi(seg), j = cur + 1;
            for (int k = 0; k < t[cur].size && j < n; k++) {
                if (k == idx) { next = j; break; }
                j = skip(t, n, j);
            }
        }
        cur = next;
    }
    return cur;
}

static size_t put_utf8(char *o, size_t room, unsigned cp)
{
    char b[4]; size_t l;
    if (cp < 0x80) { b[0] = (char)cp; l = 1; }
    else if (cp < 0x800) { b[0] = (char)(0xC0 | cp >> 6); b[1] = (char)(0x80 | (cp & 63)); l = 2; }
    else if (cp < 0x10000) { b[0] = (char)(0xE0 | cp >> 12); b[1] = (char)(0x80 | ((cp >> 6) & 63)); b[2] = (char)(0x80 | (cp & 63)); l = 3; }
    else { b[0] = (char)(0xF0 | cp >> 18); b[1] = (char)(0x80 | ((cp >> 12) & 63)); b[2] = (char)(0x80 | ((cp >> 6) & 63)); b[3] = (char)(0x80 | (cp & 63)); l = 4; }
    if (l > room) return 0;
    memcpy(o, b, l);
    return l;
}

static int hex4(const char *s)
{
    int v = 0;
    for (int i = 0; i < 4; i++) {
        char c = s[i]; v <<= 4;
        if (c >= '0' && c <= '9') v |= c - '0';
        else if (c >= 'a' && c <= 'f') v |= c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') v |= c - 'A' + 10;
        else return -1;
    }
    return v;
}

size_t aj_str(const char *js, const aj_tok_t *tok, char *out, size_t outsz)
{
    if (!outsz) return 0;
    size_t o = 0, room = outsz - 1;
    for (int i = tok->start; i < tok->end && o < room; i++) {
        char c = js[i];
        if (c != '\\') { out[o++] = c; continue; }
        if (++i >= tok->end) break;
        unsigned cp = 0;
        switch (js[i]) {
        case 'n': cp = '\n'; break;
        case 't': cp = '\t'; break;
        case 'r': cp = '\r'; break;
        case 'b': cp = '\b'; break;
        case 'f': cp = '\f'; break;
        case 'u': {
            if (i + 4 >= tok->end) goto done;
            int h = hex4(js + i + 1);
            if (h < 0) break;
            i += 4; cp = (unsigned)h;
            if (cp >= 0xD800 && cp <= 0xDBFF && i + 6 < tok->end && js[i + 1] == '\\' && js[i + 2] == 'u') {
                int lo = hex4(js + i + 3);
                if (lo >= 0xDC00 && lo <= 0xDFFF) { cp = 0x10000 + ((cp - 0xD800) << 10) + ((unsigned)lo - 0xDC00); i += 6; }
            }
            size_t l = put_utf8(out + o, room - o, cp);
            if (!l) goto done;
            o += l;
            continue;
        }
        default: cp = (unsigned char)js[i];
        }
        out[o++] = (char)cp;
    }
done:
    /* 잘렸다면 UTF-8 중간에서 끊기지 않게 정리 */
    if (o == room && o > 0) {
        size_t p = o;
        while (p > 0 && ((unsigned char)out[p - 1] & 0xC0) == 0x80) p--;
        if (p > 0 && ((unsigned char)out[p - 1] & 0x80)) {
            unsigned char lead = (unsigned char)out[p - 1];
            size_t need = lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : 2;
            if (p - 1 + need > o) o = p - 1;
        }
    }
    out[o] = 0;
    return o;
}

bool aj_get_str(const char *js, size_t len, const char *path, char *out, size_t outsz)
{
    enum { MAXT = 128 };
    aj_tok_t *t = malloc(sizeof(aj_tok_t) * MAXT);
    if (!t) return false;
    bool ok = false;
    int n = aj_parse(js, len, t, MAXT);
    if (n > 0) {
        int i = aj_find(js, t, n, 0, path);
        if (i >= 0 && t[i].type == AJ_STR) { aj_str(js, &t[i], out, outsz); ok = true; }
        else if (i >= 0 && t[i].type == AJ_PRIM && outsz) {
            size_t l = (size_t)(t[i].end - t[i].start);
            if (l >= outsz) l = outsz - 1;
            memcpy(out, js + t[i].start, l); out[l] = 0; ok = true;
        }
    }
    free(t);
    return ok;
}

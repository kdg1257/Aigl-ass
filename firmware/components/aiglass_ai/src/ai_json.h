/* 최소 JSON 파서 (jsmn 방식 토큰화 + 점 경로 조회). SSE 이벤트·오류 본문 파싱용. 할당 없음. */
#pragma once
#include <stddef.h>
#include <stdbool.h>

typedef enum { AJ_UNDEF = 0, AJ_OBJ, AJ_ARR, AJ_STR, AJ_PRIM } aj_type_t;

typedef struct {
    aj_type_t type;
    int start, end;   /* 문자열은 따옴표 안쪽 */
    int size;         /* 객체: 키 개수, 배열: 원소 개수 */
    int parent;
} aj_tok_t;

/* 반환: 토큰 수, 오류 시 -1(형식) / -2(토큰 부족) */
int  aj_parse(const char *js, size_t len, aj_tok_t *t, int max);
/* path 예: "delta.text", "error.message", "content.0.text". 없으면 -1 */
int  aj_find(const char *js, const aj_tok_t *t, int n, int from, const char *path);
/* 문자열 토큰 → UTF-8 (이스케이프·\uXXXX·서로게이트 처리). out 크기 넘으면 잘림. 반환 길이 */
size_t aj_str(const char *js, const aj_tok_t *tok, char *out, size_t outsz);
bool aj_eq(const char *js, const aj_tok_t *tok, const char *s);
/* 편의: path의 문자열을 out에. 없으면 false */
bool aj_get_str(const char *js, size_t len, const char *path, char *out, size_t outsz);

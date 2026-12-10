/* 아주 작은 테스트 하네스 */
#pragma once
#include <stdio.h>
#include <string.h>
static int tt_fail, tt_count;
#define CHECK(c) do { tt_count++; if (!(c)) { tt_fail++; printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)
#define CHECK_STR(a, b) do { tt_count++; const char *_a = (a), *_b = (b); if (!_a || strcmp(_a, _b)) { tt_fail++; printf("  FAIL %s:%d: \"%s\" != \"%s\"\n", __FILE__, __LINE__, _a ? _a : "(null)", _b); } } while (0)
#define RUN(fn) do { printf("- %s\n", #fn); fn(); } while (0)
#define TT_END() (printf("%d checks, %d failed\n", tt_count, tt_fail), tt_fail ? 1 : 0)

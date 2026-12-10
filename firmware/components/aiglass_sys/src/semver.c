#include <stdlib.h>
#include "semver.h"

static const char *part(const char *s, long *v)
{
    *v = 0;
    if (!s || !*s || *s == '-' || *s == '+') return s;
    char *end;
    *v = strtol(s, &end, 10);
    if (*end == '.') end++;
    return end;
}

int semver_cmp(const char *a, const char *b)
{
    if (a && (*a == 'v' || *a == 'V')) a++;
    if (b && (*b == 'v' || *b == 'V')) b++;
    for (int i = 0; i < 3; i++) {
        long x, y;
        a = part(a, &x);
        b = part(b, &y);
        if (x != y) return x < y ? -1 : 1;
    }
    return 0;
}

#pragma once
/* compare "1.2.3" style versions (missing parts = 0, suffix after '-' ignored). <0, 0, >0 */
int semver_cmp(const char *a, const char *b);

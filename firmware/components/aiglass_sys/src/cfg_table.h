/* Config key table + validation (pure C, host-testable). */
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum { CFG_T_STR, CFG_T_INT } cfg_type_t;

typedef struct {
    const char *key;
    cfg_type_t type;
    const char *def_str;
    int32_t def_int, min, max;
    bool secret;
    uint16_t max_len;      /* strings: max bytes (excl. NUL) */
} cfg_def_t;

const cfg_def_t *cfg_table_find(const char *key);
const cfg_def_t *cfg_table_at(int i);       /* NULL past the end */
int32_t cfg_table_clamp(const cfg_def_t *d, int32_t v);
/* returns false if the value is not allowed (enum strings, length) */
bool cfg_table_valid_str(const cfg_def_t *d, const char *v);

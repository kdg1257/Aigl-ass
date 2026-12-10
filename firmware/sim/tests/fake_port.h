#pragma once
#include <stddef.h>
#include <stdint.h>
typedef struct {
    int status; const char *resp; size_t resp_len; size_t chunk;
    int calls; char url[256]; char *body; size_t body_len; char hdr_dump[1024];
    size_t played_samples; uint32_t played_rate;
} fake_http_t;
extern fake_http_t g_fake;
void fake_cfg_set(const char *k, const char *v);
void fake_cfg_clear(void);

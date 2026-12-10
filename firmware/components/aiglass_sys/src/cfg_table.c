#include <string.h>
#include "cfg_table.h"

#define S(k, d, len) {k, CFG_T_STR, d, 0, 0, 0, false, len}
#define SECRET(k, len) {k, CFG_T_STR, "", 0, 0, 0, true, len}
#define I(k, d, lo, hi) {k, CFG_T_INT, NULL, d, lo, hi, false, 0}

static const cfg_def_t T[] = {
    S("wifi.0.ssid", "", 32), SECRET("wifi.0.pass", 64),
    S("wifi.1.ssid", "", 32), SECRET("wifi.1.pass", 64),
    S("wifi.2.ssid", "", 32), SECRET("wifi.2.pass", 64),
    S("wifi.3.ssid", "", 32), SECRET("wifi.3.pass", 64),
    S("wifi.4.ssid", "", 32), SECRET("wifi.4.pass", 64),
    SECRET("ai.key", 256),
    S("ai.model", "claude-opus-5-5", 64),
    S("ai.effort", "low", 16),
    S("ai.lang", "ko", 8),
    S("ai.sys", "", 1500),
    S("stt.provider", "openai", 16),
    SECRET("stt.key", 256),
    S("tts.provider", "none", 16),
    SECRET("tts.key", 256),
    S("disp.mode", "binocular", 16),
    I("disp.bright", 128, 0, 200),
    I("disp.L.mirror", 1, 0, 1), I("disp.L.rot", 0, 0, 180), I("disp.L.dx", 0, -8, 8), I("disp.L.dy", 0, -8, 8),
    I("disp.R.mirror", 0, 0, 1), I("disp.R.rot", 0, 0, 180), I("disp.R.dx", 0, -8, 8), I("disp.R.dy", 0, -8, 8),
    I("aud.vol", 50, 0, 80),
    I("pwr.autooff", 30, 0, 600),       /* minutes, 0 = never */
    I("cam.keep", 0, 0, 1),
    S("sys.tz", "KST-9", 48),
    S("ota.url", "", 200),
    I("sys.setup", 0, 0, 1),
    SECRET("sdk.tok.0", 128), SECRET("sdk.tok.1", 128), SECRET("sdk.tok.2", 128), SECRET("sdk.tok.3", 128),
};

const cfg_def_t *cfg_table_find(const char *key)
{
    if (!key) return NULL;
    for (size_t i = 0; i < sizeof(T) / sizeof(T[0]); i++) {
        if (!strcmp(T[i].key, key)) return &T[i];
    }
    return NULL;
}

const cfg_def_t *cfg_table_at(int i)
{
    return (i >= 0 && (size_t)i < sizeof(T) / sizeof(T[0])) ? &T[i] : NULL;
}

int32_t cfg_table_clamp(const cfg_def_t *d, int32_t v)
{
    if (!d || d->type != CFG_T_INT) return v;
    size_t kl = strlen(d->key);
    if (kl > 4 && !strcmp(d->key + kl - 4, ".rot")) {
        return v >= 90 ? 180 : 0;              /* only 0 / 180 */
    }
    if (v < d->min) return d->min;
    if (v > d->max) return d->max;
    return v;
}

static bool one_of(const char *v, const char *const *opts)
{
    for (; *opts; opts++) if (!strcmp(v, *opts)) return true;
    return false;
}

bool cfg_table_valid_str(const cfg_def_t *d, const char *v)
{
    if (!d || d->type != CFG_T_STR || !v) return false;
    if (strlen(v) > d->max_len) return false;
    static const char *const modes[] = {"binocular", "left", "right", NULL};
    static const char *const efforts[] = {"low", "medium", "high", "xhigh", "max", NULL};
    static const char *const stt[] = {"openai", "google", NULL};
    static const char *const tts[] = {"none", "openai", "google", NULL};
    if (!strcmp(d->key, "disp.mode")) return one_of(v, modes);
    if (!strcmp(d->key, "ai.effort")) return one_of(v, efforts);
    if (!strcmp(d->key, "stt.provider")) return one_of(v, stt);
    if (!strcmp(d->key, "tts.provider")) return one_of(v, tts);
    if (strstr(d->key, ".pass")) {
        size_t n = strlen(v);
        return n == 0 || (n >= 8 && n <= 63) || n == 64;   /* open / WPA passphrase / PSK hex */
    }
    return true;
}

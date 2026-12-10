/* pthread 기반 앱 포트 */
#include "app_port.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <errno.h>
#include <unistd.h>

struct app_queue {
    pthread_mutex_t mu; pthread_cond_t cv;
    size_t isz; int depth, head, count;
    uint8_t *buf;
};

app_queue_t *app_queue_new(size_t isz, int depth)
{
    app_queue_t *q = calloc(1, sizeof *q);
    pthread_mutex_init(&q->mu, NULL); pthread_cond_init(&q->cv, NULL);
    q->isz = isz; q->depth = depth; q->buf = malloc(isz * (size_t)depth);
    return q;
}

static void deadline(struct timespec *ts, uint32_t ms)
{
    clock_gettime(CLOCK_REALTIME, ts);
    ts->tv_sec += ms / 1000; ts->tv_nsec += (long)(ms % 1000) * 1000000L;
    if (ts->tv_nsec >= 1000000000L) { ts->tv_sec++; ts->tv_nsec -= 1000000000L; }
}

bool app_queue_put(app_queue_t *q, const void *item, uint32_t ms)
{
    struct timespec ts; deadline(&ts, ms);
    pthread_mutex_lock(&q->mu);
    while (q->count == q->depth) {
        if (ms == 0 || pthread_cond_timedwait(&q->cv, &q->mu, &ts) == ETIMEDOUT) { pthread_mutex_unlock(&q->mu); return false; }
    }
    memcpy(q->buf + (size_t)((q->head + q->count) % q->depth) * q->isz, item, q->isz);
    q->count++;
    pthread_cond_broadcast(&q->cv);
    pthread_mutex_unlock(&q->mu);
    return true;
}

bool app_queue_get(app_queue_t *q, void *item, uint32_t ms)
{
    struct timespec ts; deadline(&ts, ms == 0xFFFFFFFFu ? 3600000u : ms);
    pthread_mutex_lock(&q->mu);
    while (q->count == 0) {
        if (ms == 0) { pthread_mutex_unlock(&q->mu); return false; }
        if (pthread_cond_timedwait(&q->cv, &q->mu, &ts) == ETIMEDOUT) {
            if (ms == 0xFFFFFFFFu) { deadline(&ts, 3600000u); continue; }
            pthread_mutex_unlock(&q->mu); return false;
        }
    }
    memcpy(item, q->buf + (size_t)q->head * q->isz, q->isz);
    q->head = (q->head + 1) % q->depth; q->count--;
    pthread_cond_broadcast(&q->cv);
    pthread_mutex_unlock(&q->mu);
    return true;
}

typedef struct { void (*fn)(void *); void *arg; } tramp_t;
static void *tramp(void *p) { tramp_t t = *(tramp_t *)p; free(p); t.fn(t.arg); return NULL; }

void app_task(const char *name, void (*fn)(void *), void *arg, uint32_t stack, int prio, bool psram)
{
    (void)name; (void)stack; (void)prio; (void)psram;
    pthread_t th;
    tramp_t *t = malloc(sizeof *t); t->fn = fn; t->arg = arg;
    pthread_create(&th, NULL, tramp, t);
    pthread_detach(th);
}

uint32_t app_now_ms(void) { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return (uint32_t)(ts.tv_sec * 1000 + ts.tv_nsec / 1000000); }
void app_sleep_ms(uint32_t ms) { usleep(ms * 1000); }

time_t app_wall_time(void)
{
    const char *f = getenv("AIGLASS_SIM_TIME");     /* 예: "2026-12-10 09:41" (스크린샷용 고정 시각) */
    if (f) {
        struct tm tm = {0};
        if (sscanf(f, "%d-%d-%d %d:%d", &tm.tm_year, &tm.tm_mon, &tm.tm_mday, &tm.tm_hour, &tm.tm_min) == 5) {
            tm.tm_year -= 1900; tm.tm_mon -= 1; tm.tm_isdst = -1;
            return mktime(&tm);
        }
    }
    return time(NULL);
}

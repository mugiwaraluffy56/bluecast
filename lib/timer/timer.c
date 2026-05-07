#include "bluecast/log.h"
#include "bluecast/types.h"

#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <time.h>
#include <unistd.h>

#define MAX_TIMERS 64

typedef void (*timer_cb_t)(void *userdata);

typedef struct {
    timer_cb_t   cb;
    void        *userdata;
    uint64_t     fire_at_ns;
    uint64_t     interval_ns;
    bool         repeat;
    bool         active;
    int          id;
} timer_entry_t;

static struct {
    timer_entry_t timers[MAX_TIMERS];
    pthread_t     thread;
    pthread_mutex_t mu;
    pthread_cond_t  cond;
    bool            running;
    int             next_id;
} g_timers;

static uint64_t now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

static void *timer_thread(void *arg) {
    (void)arg;
    while (g_timers.running) {
        pthread_mutex_lock(&g_timers.mu);

        uint64_t now  = now_ns();
        uint64_t next = UINT64_MAX;

        for (int i = 0; i < MAX_TIMERS; i++) {
            timer_entry_t *t = &g_timers.timers[i];
            if (!t->active) continue;

            if (now >= t->fire_at_ns) {
                timer_cb_t cb   = t->cb;
                void      *data = t->userdata;

                if (t->repeat) {
                    t->fire_at_ns += t->interval_ns;
                    if (t->fire_at_ns < next) next = t->fire_at_ns;
                } else {
                    t->active = false;
                }

                pthread_mutex_unlock(&g_timers.mu);
                cb(data);
                pthread_mutex_lock(&g_timers.mu);
            } else {
                if (t->fire_at_ns < next) next = t->fire_at_ns;
            }
        }

        if (next == UINT64_MAX) {
            pthread_cond_wait(&g_timers.cond, &g_timers.mu);
        } else {
            struct timespec abs;
            abs.tv_sec  = (time_t)(next / 1000000000ULL);
            abs.tv_nsec = (long)(next % 1000000000ULL);
            pthread_cond_timedwait(&g_timers.cond, &g_timers.mu, &abs);
        }
        pthread_mutex_unlock(&g_timers.mu);
    }
    return NULL;
}

bc_err_t timer_subsystem_init(void) {
    memset(&g_timers, 0, sizeof(g_timers));
    pthread_mutex_init(&g_timers.mu, NULL);
    pthread_cond_init(&g_timers.cond, NULL);
    g_timers.running  = true;
    g_timers.next_id  = 1;
    pthread_create(&g_timers.thread, NULL, timer_thread, NULL);
    LOG_DEBUG("timer subsystem initialized");
    return BC_OK;
}

void timer_subsystem_deinit(void) {
    pthread_mutex_lock(&g_timers.mu);
    g_timers.running = false;
    pthread_cond_signal(&g_timers.cond);
    pthread_mutex_unlock(&g_timers.mu);
    pthread_join(g_timers.thread, NULL);
    pthread_mutex_destroy(&g_timers.mu);
    pthread_cond_destroy(&g_timers.cond);
}

int timer_add(uint64_t delay_ms, bool repeat, timer_cb_t cb, void *userdata) {
    pthread_mutex_lock(&g_timers.mu);

    for (int i = 0; i < MAX_TIMERS; i++) {
        if (!g_timers.timers[i].active) {
            timer_entry_t *t = &g_timers.timers[i];
            t->cb          = cb;
            t->userdata    = userdata;
            t->interval_ns = delay_ms * 1000000ULL;
            t->fire_at_ns  = now_ns() + t->interval_ns;
            t->repeat      = repeat;
            t->active      = true;
            t->id          = g_timers.next_id++;

            pthread_cond_signal(&g_timers.cond);
            pthread_mutex_unlock(&g_timers.mu);
            return t->id;
        }
    }

    pthread_mutex_unlock(&g_timers.mu);
    LOG_WARN("timer slots exhausted");
    return -1;
}

void timer_cancel(int id) {
    pthread_mutex_lock(&g_timers.mu);
    for (int i = 0; i < MAX_TIMERS; i++) {
        if (g_timers.timers[i].id == id) {
            g_timers.timers[i].active = false;
            break;
        }
    }
    pthread_mutex_unlock(&g_timers.mu);
}

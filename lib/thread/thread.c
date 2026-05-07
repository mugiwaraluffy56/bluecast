#include "bluecast/log.h"
#include "bluecast/types.h"

#include <pthread.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>

typedef struct {
    pthread_t   tid;
    char        name[32];
    void       *(*fn)(void *);
    void       *arg;
    bool        running;
} bc_thread_t;

bc_thread_t *bc_thread_create(const char *name, void *(*fn)(void *), void *arg) {
    bc_thread_t *t = calloc(1, sizeof(*t));
    if (!t) return NULL;

    strncpy(t->name, name, sizeof(t->name) - 1);
    t->fn  = fn;
    t->arg = arg;

    if (pthread_create(&t->tid, NULL, fn, arg) != 0) {
        LOG_ERROR("failed to create thread: %s", name);
        free(t);
        return NULL;
    }

#ifdef __linux__
    pthread_setname_np(t->tid, name);
#elif defined(__APPLE__)
    /* macOS: setname only works from within the thread */
#endif

    t->running = true;
    LOG_DEBUG("thread started: %s", name);
    return t;
}

void bc_thread_join(bc_thread_t *t) {
    if (!t) return;
    pthread_join(t->tid, NULL);
    t->running = false;
    LOG_DEBUG("thread joined: %s", t->name);
    free(t);
}

void bc_thread_detach(bc_thread_t *t) {
    if (!t) return;
    pthread_detach(t->tid);
    free(t);
}

typedef struct {
    pthread_mutex_t mu;
    pthread_cond_t  cond;
} bc_event_t;

bc_event_t *bc_event_create(void) {
    bc_event_t *e = calloc(1, sizeof(*e));
    if (!e) return NULL;
    pthread_mutex_init(&e->mu, NULL);
    pthread_cond_init(&e->cond, NULL);
    return e;
}

void bc_event_destroy(bc_event_t *e) {
    pthread_mutex_destroy(&e->mu);
    pthread_cond_destroy(&e->cond);
    free(e);
}

void bc_event_signal(bc_event_t *e) {
    pthread_mutex_lock(&e->mu);
    pthread_cond_signal(&e->cond);
    pthread_mutex_unlock(&e->mu);
}

void bc_event_broadcast(bc_event_t *e) {
    pthread_mutex_lock(&e->mu);
    pthread_cond_broadcast(&e->cond);
    pthread_mutex_unlock(&e->mu);
}

void bc_event_wait(bc_event_t *e) {
    pthread_mutex_lock(&e->mu);
    pthread_cond_wait(&e->cond, &e->mu);
    pthread_mutex_unlock(&e->mu);
}

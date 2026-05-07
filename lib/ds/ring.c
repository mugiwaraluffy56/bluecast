#include "bluecast/ring.h"

#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <assert.h>

struct ring_buf {
    uint8_t         *data;
    size_t           cap;
    size_t           read_pos;
    size_t           write_pos;
    size_t           len;
    pthread_mutex_t  mu;
};

ring_buf_t *ring_buf_create(size_t capacity) {
    ring_buf_t *r = calloc(1, sizeof(*r));
    if (!r) return NULL;

    /* Power-of-2 capacity for cheap modulo */
    size_t cap = 1;
    while (cap < capacity) cap <<= 1;

    r->data = malloc(cap);
    if (!r->data) {
        free(r);
        return NULL;
    }
    r->cap = cap;
    pthread_mutex_init(&r->mu, NULL);
    return r;
}

void ring_buf_destroy(ring_buf_t *r) {
    if (!r) return;
    pthread_mutex_destroy(&r->mu);
    free(r->data);
    free(r);
}

void ring_buf_reset(ring_buf_t *r) {
    pthread_mutex_lock(&r->mu);
    r->read_pos = r->write_pos = r->len = 0;
    pthread_mutex_unlock(&r->mu);
}

size_t ring_buf_write(ring_buf_t *r, const void *data, size_t len) {
    pthread_mutex_lock(&r->mu);
    size_t avail = r->cap - r->len;
    if (len > avail) len = avail;

    size_t first = r->cap - r->write_pos;
    if (first >= len) {
        memcpy(r->data + r->write_pos, data, len);
    } else {
        memcpy(r->data + r->write_pos, data, first);
        memcpy(r->data, (const uint8_t *)data + first, len - first);
    }
    r->write_pos = (r->write_pos + len) & (r->cap - 1);
    r->len += len;
    pthread_mutex_unlock(&r->mu);
    return len;
}

size_t ring_buf_read(ring_buf_t *r, void *data, size_t len) {
    pthread_mutex_lock(&r->mu);
    if (len > r->len) len = r->len;

    size_t first = r->cap - r->read_pos;
    if (first >= len) {
        memcpy(data, r->data + r->read_pos, len);
    } else {
        memcpy(data, r->data + r->read_pos, first);
        memcpy((uint8_t *)data + first, r->data, len - first);
    }
    r->read_pos = (r->read_pos + len) & (r->cap - 1);
    r->len -= len;
    pthread_mutex_unlock(&r->mu);
    return len;
}

size_t ring_buf_peek(const ring_buf_t *r, void *data, size_t len) {
    pthread_mutex_lock((pthread_mutex_t *)&r->mu);
    if (len > r->len) len = r->len;
    size_t first = r->cap - r->read_pos;
    if (first >= len) {
        memcpy(data, r->data + r->read_pos, len);
    } else {
        memcpy(data, r->data + r->read_pos, first);
        memcpy((uint8_t *)data + first, r->data, len - first);
    }
    pthread_mutex_unlock((pthread_mutex_t *)&r->mu);
    return len;
}

size_t ring_buf_discard(ring_buf_t *r, size_t len) {
    pthread_mutex_lock(&r->mu);
    if (len > r->len) len = r->len;
    r->read_pos = (r->read_pos + len) & (r->cap - 1);
    r->len -= len;
    pthread_mutex_unlock(&r->mu);
    return len;
}

size_t ring_buf_readable(const ring_buf_t *r) { return r->len; }
size_t ring_buf_writable(const ring_buf_t *r) { return r->cap - r->len; }
size_t ring_buf_capacity(const ring_buf_t *r) { return r->cap; }
bool   ring_buf_is_empty(const ring_buf_t *r) { return r->len == 0; }
bool   ring_buf_is_full(const ring_buf_t *r)  { return r->len == r->cap; }

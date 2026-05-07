#pragma once

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

typedef struct ring_buf ring_buf_t;

ring_buf_t *ring_buf_create(size_t capacity);
void        ring_buf_destroy(ring_buf_t *r);
void        ring_buf_reset(ring_buf_t *r);

size_t ring_buf_write(ring_buf_t *r, const void *data, size_t len);
size_t ring_buf_read(ring_buf_t *r, void *data, size_t len);
size_t ring_buf_peek(const ring_buf_t *r, void *data, size_t len);
size_t ring_buf_discard(ring_buf_t *r, size_t len);

size_t ring_buf_readable(const ring_buf_t *r);
size_t ring_buf_writable(const ring_buf_t *r);
size_t ring_buf_capacity(const ring_buf_t *r);
bool   ring_buf_is_empty(const ring_buf_t *r);
bool   ring_buf_is_full(const ring_buf_t *r);

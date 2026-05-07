#include "bluecast/log.h"

#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <stdint.h>
#include <assert.h>

/* Fixed-size block memory pool — O(1) alloc/free, no fragmentation */

typedef struct pool_block {
    struct pool_block *next;
} pool_block_t;

typedef struct {
    void           *arena;
    pool_block_t   *free_list;
    size_t          block_size;
    size_t          capacity;
    size_t          used;
    pthread_mutex_t mu;
} mem_pool_t;

mem_pool_t *pool_create(size_t block_size, size_t capacity) {
    /* Align block size to pointer width */
    if (block_size < sizeof(pool_block_t))
        block_size = sizeof(pool_block_t);
    block_size = (block_size + sizeof(void *) - 1) & ~(sizeof(void *) - 1);

    mem_pool_t *p = calloc(1, sizeof(*p));
    if (!p) return NULL;

    p->arena = calloc(capacity, block_size);
    if (!p->arena) { free(p); return NULL; }

    p->block_size = block_size;
    p->capacity   = capacity;
    pthread_mutex_init(&p->mu, NULL);

    /* Build free list */
    uint8_t *ptr = p->arena;
    for (size_t i = 0; i < capacity; i++) {
        pool_block_t *b = (pool_block_t *)ptr;
        b->next         = p->free_list;
        p->free_list    = b;
        ptr            += block_size;
    }

    LOG_DEBUG("pool created: %zu blocks × %zu bytes", capacity, block_size);
    return p;
}

void pool_destroy(mem_pool_t *p) {
    if (!p) return;
    pthread_mutex_destroy(&p->mu);
    free(p->arena);
    free(p);
}

void *pool_alloc(mem_pool_t *p) {
    pthread_mutex_lock(&p->mu);
    if (!p->free_list) {
        pthread_mutex_unlock(&p->mu);
        LOG_WARN("pool exhausted (%zu/%zu)", p->used, p->capacity);
        return NULL;
    }
    pool_block_t *b = p->free_list;
    p->free_list    = b->next;
    p->used++;
    pthread_mutex_unlock(&p->mu);
    return (void *)b;
}

void pool_free(mem_pool_t *p, void *ptr) {
    if (!ptr) return;
    pthread_mutex_lock(&p->mu);
    pool_block_t *b = ptr;
    b->next         = p->free_list;
    p->free_list    = b;
    p->used--;
    pthread_mutex_unlock(&p->mu);
}

size_t pool_used(const mem_pool_t *p)      { return p->used; }
size_t pool_capacity(const mem_pool_t *p)  { return p->capacity; }
size_t pool_available(const mem_pool_t *p) { return p->capacity - p->used; }

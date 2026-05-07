#include "bluecast/types.h"
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>

/* Open-addressing hash table with FNV-1a */

#define HASH_LOAD_MAX 0.7

typedef struct {
    char    *key;
    void    *val;
    bool     used;
} hash_slot_t;

typedef struct {
    hash_slot_t *slots;
    size_t       cap;
    size_t       len;
} hash_t;

static uint32_t fnv1a(const char *s) {
    uint32_t h = 2166136261u;
    while (*s) {
        h ^= (uint8_t)*s++;
        h *= 16777619u;
    }
    return h;
}

hash_t *hash_create(size_t initial_cap) {
    hash_t *h = calloc(1, sizeof(*h));
    if (!h) return NULL;
    h->cap   = initial_cap ? initial_cap : 16;
    h->slots = calloc(h->cap, sizeof(hash_slot_t));
    if (!h->slots) { free(h); return NULL; }
    return h;
}

void hash_destroy(hash_t *h) {
    if (!h) return;
    for (size_t i = 0; i < h->cap; i++)
        if (h->slots[i].used) free(h->slots[i].key);
    free(h->slots);
    free(h);
}

static bc_err_t hash_insert_internal(hash_slot_t *slots, size_t cap,
                                     const char *key, void *val) {
    uint32_t idx = fnv1a(key) % (uint32_t)cap;
    for (size_t i = 0; i < cap; i++) {
        size_t j = (idx + i) % cap;
        if (!slots[j].used) {
            slots[j].key  = strdup(key);
            slots[j].val  = val;
            slots[j].used = true;
            return BC_OK;
        }
        if (strcmp(slots[j].key, key) == 0) {
            slots[j].val = val;
            return BC_OK;
        }
    }
    return BC_ERR_NOMEM;
}

static bc_err_t hash_grow(hash_t *h) {
    size_t new_cap = h->cap * 2;
    hash_slot_t *new_slots = calloc(new_cap, sizeof(hash_slot_t));
    if (!new_slots) return BC_ERR_NOMEM;

    for (size_t i = 0; i < h->cap; i++) {
        if (h->slots[i].used)
            hash_insert_internal(new_slots, new_cap,
                                 h->slots[i].key, h->slots[i].val);
    }
    for (size_t i = 0; i < h->cap; i++)
        if (h->slots[i].used) free(h->slots[i].key);
    free(h->slots);
    h->slots = new_slots;
    h->cap   = new_cap;
    return BC_OK;
}

bc_err_t hash_set(hash_t *h, const char *key, void *val) {
    if ((double)h->len / h->cap > HASH_LOAD_MAX) {
        bc_err_t err = hash_grow(h);
        if (err != BC_OK) return err;
    }
    bc_err_t err = hash_insert_internal(h->slots, h->cap, key, val);
    if (err == BC_OK) h->len++;
    return err;
}

void *hash_get(const hash_t *h, const char *key) {
    uint32_t idx = fnv1a(key) % (uint32_t)h->cap;
    for (size_t i = 0; i < h->cap; i++) {
        size_t j = (idx + i) % h->cap;
        if (!h->slots[j].used) return NULL;
        if (strcmp(h->slots[j].key, key) == 0) return h->slots[j].val;
    }
    return NULL;
}

bool hash_del(hash_t *h, const char *key) {
    uint32_t idx = fnv1a(key) % (uint32_t)h->cap;
    for (size_t i = 0; i < h->cap; i++) {
        size_t j = (idx + i) % h->cap;
        if (!h->slots[j].used) return false;
        if (strcmp(h->slots[j].key, key) == 0) {
            free(h->slots[j].key);
            h->slots[j].used = false;
            h->len--;
            return true;
        }
    }
    return false;
}

size_t hash_len(const hash_t *h) { return h->len; }

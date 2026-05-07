#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <stddef.h>

/* Intrusive doubly-linked list */

typedef struct list_node {
    struct list_node *prev;
    struct list_node *next;
} list_node_t;

typedef struct {
    list_node_t head;
    size_t      len;
} list_t;

void list_init(list_t *l) {
    l->head.prev = &l->head;
    l->head.next = &l->head;
    l->len = 0;
}

void list_push_back(list_t *l, list_node_t *n) {
    n->prev        = l->head.prev;
    n->next        = &l->head;
    n->prev->next  = n;
    l->head.prev   = n;
    l->len++;
}

void list_push_front(list_t *l, list_node_t *n) {
    n->next        = l->head.next;
    n->prev        = &l->head;
    n->next->prev  = n;
    l->head.next   = n;
    l->len++;
}

void list_remove(list_t *l, list_node_t *n) {
    n->prev->next = n->next;
    n->next->prev = n->prev;
    n->prev = n->next = NULL;
    l->len--;
}

list_node_t *list_pop_front(list_t *l) {
    if (l->len == 0) return NULL;
    list_node_t *n = l->head.next;
    list_remove(l, n);
    return n;
}

list_node_t *list_pop_back(list_t *l) {
    if (l->len == 0) return NULL;
    list_node_t *n = l->head.prev;
    list_remove(l, n);
    return n;
}

int list_empty(const list_t *l) { return l->len == 0; }
size_t list_len(const list_t *l) { return l->len; }

#define list_entry(ptr, type, member) \
    ((type *)((char *)(ptr) - offsetof(type, member)))

#define list_foreach(l, pos) \
    for (list_node_t *pos = (l)->head.next; pos != &(l)->head; pos = pos->next)

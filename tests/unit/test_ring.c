#include "bluecast/ring.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>

static void test_basic_write_read(void) {
    ring_buf_t *r = ring_buf_create(64);
    assert(r);

    const char *msg = "hello";
    size_t n = ring_buf_write(r, msg, 5);
    assert(n == 5);
    assert(ring_buf_readable(r) == 5);

    char out[8] = {0};
    n = ring_buf_read(r, out, 5);
    assert(n == 5);
    assert(memcmp(out, msg, 5) == 0);
    assert(ring_buf_is_empty(r));

    ring_buf_destroy(r);
}

static void test_wraparound(void) {
    ring_buf_t *r = ring_buf_create(8);
    assert(r);

    uint8_t data[6] = {1, 2, 3, 4, 5, 6};
    ring_buf_write(r, data, 6);

    uint8_t drain[4];
    ring_buf_read(r, drain, 4);

    uint8_t more[6] = {7, 8, 9, 10, 11, 12};
    size_t written = ring_buf_write(r, more, 6);
    /* only 6 bytes free in 8-cap buf after 2 remaining */
    assert(written == 6);

    ring_buf_destroy(r);
}

static void test_full_behavior(void) {
    ring_buf_t *r = ring_buf_create(4);
    assert(r);
    assert(ring_buf_capacity(r) == 4);

    uint8_t fill[4] = {0xAA, 0xBB, 0xCC, 0xDD};
    size_t n = ring_buf_write(r, fill, 4);
    assert(n == 4);
    assert(ring_buf_is_full(r));

    /* write to full ring drops data */
    uint8_t extra[1] = {0xFF};
    n = ring_buf_write(r, extra, 1);
    assert(n == 0);

    ring_buf_destroy(r);
}

static void test_peek_no_consume(void) {
    ring_buf_t *r = ring_buf_create(16);
    uint8_t data[4] = {1, 2, 3, 4};
    ring_buf_write(r, data, 4);

    uint8_t out[4];
    ring_buf_peek(r, out, 4);
    assert(ring_buf_readable(r) == 4);
    assert(memcmp(out, data, 4) == 0);

    ring_buf_destroy(r);
}

static void test_discard(void) {
    ring_buf_t *r = ring_buf_create(16);
    uint8_t data[8] = {0, 1, 2, 3, 4, 5, 6, 7};
    ring_buf_write(r, data, 8);
    ring_buf_discard(r, 4);
    assert(ring_buf_readable(r) == 4);

    uint8_t out[4];
    ring_buf_read(r, out, 4);
    assert(out[0] == 4);

    ring_buf_destroy(r);
}

int main(void) {
    test_basic_write_read();
    test_wraparound();
    test_full_behavior();
    test_peek_no_consume();
    test_discard();
    printf("all ring_buf tests passed\n");
    return 0;
}

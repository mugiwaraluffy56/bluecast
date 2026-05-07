#include "bluecast/ring.h"
#include "bluecast/log.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <pthread.h>

#define BUF_SIZE    (1 << 20) /* 1MB */
#define CHUNK_SIZE  4096
#define ITERATIONS  100000

static uint64_t now_us(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000ULL + ts.tv_nsec / 1000ULL;
}

static void bench_sequential(void) {
    ring_buf_t *r = ring_buf_create(BUF_SIZE);
    uint8_t *write_buf = malloc(CHUNK_SIZE);
    uint8_t *read_buf  = malloc(CHUNK_SIZE);
    memset(write_buf, 0xAB, CHUNK_SIZE);

    uint64_t start = now_us();
    for (int i = 0; i < ITERATIONS; i++) {
        ring_buf_write(r, write_buf, CHUNK_SIZE);
        ring_buf_read(r,  read_buf,  CHUNK_SIZE);
    }
    uint64_t elapsed = now_us() - start;

    double gb = (double)(CHUNK_SIZE * ITERATIONS * 2) / 1e9;
    double sec = (double)elapsed / 1e6;
    printf("sequential  %8.2f GB/s\n", gb / sec);

    free(write_buf);
    free(read_buf);
    ring_buf_destroy(r);
}

typedef struct { ring_buf_t *r; int iters; } thread_arg_t;

static void *producer(void *arg) {
    thread_arg_t *a = arg;
    uint8_t buf[CHUNK_SIZE];
    memset(buf, 0, sizeof(buf));
    for (int i = 0; i < a->iters; i++) {
        while (ring_buf_writable(a->r) < CHUNK_SIZE)
            /* spin */ ;
        ring_buf_write(a->r, buf, CHUNK_SIZE);
    }
    return NULL;
}

static void *consumer(void *arg) {
    thread_arg_t *a = arg;
    uint8_t buf[CHUNK_SIZE];
    for (int i = 0; i < a->iters; i++) {
        while (ring_buf_readable(a->r) < CHUNK_SIZE)
            /* spin */ ;
        ring_buf_read(a->r, buf, CHUNK_SIZE);
    }
    return NULL;
}

static void bench_threaded(void) {
    ring_buf_t *r = ring_buf_create(BUF_SIZE);
    thread_arg_t pa = { r, ITERATIONS };
    thread_arg_t ca = { r, ITERATIONS };

    uint64_t start = now_us();
    pthread_t pt, ct;
    pthread_create(&pt, NULL, producer, &pa);
    pthread_create(&ct, NULL, consumer, &ca);
    pthread_join(pt, NULL);
    pthread_join(ct, NULL);
    uint64_t elapsed = now_us() - start;

    double gb = (double)(CHUNK_SIZE * ITERATIONS * 2) / 1e9;
    double sec = (double)elapsed / 1e6;
    printf("threaded    %8.2f GB/s\n", gb / sec);

    ring_buf_destroy(r);
}

int main(void) {
    log_init(LOG_WARN, NULL);
    printf("bluecast ring_buf benchmark\n");
    printf("  buf=%dMB chunk=%d iters=%d\n\n",
           BUF_SIZE >> 20, CHUNK_SIZE, ITERATIONS);

    bench_sequential();
    bench_threaded();

    log_deinit();
    return 0;
}

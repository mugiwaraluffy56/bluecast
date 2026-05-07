#include "bluecast/codec.h"
#include "bluecast/types.h"
#include "bluecast/log.h"

#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define BENCH_FRAMES     4096
#define BENCH_ITERATIONS 1000

static uint64_t now_us(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000ULL + ts.tv_nsec / 1000ULL;
}

static void bench_codec(codec_type_t type) {
    if (!codec_is_supported(type)) {
        printf("SKIP %-8s (not built)\n", codec_name(type));
        return;
    }

    audio_format_t fmt = {
        .sample_rate     = 44100,
        .channels        = 2,
        .bits_per_sample = 16,
    };
    codec_config_t cfg = {
        .type       = type,
        .input_fmt  = fmt,
        .output_fmt = fmt,
        .quality    = 75,
    };

    codec_t *c = codec_create(&cfg);
    if (!c) { printf("FAIL %-8s (create failed)\n", codec_name(type)); return; }

    size_t in_size  = BENCH_FRAMES * fmt.channels * (fmt.bits_per_sample / 8);
    size_t out_size = in_size * 2;

    int16_t *in  = calloc(1, in_size);
    uint8_t *out = calloc(1, out_size);

    /* Fill with a 440Hz sine */
    for (size_t i = 0; i < BENCH_FRAMES; i++) {
        int16_t s = (int16_t)(32000.0 * sinf(2.0f * 3.14159f * 440.0f
                              * (float)i / (float)fmt.sample_rate));
        in[i * 2]     = s;
        in[i * 2 + 1] = s;
    }

    uint64_t start = now_us();
    size_t total_bytes = 0;
    for (int i = 0; i < BENCH_ITERATIONS; i++) {
        ssize_t n = codec_encode(c, in, in_size, out, out_size);
        if (n > 0) total_bytes += (size_t)n;
    }
    uint64_t elapsed = now_us() - start;

    double mb_per_sec = (double)(in_size * BENCH_ITERATIONS) / (double)elapsed;
    double ms_audio   = (double)(BENCH_FRAMES * BENCH_ITERATIONS) / fmt.sample_rate * 1000.0;
    double real_time  = (double)elapsed / 1000.0;
    double ratio      = ms_audio / real_time;

    printf("%-8s %8.2f MB/s  %6.1fx realtime  out=%zu bytes\n",
           codec_name(type), mb_per_sec, ratio, total_bytes);

    free(in);
    free(out);
    codec_destroy(c);
}

int main(void) {
    log_init(LOG_WARN, NULL);
    printf("bluecast codec benchmark\n");
    printf("  frames/iter=%d  iterations=%d\n\n", BENCH_FRAMES, BENCH_ITERATIONS);
    printf("%-8s %10s  %14s  %s\n", "CODEC", "MB/s", "realtime", "out");
    printf("%-8s %10s  %14s  %s\n", "-----", "----", "--------", "---");

    bench_codec(CODEC_PCM);
    bench_codec(CODEC_SBC);
    bench_codec(CODEC_AAC);
    bench_codec(CODEC_APTX);
    bench_codec(CODEC_LDAC);

    log_deinit();
    return 0;
}

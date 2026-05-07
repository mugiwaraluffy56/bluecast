#pragma once
/* Internal — only include from pipeline.c and platform audio backends */

#include "bluecast/audio.h"
#include "bluecast/codec.h"
#include "bluecast/ring.h"

#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>

#define SINK_ENCODE_BUF  (16 * 1024)
#define SINK_RING_MS     400

typedef struct {
    bt_conn_t       *conn;
    int              transport_fd;
    codec_t         *codec;
    ring_buf_t      *ring;
    float            volume;

    pthread_t        thread;
    pthread_mutex_t  mu;
    pthread_cond_t   cond;
    bool             running;

    /* stats */
    uint64_t         bytes_sent;
    uint32_t         frames_encoded;
    uint32_t         drop_count;
    uint64_t         latency_us;

    bool             active;
} pipeline_sink_t;

struct audio_pipeline {
    audio_config_t    cfg;
    audio_callbacks_t cbs;
    audio_state_t     state;

    pipeline_sink_t   sinks[AUDIO_MAX_SINKS];
    size_t            n_sinks;

    float             master_volume;
    pthread_mutex_t   mu;

    /* platform capture handle (ALSA/CoreAudio/PipeWire) */
    void             *platform_data;
};

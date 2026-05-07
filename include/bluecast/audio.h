#pragma once

#include "types.h"
#include "bt.h"
#include "codec.h"

typedef struct audio_pipeline audio_pipeline_t;

#define AUDIO_MAX_SINKS 8

typedef enum {
    AUDIO_BACKEND_ALSA,
    AUDIO_BACKEND_PIPEWIRE,
    AUDIO_BACKEND_COREAUDIO,
    AUDIO_BACKEND_AUTO,
} audio_backend_t;

typedef struct {
    audio_backend_t   backend;
    audio_format_t    format;
    uint32_t          buffer_ms;
    uint32_t          latency_ms;
    char              device_name[64];
} audio_config_t;

/* Per-BT-sink stats */
typedef struct {
    bt_addr_t     addr;
    char          name[BT_NAME_MAX];
    codec_type_t  codec;
    uint64_t      bytes_sent;
    uint32_t      frames_encoded;
    uint32_t      drop_count;
    uint64_t      latency_us;
    bool          active;
} audio_sink_stats_t;

typedef void (*audio_state_cb_t)(audio_state_t state, void *userdata);
typedef void (*audio_sink_cb_t)(const bt_addr_t addr, bool added, void *userdata);
typedef void (*audio_drop_cb_t)(const bt_addr_t addr, uint32_t count, void *userdata);

typedef struct {
    audio_state_cb_t  on_state;
    audio_sink_cb_t   on_sink_change;
    audio_drop_cb_t   on_drop;
    void             *userdata;
} audio_callbacks_t;

/* Pipeline lifecycle */
audio_pipeline_t *audio_pipeline_create(const audio_config_t *cfg,
                                        const audio_callbacks_t *cbs);
void              audio_pipeline_destroy(audio_pipeline_t *p);
bc_err_t          audio_pipeline_open(audio_pipeline_t *p);
bc_err_t          audio_pipeline_start(audio_pipeline_t *p);
bc_err_t          audio_pipeline_pause(audio_pipeline_t *p);
bc_err_t          audio_pipeline_stop(audio_pipeline_t *p);

/* Multi-sink management — the core API */
bc_err_t audio_pipeline_add_sink(audio_pipeline_t *p,
                                  bt_conn_t *conn,
                                  int transport_fd,
                                  codec_type_t codec);
bc_err_t audio_pipeline_remove_sink(audio_pipeline_t *p,
                                     const bt_addr_t addr);
size_t   audio_pipeline_sink_count(audio_pipeline_t *p);
bc_err_t audio_pipeline_get_sink_stats(audio_pipeline_t *p,
                                        audio_sink_stats_t *out,
                                        size_t *count);

/* Audio input — fan-out happens inside */
bc_err_t audio_pipeline_write(audio_pipeline_t *p,
                               const void *pcm, size_t len);

/* Volume / state */
bc_err_t      audio_pipeline_set_volume(audio_pipeline_t *p, float vol);
float         audio_pipeline_get_volume(audio_pipeline_t *p);
bc_err_t      audio_pipeline_set_sink_volume(audio_pipeline_t *p,
                                              const bt_addr_t addr, float vol);
audio_state_t audio_pipeline_get_state(audio_pipeline_t *p);

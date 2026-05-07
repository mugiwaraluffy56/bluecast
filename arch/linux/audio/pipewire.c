#if defined(__linux__) && defined(HAVE_PIPEWIRE)

#include "bluecast/audio.h"
#include "bluecast/ring.h"
#include "bluecast/log.h"

#include <pipewire/pipewire.h>
#include <spa/param/audio/format-utils.h>
#include <spa/utils/result.h>

#include <stdlib.h>
#include <string.h>
#include <pthread.h>

typedef struct {
    struct pw_thread_loop *loop;
    struct pw_stream      *stream;
    struct pw_context     *ctx;
    ring_buf_t            *buf;
    uint32_t               bytes_per_frame;
    bool                   running;
} pw_data_t;

static void on_process(void *userdata) {
    audio_pipeline_t *p  = userdata;
    pw_data_t        *d  = p->platform_data;
    struct pw_buffer *b  = pw_stream_dequeue_buffer(d->stream);
    if (!b) return;

    struct spa_buffer *sb  = b->buffer;
    struct spa_data   *sd  = &sb->datas[0];
    uint32_t           max = sd->maxsize;
    uint32_t           n   = (uint32_t)ring_buf_read(d->buf, sd->data, max);
    if (n < max) memset((uint8_t *)sd->data + n, 0, max - n);
    sd->chunk->offset = 0;
    sd->chunk->stride = (int32_t)d->bytes_per_frame;
    sd->chunk->size   = max;
    pw_stream_queue_buffer(d->stream, b);
}

static const struct pw_stream_events stream_events = {
    PW_VERSION_STREAM_EVENTS,
    .process = on_process,
};

bc_err_t platform_audio_open(audio_pipeline_t *p) {
    pw_data_t *d = calloc(1, sizeof(*d));
    if (!d) return BC_ERR_NOMEM;

    const audio_config_t *cfg = &p->cfg;

    pw_init(NULL, NULL);

    d->loop = pw_thread_loop_new("bluecast-audio", NULL);
    if (!d->loop) { free(d); return BC_ERR_AUDIO; }

    d->ctx = pw_context_new(pw_thread_loop_get_loop(d->loop), NULL, 0);
    if (!d->ctx) {
        pw_thread_loop_destroy(d->loop);
        free(d);
        return BC_ERR_AUDIO;
    }

    pw_thread_loop_lock(d->loop);
    pw_thread_loop_start(d->loop);

    struct pw_properties *props = pw_properties_new(
        PW_KEY_MEDIA_TYPE,     "Audio",
        PW_KEY_MEDIA_CATEGORY, "Playback",
        PW_KEY_MEDIA_ROLE,     "Music",
        PW_KEY_APP_NAME,       "bluecast",
        NULL);

    d->stream = pw_stream_new_simple(
        pw_thread_loop_get_loop(d->loop),
        "bluecast-sink",
        props,
        &stream_events,
        p);

    if (!d->stream) {
        pw_thread_loop_unlock(d->loop);
        pw_context_destroy(d->ctx);
        pw_thread_loop_destroy(d->loop);
        free(d);
        return BC_ERR_AUDIO;
    }

    d->bytes_per_frame = cfg->format.channels * (cfg->format.bits_per_sample / 8);

    uint8_t buf[1024];
    struct spa_pod_builder b_pod = SPA_POD_BUILDER_INIT(buf, sizeof(buf));
    const struct spa_pod *params[1];

    struct spa_audio_info_raw info = {
        .format   = (cfg->format.bits_per_sample == 16)
                  ? SPA_AUDIO_FORMAT_S16 : SPA_AUDIO_FORMAT_S32,
        .rate     = cfg->format.sample_rate,
        .channels = cfg->format.channels,
    };
    params[0] = spa_format_audio_raw_build(&b_pod, SPA_PARAM_EnumFormat, &info);

    pw_stream_connect(d->stream, PW_DIRECTION_OUTPUT, PW_ID_ANY,
                      PW_STREAM_FLAG_AUTOCONNECT |
                      PW_STREAM_FLAG_MAP_BUFFERS |
                      PW_STREAM_FLAG_RT_PROCESS,
                      params, 1);

    pw_thread_loop_unlock(d->loop);

    size_t buf_bytes = (size_t)(cfg->buffer_ms) * cfg->format.sample_rate / 1000
                       * d->bytes_per_frame * 2;
    d->buf = ring_buf_create(buf_bytes);
    if (!d->buf) {
        pw_stream_destroy(d->stream);
        pw_context_destroy(d->ctx);
        pw_thread_loop_destroy(d->loop);
        free(d);
        return BC_ERR_NOMEM;
    }

    p->platform_data = d;
    LOG_INFO("PipeWire opened: %uHz %uch %ubit",
             cfg->format.sample_rate, cfg->format.channels,
             cfg->format.bits_per_sample);
    return BC_OK;
}

bc_err_t platform_audio_start(audio_pipeline_t *p) {
    (void)p;
    return BC_OK;
}

bc_err_t platform_audio_pause(audio_pipeline_t *p) {
    pw_data_t *d = p->platform_data;
    pw_thread_loop_lock(d->loop);
    pw_stream_set_active(d->stream, false);
    pw_thread_loop_unlock(d->loop);
    return BC_OK;
}

bc_err_t platform_audio_stop(audio_pipeline_t *p) {
    pw_data_t *d = p->platform_data;
    if (!d) return BC_OK;
    pw_thread_loop_lock(d->loop);
    pw_stream_destroy(d->stream);
    pw_thread_loop_unlock(d->loop);
    pw_thread_loop_stop(d->loop);
    pw_context_destroy(d->ctx);
    pw_thread_loop_destroy(d->loop);
    ring_buf_destroy(d->buf);
    free(d);
    p->platform_data = NULL;
    pw_deinit();
    return BC_OK;
}

bc_err_t platform_audio_write(audio_pipeline_t *p, const void *data, size_t len) {
    pw_data_t *d = p->platform_data;
    ring_buf_write(d->buf, data, len);
    return BC_OK;
}

size_t platform_audio_writable(audio_pipeline_t *p) {
    pw_data_t *d = p->platform_data;
    return ring_buf_writable(d->buf);
}

bc_err_t platform_audio_set_volume(audio_pipeline_t *p, float vol) {
    pw_data_t *d = p->platform_data;
    pw_thread_loop_lock(d->loop);
    pw_stream_set_control(d->stream, SPA_PROP_volume, 1, &vol, 0);
    pw_thread_loop_unlock(d->loop);
    return BC_OK;
}

float platform_audio_get_volume(audio_pipeline_t *p) { return p->volume; }

uint64_t platform_audio_get_latency_us(audio_pipeline_t *p) {
    pw_data_t *d = p->platform_data;
    struct pw_time t;
    pw_stream_get_time_n(d->stream, &t, sizeof(t));
    return (uint64_t)t.delay * SPA_USEC_PER_SEC / t.rate.denom;
}

#endif /* __linux__ && HAVE_PIPEWIRE */

#include "bluecast/audio.h"
#include "bluecast/codec.h"
#include "bluecast/ring.h"
#include "bluecast/log.h"
#include "pipeline_priv.h"

#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <unistd.h>
#include <sys/socket.h>
#include <errno.h>

/* Platform capture — implemented in arch/{linux,darwin}/audio/ */
extern bc_err_t platform_audio_open(audio_pipeline_t *p);
extern bc_err_t platform_audio_start(audio_pipeline_t *p);
extern bc_err_t platform_audio_pause(audio_pipeline_t *p);
extern bc_err_t platform_audio_stop(audio_pipeline_t *p);
extern bc_err_t platform_audio_set_volume(audio_pipeline_t *p, float vol);
extern float    platform_audio_get_volume(audio_pipeline_t *p);

/* ── Per-sink dispatch thread ────────────────────────────────────────────── */

static void *sink_dispatch_thread(void *arg) {
    pipeline_sink_t *s = arg;

    uint8_t  pcm_buf[4096];
    uint8_t  enc_buf[SINK_ENCODE_BUF];

    while (s->running) {
        pthread_mutex_lock(&s->mu);
        while (ring_buf_readable(s->ring) < sizeof(pcm_buf) && s->running)
            pthread_cond_wait(&s->cond, &s->mu);
        if (!s->running) {
            pthread_mutex_unlock(&s->mu);
            break;
        }
        size_t n = ring_buf_read(s->ring, pcm_buf, sizeof(pcm_buf));
        pthread_mutex_unlock(&s->mu);

        if (n == 0) continue;

        /* Apply per-sink volume (integer mul, no float alloc per sample) */
        if (s->volume < 0.999f) {
            int16_t *samples = (int16_t *)pcm_buf;
            size_t   count   = n / sizeof(int16_t);
            for (size_t i = 0; i < count; i++) {
                int32_t v = (int32_t)(samples[i] * s->volume);
                samples[i] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
            }
        }

        ssize_t enc_len = codec_encode(s->codec,
                                       pcm_buf, n,
                                       enc_buf, sizeof(enc_buf));
        if (enc_len < 0) {
            s->drop_count++;
            LOG_WARN("sink encode error, drop #%u", s->drop_count);
            continue;
        }

        /* Send over A2DP transport socket */
        if (s->transport_fd >= 0) {
            ssize_t sent = send(s->transport_fd, enc_buf, (size_t)enc_len,
                                MSG_NOSIGNAL);
            if (sent < 0) {
                if (errno != EAGAIN && errno != EWOULDBLOCK) {
                    LOG_WARN("sink send error: %s (drop #%u)",
                             strerror(errno), ++s->drop_count);
                }
            } else {
                s->bytes_sent    += (uint64_t)sent;
                s->frames_encoded++;
            }
        }
    }
    return NULL;
}

static bc_err_t sink_start(pipeline_sink_t *s) {
    s->running = true;
    if (pthread_create(&s->thread, NULL, sink_dispatch_thread, s) != 0) {
        s->running = false;
        return BC_ERR_IO;
    }
    return BC_OK;
}

static void sink_stop(pipeline_sink_t *s) {
    pthread_mutex_lock(&s->mu);
    s->running = false;
    pthread_cond_signal(&s->cond);
    pthread_mutex_unlock(&s->mu);
    pthread_join(s->thread, NULL);
}

/* ── Pipeline lifecycle ──────────────────────────────────────────────────── */

audio_pipeline_t *audio_pipeline_create(const audio_config_t *cfg,
                                        const audio_callbacks_t *cbs) {
    audio_pipeline_t *p = calloc(1, sizeof(*p));
    if (!p) return NULL;
    p->cfg           = *cfg;
    if (cbs) p->cbs  = *cbs;
    p->state         = AUDIO_STATE_IDLE;
    p->master_volume = 1.0f;
    pthread_mutex_init(&p->mu, NULL);

    LOG_DEBUG("pipeline created: %uHz %uch %ubit",
              cfg->format.sample_rate, cfg->format.channels,
              cfg->format.bits_per_sample);
    return p;
}

void audio_pipeline_destroy(audio_pipeline_t *p) {
    if (!p) return;
    audio_pipeline_stop(p);

    pthread_mutex_lock(&p->mu);
    for (size_t i = 0; i < AUDIO_MAX_SINKS; i++) {
        pipeline_sink_t *s = &p->sinks[i];
        if (!s->active) continue;
        if (s->running) sink_stop(s);
        ring_buf_destroy(s->ring);
        codec_destroy(s->codec);
        pthread_mutex_destroy(&s->mu);
        pthread_cond_destroy(&s->cond);
    }
    pthread_mutex_unlock(&p->mu);
    pthread_mutex_destroy(&p->mu);
    free(p);
}

bc_err_t audio_pipeline_open(audio_pipeline_t *p) {
    bc_err_t err = platform_audio_open(p);
    if (err == BC_OK) {
        p->state = AUDIO_STATE_OPEN;
        LOG_INFO("pipeline opened");
    }
    return err;
}

bc_err_t audio_pipeline_start(audio_pipeline_t *p) {
    if (p->state == AUDIO_STATE_RUNNING) return BC_OK;
    bc_err_t err = platform_audio_start(p);
    if (err != BC_OK) return err;

    pthread_mutex_lock(&p->mu);
    for (size_t i = 0; i < AUDIO_MAX_SINKS; i++) {
        if (p->sinks[i].active && !p->sinks[i].running)
            sink_start(&p->sinks[i]);
    }
    pthread_mutex_unlock(&p->mu);

    p->state = AUDIO_STATE_RUNNING;
    if (p->cbs.on_state)
        p->cbs.on_state(AUDIO_STATE_RUNNING, p->cbs.userdata);
    LOG_INFO("pipeline started (%zu sink(s))", p->n_sinks);
    return BC_OK;
}

bc_err_t audio_pipeline_pause(audio_pipeline_t *p) {
    platform_audio_pause(p);
    p->state = AUDIO_STATE_PAUSED;
    if (p->cbs.on_state)
        p->cbs.on_state(AUDIO_STATE_PAUSED, p->cbs.userdata);
    return BC_OK;
}

bc_err_t audio_pipeline_stop(audio_pipeline_t *p) {
    if (p->state == AUDIO_STATE_IDLE) return BC_OK;
    platform_audio_stop(p);

    pthread_mutex_lock(&p->mu);
    for (size_t i = 0; i < AUDIO_MAX_SINKS; i++) {
        if (p->sinks[i].active && p->sinks[i].running) {
            pthread_mutex_unlock(&p->mu);
            sink_stop(&p->sinks[i]);
            pthread_mutex_lock(&p->mu);
        }
    }
    pthread_mutex_unlock(&p->mu);

    p->state = AUDIO_STATE_IDLE;
    if (p->cbs.on_state)
        p->cbs.on_state(AUDIO_STATE_IDLE, p->cbs.userdata);
    return BC_OK;
}

/* ── Sink management ─────────────────────────────────────────────────────── */

bc_err_t audio_pipeline_add_sink(audio_pipeline_t *p,
                                  bt_conn_t *conn,
                                  int transport_fd,
                                  codec_type_t codec_type) {
    pthread_mutex_lock(&p->mu);

    if (p->n_sinks >= AUDIO_MAX_SINKS) {
        pthread_mutex_unlock(&p->mu);
        LOG_ERROR("max sinks (%d) reached", AUDIO_MAX_SINKS);
        return BC_ERR_NOMEM;
    }

    /* Find free slot */
    pipeline_sink_t *s = NULL;
    for (size_t i = 0; i < AUDIO_MAX_SINKS; i++) {
        if (!p->sinks[i].active) { s = &p->sinks[i]; break; }
    }
    if (!s) {
        pthread_mutex_unlock(&p->mu);
        return BC_ERR_NOMEM;
    }

    /* Build codec */
    codec_config_t ccfg = {
        .type       = codec_type,
        .input_fmt  = p->cfg.format,
        .output_fmt = p->cfg.format,
        .quality    = 75,
    };
    s->codec = codec_create(&ccfg);
    if (!s->codec) {
        pthread_mutex_unlock(&p->mu);
        return BC_ERR_CODEC;
    }

    /* Per-sink ring buffer: SINK_RING_MS ms of PCM */
    size_t ring_bytes = (size_t)SINK_RING_MS
                      * p->cfg.format.sample_rate / 1000
                      * p->cfg.format.channels
                      * (p->cfg.format.bits_per_sample / 8);
    s->ring = ring_buf_create(ring_bytes);
    if (!s->ring) {
        codec_destroy(s->codec);
        pthread_mutex_unlock(&p->mu);
        return BC_ERR_NOMEM;
    }

    s->conn         = conn;
    s->transport_fd = transport_fd;
    s->volume       = 1.0f;
    s->active       = true;
    s->bytes_sent   = 0;
    s->drop_count   = 0;
    p->n_sinks++;

    pthread_mutex_init(&s->mu, NULL);
    pthread_cond_init(&s->cond, NULL);

    /* Start dispatch thread immediately if pipeline is running */
    if (p->state == AUDIO_STATE_RUNNING)
        sink_start(s);

    pthread_mutex_unlock(&p->mu);

    char addr[18];
    bt_addr_to_str(conn->addr, addr, sizeof(addr));
    LOG_INFO("sink added: %s [%s] codec=%s total=%zu",
             conn->name, addr, codec_name(codec_type), p->n_sinks);

    if (p->cbs.on_sink_change)
        p->cbs.on_sink_change(conn->addr, true, p->cbs.userdata);

    return BC_OK;
}

bc_err_t audio_pipeline_remove_sink(audio_pipeline_t *p,
                                     const bt_addr_t addr) {
    pthread_mutex_lock(&p->mu);

    for (size_t i = 0; i < AUDIO_MAX_SINKS; i++) {
        pipeline_sink_t *s = &p->sinks[i];
        if (!s->active) continue;
        if (memcmp(s->conn->addr, addr, BT_ADDR_LEN) != 0) continue;

        pthread_mutex_unlock(&p->mu);
        if (s->running) sink_stop(s);
        pthread_mutex_lock(&p->mu);

        ring_buf_destroy(s->ring);
        codec_destroy(s->codec);
        pthread_mutex_destroy(&s->mu);
        pthread_cond_destroy(&s->cond);

        bt_conn_t *conn = s->conn;
        memset(s, 0, sizeof(*s));
        s->transport_fd = -1;
        p->n_sinks--;

        pthread_mutex_unlock(&p->mu);

        char addr_str[18];
        bt_addr_to_str(addr, addr_str, sizeof(addr_str));
        LOG_INFO("sink removed: %s remaining=%zu", addr_str, p->n_sinks);

        if (p->cbs.on_sink_change)
            p->cbs.on_sink_change(addr, false, p->cbs.userdata);

        (void)conn;
        return BC_OK;
    }

    pthread_mutex_unlock(&p->mu);
    return BC_ERR_NODEV;
}

size_t audio_pipeline_sink_count(audio_pipeline_t *p) {
    return p->n_sinks;
}

bc_err_t audio_pipeline_get_sink_stats(audio_pipeline_t *p,
                                        audio_sink_stats_t *out,
                                        size_t *count) {
    pthread_mutex_lock(&p->mu);
    size_t n = 0;
    for (size_t i = 0; i < AUDIO_MAX_SINKS && n < *count; i++) {
        pipeline_sink_t *s = &p->sinks[i];
        if (!s->active) continue;
        memcpy(out[n].addr, s->conn->addr, BT_ADDR_LEN);
        strncpy(out[n].name, s->conn->name, BT_NAME_MAX - 1);
        out[n].bytes_sent      = s->bytes_sent;
        out[n].frames_encoded  = s->frames_encoded;
        out[n].drop_count      = s->drop_count;
        out[n].latency_us      = s->latency_us;
        out[n].active          = s->active;
        n++;
    }
    *count = n;
    pthread_mutex_unlock(&p->mu);
    return BC_OK;
}

/* ── Audio fan-out write ─────────────────────────────────────────────────── */

bc_err_t audio_pipeline_write(audio_pipeline_t *p,
                               const void *pcm, size_t len) {
    if (p->state != AUDIO_STATE_RUNNING) return BC_ERR_INVAL;

    pthread_mutex_lock(&p->mu);
    for (size_t i = 0; i < AUDIO_MAX_SINKS; i++) {
        pipeline_sink_t *s = &p->sinks[i];
        if (!s->active || !s->running) continue;

        pthread_mutex_lock(&s->mu);
        size_t written = ring_buf_write(s->ring, pcm, len);
        if (written < len) {
            s->drop_count++;
            if (p->cbs.on_drop)
                p->cbs.on_drop(s->conn->addr, s->drop_count,
                               p->cbs.userdata);
        }
        pthread_cond_signal(&s->cond);
        pthread_mutex_unlock(&s->mu);
    }
    pthread_mutex_unlock(&p->mu);
    return BC_OK;
}

/* ── Volume ──────────────────────────────────────────────────────────────── */

bc_err_t audio_pipeline_set_volume(audio_pipeline_t *p, float vol) {
    if (vol < 0.0f || vol > 1.0f) return BC_ERR_INVAL;
    p->master_volume = vol;
    return platform_audio_set_volume(p, vol);
}

float audio_pipeline_get_volume(audio_pipeline_t *p) {
    return p->master_volume;
}

bc_err_t audio_pipeline_set_sink_volume(audio_pipeline_t *p,
                                         const bt_addr_t addr, float vol) {
    if (vol < 0.0f || vol > 1.0f) return BC_ERR_INVAL;
    pthread_mutex_lock(&p->mu);
    for (size_t i = 0; i < AUDIO_MAX_SINKS; i++) {
        if (p->sinks[i].active &&
            memcmp(p->sinks[i].conn->addr, addr, BT_ADDR_LEN) == 0) {
            p->sinks[i].volume = vol;
            pthread_mutex_unlock(&p->mu);
            return BC_OK;
        }
    }
    pthread_mutex_unlock(&p->mu);
    return BC_ERR_NODEV;
}

audio_state_t audio_pipeline_get_state(audio_pipeline_t *p) {
    return p->state;
}

#include "bluecast/types.h"
#include "bluecast/log.h"

#include <stdlib.h>
#include <string.h>
#include <math.h>

#define MIXER_MAX_CHANNELS 8

typedef struct {
    const int16_t  *buf;
    size_t          frames;
    float           gain;
    bool            active;
    char            name[32];
} mixer_input_t;

typedef struct {
    mixer_input_t   inputs[MIXER_MAX_CHANNELS];
    size_t          n_inputs;
    audio_format_t  fmt;
    float           master_gain;
} mixer_t;

mixer_t *mixer_create(const audio_format_t *fmt) {
    mixer_t *m = calloc(1, sizeof(*m));
    if (!m) return NULL;
    m->fmt         = *fmt;
    m->master_gain = 1.0f;
    LOG_DEBUG("mixer created: %u channels", MIXER_MAX_CHANNELS);
    return m;
}

void mixer_destroy(mixer_t *m) { free(m); }

int mixer_add_input(mixer_t *m, const char *name, float gain) {
    if (m->n_inputs >= MIXER_MAX_CHANNELS) return -1;
    mixer_input_t *in = &m->inputs[m->n_inputs];
    strncpy(in->name, name, sizeof(in->name) - 1);
    in->gain   = gain;
    in->active = false;
    return (int)m->n_inputs++;
}

void mixer_feed(mixer_t *m, int ch, const int16_t *buf, size_t frames) {
    if (ch < 0 || ch >= (int)m->n_inputs) return;
    m->inputs[ch].buf    = buf;
    m->inputs[ch].frames = frames;
    m->inputs[ch].active = true;
}

size_t mixer_mix(mixer_t *m, int16_t *out, size_t out_frames) {
    size_t ch_count = m->fmt.channels;
    memset(out, 0, out_frames * ch_count * sizeof(int16_t));

    for (size_t i = 0; i < m->n_inputs; i++) {
        mixer_input_t *inp = &m->inputs[i];
        if (!inp->active || !inp->buf) continue;

        size_t frames = inp->frames < out_frames ? inp->frames : out_frames;
        float  gain   = inp->gain * m->master_gain;

        for (size_t f = 0; f < frames; f++) {
            for (size_t c = 0; c < ch_count; c++) {
                int32_t s = out[f * ch_count + c] +
                            (int32_t)(inp->buf[f * ch_count + c] * gain);
                /* Soft clip */
                if      (s >  32767) s =  32767;
                else if (s < -32768) s = -32768;
                out[f * ch_count + c] = (int16_t)s;
            }
        }
        inp->active = false;
    }
    return out_frames;
}

void mixer_set_gain(mixer_t *m, int ch, float gain) {
    if (ch < 0 || ch >= (int)m->n_inputs) return;
    m->inputs[ch].gain = gain;
}

void mixer_set_master_gain(mixer_t *m, float gain) {
    m->master_gain = gain;
}

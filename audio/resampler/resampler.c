#include "bluecast/types.h"
#include "bluecast/log.h"

#include <stdlib.h>
#include <string.h>
#include <math.h>

/* Linear interpolation resampler.
 * Good enough for BT audio where quality is codec-limited anyway. */

typedef struct {
    audio_format_t in_fmt;
    audio_format_t out_fmt;
    double         ratio;
    double         phase;
    int16_t        prev_sample[2];
    uint64_t       frames_in;
    uint64_t       frames_out;
} resampler_t;

resampler_t *resampler_create(const audio_format_t *in,
                               const audio_format_t *out) {
    resampler_t *r = calloc(1, sizeof(*r));
    if (!r) return NULL;
    r->in_fmt  = *in;
    r->out_fmt = *out;
    r->ratio   = (double)in->sample_rate / (double)out->sample_rate;
    LOG_DEBUG("resampler: %uHz -> %uHz (ratio=%.4f)",
              in->sample_rate, out->sample_rate, r->ratio);
    return r;
}

void resampler_destroy(resampler_t *r) { free(r); }

void resampler_reset(resampler_t *r) {
    r->phase = 0.0;
    memset(r->prev_sample, 0, sizeof(r->prev_sample));
    r->frames_in = r->frames_out = 0;
}

size_t resampler_process_s16(resampler_t *r,
                              const int16_t *in, size_t in_frames,
                              int16_t *out, size_t out_cap_frames) {
    size_t  ch     = r->in_fmt.channels;
    size_t  n_out  = 0;
    double  phase  = r->phase;
    double  ratio  = r->ratio;

    while (phase < (double)in_frames && n_out < out_cap_frames) {
        size_t idx = (size_t)phase;
        double frac = phase - (double)idx;

        for (size_t c = 0; c < ch; c++) {
            int16_t s0 = (idx > 0) ? in[(idx - 1) * ch + c]
                                   : r->prev_sample[c];
            int16_t s1 = in[idx * ch + c];
            double  s  = s0 + frac * (s1 - s0);
            out[n_out * ch + c] = (int16_t)(s < -32768 ? -32768
                                           : s > 32767 ? 32767 : s);
        }
        n_out++;
        phase += ratio;
    }

    /* Save last input samples for next call's interpolation */
    if (in_frames > 0) {
        for (size_t c = 0; c < ch; c++)
            r->prev_sample[c] = in[(in_frames - 1) * ch + c];
    }

    r->phase      = phase - (double)in_frames;
    r->frames_in  += in_frames;
    r->frames_out += n_out;
    return n_out;
}

size_t resampler_output_frames(const resampler_t *r, size_t in_frames) {
    return (size_t)ceil((double)in_frames / r->ratio);
}

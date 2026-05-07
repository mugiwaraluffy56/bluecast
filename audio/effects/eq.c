#include "bluecast/types.h"
#include "bluecast/log.h"

#include <stdlib.h>
#include <string.h>
#include <math.h>

/* Biquad EQ — second-order IIR filter bank */

#define EQ_BAND_MAX 10

typedef struct {
    float b0, b1, b2;
    float a1, a2;
    float z1, z2;
} biquad_t;

typedef struct {
    biquad_t  bands[EQ_BAND_MAX];
    size_t    n_bands;
    uint32_t  sample_rate;
    float     preamp;
} eq_t;

static void biquad_peaking(biquad_t *f, float freq, float gain_db,
                            float Q, uint32_t fs) {
    float A  = powf(10.0f, gain_db / 40.0f);
    float w0 = 2.0f * (float)M_PI * freq / (float)fs;
    float alpha = sinf(w0) / (2.0f * Q);

    float b0 =  1.0f + alpha * A;
    float b1 = -2.0f * cosf(w0);
    float b2 =  1.0f - alpha * A;
    float a0 =  1.0f + alpha / A;
    float a1 = -2.0f * cosf(w0);
    float a2 =  1.0f - alpha / A;

    f->b0 = b0 / a0;
    f->b1 = b1 / a0;
    f->b2 = b2 / a0;
    f->a1 = a1 / a0;
    f->a2 = a2 / a0;
    f->z1 = f->z2 = 0.0f;
}

eq_t *eq_create(uint32_t sample_rate) {
    eq_t *e = calloc(1, sizeof(*e));
    if (!e) return NULL;
    e->sample_rate = sample_rate;
    e->preamp      = 1.0f;
    return e;
}

void eq_destroy(eq_t *e) { free(e); }

bc_err_t eq_set_band(eq_t *e, size_t idx, float freq, float gain_db, float Q) {
    if (idx >= EQ_BAND_MAX) return BC_ERR_INVAL;
    biquad_peaking(&e->bands[idx], freq, gain_db, Q, e->sample_rate);
    if (idx >= e->n_bands) e->n_bands = idx + 1;
    LOG_DEBUG("EQ band %zu: %.0fHz %+.1fdB Q=%.2f", idx, freq, gain_db, Q);
    return BC_OK;
}

static inline float biquad_process(biquad_t *f, float x) {
    float y = f->b0 * x + f->z1;
    f->z1   = f->b1 * x - f->a1 * y + f->z2;
    f->z2   = f->b2 * x - f->a2 * y;
    return y;
}

void eq_process_f32(eq_t *e, float *samples, size_t n_samples) {
    for (size_t i = 0; i < n_samples; i++) {
        float s = samples[i] * e->preamp;
        for (size_t b = 0; b < e->n_bands; b++)
            s = biquad_process(&e->bands[b], s);
        samples[i] = s;
    }
}

void eq_process_s16(eq_t *e, int16_t *samples, size_t n_samples) {
    for (size_t i = 0; i < n_samples; i++) {
        float s = (float)samples[i] / 32768.0f * e->preamp;
        for (size_t b = 0; b < e->n_bands; b++)
            s = biquad_process(&e->bands[b], s);
        if      (s >  1.0f) s =  1.0f;
        else if (s < -1.0f) s = -1.0f;
        samples[i] = (int16_t)(s * 32767.0f);
    }
}

void eq_set_preamp(eq_t *e, float gain_db) {
    e->preamp = powf(10.0f, gain_db / 20.0f);
}

void eq_reset(eq_t *e) {
    for (size_t i = 0; i < e->n_bands; i++)
        e->bands[i].z1 = e->bands[i].z2 = 0.0f;
}

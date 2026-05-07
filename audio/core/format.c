#include "bluecast/types.h"
#include "bluecast/log.h"

#include <stdio.h>
#include <string.h>

static const uint32_t supported_rates[]    = { 8000, 11025, 16000, 22050,
                                                32000, 44100, 48000, 96000 };
static const uint8_t  supported_channels[] = { 1, 2 };
static const uint8_t  supported_bits[]     = { 16, 24, 32 };

bool audio_format_valid(const audio_format_t *fmt) {
    bool rate_ok = false, ch_ok = false, bits_ok = false;
    for (size_t i = 0; i < sizeof(supported_rates)/sizeof(*supported_rates); i++)
        if (supported_rates[i] == fmt->sample_rate) { rate_ok = true; break; }
    for (size_t i = 0; i < sizeof(supported_channels); i++)
        if (supported_channels[i] == fmt->channels) { ch_ok = true; break; }
    for (size_t i = 0; i < sizeof(supported_bits); i++)
        if (supported_bits[i] == fmt->bits_per_sample) { bits_ok = true; break; }
    return rate_ok && ch_ok && bits_ok;
}

uint32_t audio_format_bytes_per_sec(const audio_format_t *fmt) {
    return fmt->sample_rate * fmt->channels * (fmt->bits_per_sample / 8);
}

uint32_t audio_format_bytes_per_frame(const audio_format_t *fmt) {
    return fmt->channels * (fmt->bits_per_sample / 8);
}

uint32_t audio_format_ms_to_bytes(const audio_format_t *fmt, uint32_t ms) {
    return (uint32_t)((uint64_t)audio_format_bytes_per_sec(fmt) * ms / 1000);
}

void audio_format_to_str(const audio_format_t *fmt, char *out, size_t len) {
    snprintf(out, len, "%uHz/%uch/%ubit",
             fmt->sample_rate, fmt->channels, fmt->bits_per_sample);
}

bool audio_format_equal(const audio_format_t *a, const audio_format_t *b) {
    return a->sample_rate     == b->sample_rate &&
           a->channels        == b->channels &&
           a->bits_per_sample == b->bits_per_sample;
}

audio_format_t audio_format_default(void) {
    return (audio_format_t){
        .sample_rate      = 44100,
        .channels         = 2,
        .bits_per_sample  = 16,
        .frame_size       = 512,
    };
}

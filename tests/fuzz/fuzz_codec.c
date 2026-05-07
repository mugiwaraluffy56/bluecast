#include "bluecast/codec.h"
#include "bluecast/types.h"
#include "bluecast/log.h"

#include <stdlib.h>
#include <stdint.h>
#include <string.h>

/* libFuzzer entry point — fuzz the codec decode path */

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (size < 2) return 0;

    codec_type_t type = (codec_type_t)(data[0] % 6);
    if (!codec_is_supported(type)) return 0;

    audio_format_t fmt = {
        .sample_rate     = 44100,
        .channels        = 2,
        .bits_per_sample = 16,
    };
    codec_config_t cfg = {
        .type       = type,
        .input_fmt  = fmt,
        .output_fmt = fmt,
        .quality    = 50,
    };

    codec_t *c = codec_create(&cfg);
    if (!c) return 0;

    uint8_t out[65536];
    codec_decode(c, data + 1, size - 1, out, sizeof(out));

    codec_destroy(c);
    return 0;
}

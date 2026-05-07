#pragma once

#include "types.h"
#include <sys/types.h>

typedef enum {
    CODEC_SBC,
    CODEC_AAC,
    CODEC_APTX,
    CODEC_APTX_HD,
    CODEC_LDAC,
    CODEC_PCM,
} codec_type_t;

typedef struct codec codec_t;

typedef struct {
    codec_type_t  type;
    audio_format_t input_fmt;
    audio_format_t output_fmt;
    uint32_t      bitrate;
    uint8_t       quality;
} codec_config_t;

typedef struct {
    uint32_t frames_encoded;
    uint32_t frames_decoded;
    uint32_t encode_errors;
    uint32_t decode_errors;
    float    avg_bitrate;
} codec_stats_t;

codec_t  *codec_create(const codec_config_t *cfg);
void      codec_destroy(codec_t *c);
bc_err_t  codec_reset(codec_t *c);

ssize_t   codec_encode(codec_t *c,
                       const void *in, size_t in_len,
                       void *out, size_t out_cap);

ssize_t   codec_decode(codec_t *c,
                       const void *in, size_t in_len,
                       void *out, size_t out_cap);

const char      *codec_name(codec_type_t type);
bool             codec_is_supported(codec_type_t type);
codec_type_t     codec_negotiate(const codec_type_t *local, size_t n_local,
                                 const codec_type_t *remote, size_t n_remote);
codec_stats_t    codec_get_stats(const codec_t *c);

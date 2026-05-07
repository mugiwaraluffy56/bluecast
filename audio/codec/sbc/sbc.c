#include "bluecast/codec.h"
#include "bluecast/log.h"

#include <stdlib.h>
#include <string.h>

#ifdef HAVE_LIBSBC
#include <sbc/sbc.h>
#endif

struct codec {
    codec_config_t cfg;
    codec_stats_t  stats;
#ifdef HAVE_LIBSBC
    sbc_t          sbc;
    bool           sbc_init;
#endif
};

static bc_err_t sbc_codec_init(codec_t *c) {
#ifdef HAVE_LIBSBC
    int err = sbc_init(&c->sbc, 0);
    if (err < 0) {
        LOG_ERROR("sbc_init failed: %d", err);
        return BC_ERR_CODEC;
    }

    switch (c->cfg.input_fmt.sample_rate) {
    case 44100: c->sbc.frequency = SBC_FREQ_44100; break;
    case 48000: c->sbc.frequency = SBC_FREQ_48000; break;
    case 32000: c->sbc.frequency = SBC_FREQ_32000; break;
    case 16000: c->sbc.frequency = SBC_FREQ_16000; break;
    default:
        LOG_ERROR("unsupported sample rate: %u", c->cfg.input_fmt.sample_rate);
        sbc_finish(&c->sbc);
        return BC_ERR_INVAL;
    }

    c->sbc.mode      = (c->cfg.input_fmt.channels == 2)
                     ? SBC_MODE_JOINT_STEREO : SBC_MODE_MONO;
    c->sbc.subbands  = SBC_SB_8;
    c->sbc.allocation = SBC_AM_LOUDNESS;
    c->sbc.blocks    = SBC_BLK_16;
    c->sbc.bitpool   = (c->cfg.quality > 50) ? 53 : 35;
    c->sbc_init = true;
    LOG_DEBUG("SBC encoder: %uHz ch=%u bitpool=%u",
              c->cfg.input_fmt.sample_rate,
              c->cfg.input_fmt.channels, c->sbc.bitpool);
    return BC_OK;
#else
    LOG_ERROR("built without libsbc — SBC codec unavailable");
    return BC_ERR_CODEC;
#endif
}

codec_t *codec_create(const codec_config_t *cfg) {
    codec_t *c = calloc(1, sizeof(*c));
    if (!c) return NULL;
    c->cfg = *cfg;

    bc_err_t err = BC_ERR_CODEC;
    switch (cfg->type) {
    case CODEC_SBC: err = sbc_codec_init(c); break;
    case CODEC_PCM: err = BC_OK;             break;
    default:
        LOG_ERROR("codec %s not implemented", codec_name(cfg->type));
        break;
    }

    if (err != BC_OK) {
        free(c);
        return NULL;
    }
    return c;
}

void codec_destroy(codec_t *c) {
    if (!c) return;
#ifdef HAVE_LIBSBC
    if (c->cfg.type == CODEC_SBC && c->sbc_init)
        sbc_finish(&c->sbc);
#endif
    free(c);
}

bc_err_t codec_reset(codec_t *c) {
    memset(&c->stats, 0, sizeof(c->stats));
    return BC_OK;
}

ssize_t codec_encode(codec_t *c, const void *in, size_t in_len,
                     void *out, size_t out_cap) {
    if (c->cfg.type == CODEC_PCM) {
        size_t n = (in_len < out_cap) ? in_len : out_cap;
        memcpy(out, in, n);
        c->stats.frames_encoded++;
        return (ssize_t)n;
    }

#ifdef HAVE_LIBSBC
    if (c->cfg.type == CODEC_SBC) {
        size_t written = 0, consumed = 0;
        while (in_len > consumed) {
            ssize_t enc = sbc_encode(&c->sbc,
                                     (const uint8_t *)in + consumed,
                                     in_len - consumed,
                                     (uint8_t *)out + written,
                                     out_cap - written,
                                     (ssize_t *)&consumed);
            if (enc < 0) {
                c->stats.encode_errors++;
                LOG_WARN("SBC encode error: %zd", enc);
                return BC_ERR_CODEC;
            }
            written   += (size_t)enc;
            c->stats.frames_encoded++;
        }
        return (ssize_t)written;
    }
#endif
    return (ssize_t)BC_ERR_CODEC;
}

ssize_t codec_decode(codec_t *c, const void *in, size_t in_len,
                     void *out, size_t out_cap) {
    if (c->cfg.type == CODEC_PCM) {
        size_t n = (in_len < out_cap) ? in_len : out_cap;
        memcpy(out, in, n);
        c->stats.frames_decoded++;
        return (ssize_t)n;
    }

#ifdef HAVE_LIBSBC
    if (c->cfg.type == CODEC_SBC) {
        size_t decoded = 0, consumed = 0;
        while (in_len > consumed) {
            ssize_t dec = sbc_decode(&c->sbc,
                                     (const uint8_t *)in + consumed,
                                     in_len - consumed,
                                     (uint8_t *)out + decoded,
                                     out_cap - decoded,
                                     &decoded);
            if (dec < 0) {
                c->stats.decode_errors++;
                return BC_ERR_CODEC;
            }
            consumed += (size_t)dec;
            c->stats.frames_decoded++;
        }
        return (ssize_t)decoded;
    }
#endif
    return (ssize_t)BC_ERR_CODEC;
}

const char *codec_name(codec_type_t type) {
    switch (type) {
    case CODEC_SBC:     return "SBC";
    case CODEC_AAC:     return "AAC";
    case CODEC_APTX:    return "aptX";
    case CODEC_APTX_HD: return "aptX HD";
    case CODEC_LDAC:    return "LDAC";
    case CODEC_PCM:     return "PCM";
    default:            return "UNKNOWN";
    }
}

bool codec_is_supported(codec_type_t type) {
    switch (type) {
    case CODEC_PCM: return true;
#ifdef HAVE_LIBSBC
    case CODEC_SBC: return true;
#endif
    default:        return false;
    }
}

codec_type_t codec_negotiate(const codec_type_t *local, size_t n_local,
                             const codec_type_t *remote, size_t n_remote) {
    /* Prefer highest-quality mutual codec: LDAC > aptX HD > aptX > AAC > SBC */
    static const codec_type_t pref[] = {
        CODEC_LDAC, CODEC_APTX_HD, CODEC_APTX, CODEC_AAC, CODEC_SBC
    };
    for (size_t i = 0; i < sizeof(pref)/sizeof(*pref); i++) {
        bool in_local = false, in_remote = false;
        for (size_t j = 0; j < n_local;  j++) if (local[j]  == pref[i]) in_local  = true;
        for (size_t j = 0; j < n_remote; j++) if (remote[j] == pref[i]) in_remote = true;
        if (in_local && in_remote && codec_is_supported(pref[i]))
            return pref[i];
    }
    return CODEC_SBC;
}

codec_stats_t codec_get_stats(const codec_t *c) {
    return c->stats;
}

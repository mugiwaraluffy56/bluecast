#ifdef __linux__

#include "bluecast/audio.h"
#include "bluecast/log.h"

#include <alsa/asoundlib.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    snd_pcm_t       *pcm;
    snd_pcm_uframes_t period_frames;
    snd_pcm_uframes_t buffer_frames;
} alsa_data_t;

bc_err_t platform_audio_open(audio_pipeline_t *p) {
    alsa_data_t *d = calloc(1, sizeof(*d));
    if (!d) return BC_ERR_NOMEM;

    const audio_config_t *cfg = &p->cfg;
    const char *dev = cfg->device_name[0] ? cfg->device_name : "default";

    int err = snd_pcm_open(&d->pcm, dev, SND_PCM_STREAM_PLAYBACK, 0);
    if (err < 0) {
        LOG_ERROR("snd_pcm_open(%s) failed: %s", dev, snd_strerror(err));
        free(d);
        return BC_ERR_AUDIO;
    }

    snd_pcm_hw_params_t *hw;
    snd_pcm_hw_params_alloca(&hw);
    snd_pcm_hw_params_any(d->pcm, hw);

    snd_pcm_hw_params_set_access(d->pcm, hw, SND_PCM_ACCESS_RW_INTERLEAVED);

    snd_pcm_format_t fmt;
    switch (cfg->format.bits_per_sample) {
    case 16: fmt = SND_PCM_FORMAT_S16_LE; break;
    case 24: fmt = SND_PCM_FORMAT_S24_LE; break;
    case 32: fmt = SND_PCM_FORMAT_S32_LE; break;
    default:
        LOG_ERROR("unsupported bit depth: %u", cfg->format.bits_per_sample);
        snd_pcm_close(d->pcm);
        free(d);
        return BC_ERR_INVAL;
    }
    snd_pcm_hw_params_set_format(d->pcm, hw, fmt);
    snd_pcm_hw_params_set_channels(d->pcm, hw, cfg->format.channels);

    unsigned int rate = cfg->format.sample_rate;
    snd_pcm_hw_params_set_rate_near(d->pcm, hw, &rate, NULL);

    d->buffer_frames = (snd_pcm_uframes_t)(rate * cfg->buffer_ms / 1000);
    d->period_frames = d->buffer_frames / 4;
    snd_pcm_hw_params_set_buffer_size_near(d->pcm, hw, &d->buffer_frames);
    snd_pcm_hw_params_set_period_size_near(d->pcm, hw, &d->period_frames, NULL);

    err = snd_pcm_hw_params(d->pcm, hw);
    if (err < 0) {
        LOG_ERROR("snd_pcm_hw_params failed: %s", snd_strerror(err));
        snd_pcm_close(d->pcm);
        free(d);
        return BC_ERR_AUDIO;
    }

    p->platform_data = d;
    LOG_INFO("ALSA opened: %s %uHz %uch %ubit period=%lu buf=%lu",
             dev, rate, cfg->format.channels, cfg->format.bits_per_sample,
             d->period_frames, d->buffer_frames);
    return BC_OK;
}

bc_err_t platform_audio_start(audio_pipeline_t *p) {
    alsa_data_t *d = p->platform_data;
    int err = snd_pcm_prepare(d->pcm);
    if (err < 0) {
        LOG_ERROR("snd_pcm_prepare: %s", snd_strerror(err));
        return BC_ERR_AUDIO;
    }
    return BC_OK;
}

bc_err_t platform_audio_pause(audio_pipeline_t *p) {
    alsa_data_t *d = p->platform_data;
    snd_pcm_pause(d->pcm, 1);
    return BC_OK;
}

bc_err_t platform_audio_stop(audio_pipeline_t *p) {
    alsa_data_t *d = p->platform_data;
    if (!d) return BC_OK;
    snd_pcm_drop(d->pcm);
    snd_pcm_close(d->pcm);
    free(d);
    p->platform_data = NULL;
    return BC_OK;
}

bc_err_t platform_audio_write(audio_pipeline_t *p, const void *data,
                               size_t len) {
    alsa_data_t *d = p->platform_data;
    const audio_config_t *cfg = &p->cfg;
    size_t frame_bytes = cfg->format.channels * (cfg->format.bits_per_sample / 8);
    snd_pcm_uframes_t frames = len / frame_bytes;

    const uint8_t *buf = data;
    while (frames > 0) {
        snd_pcm_sframes_t written = snd_pcm_writei(d->pcm, buf, frames);
        if (written == -EAGAIN) {
            snd_pcm_wait(d->pcm, 100);
            continue;
        }
        if (written == -EPIPE) {
            LOG_WARN("ALSA underrun, recovering");
            snd_pcm_recover(d->pcm, (int)written, 1);
            continue;
        }
        if (written < 0) {
            LOG_ERROR("snd_pcm_writei: %s", snd_strerror((int)written));
            return BC_ERR_AUDIO;
        }
        buf    += (size_t)written * frame_bytes;
        frames -= (size_t)written;
    }
    return BC_OK;
}

size_t platform_audio_writable(audio_pipeline_t *p) {
    alsa_data_t *d = p->platform_data;
    snd_pcm_sframes_t avail = snd_pcm_avail_update(d->pcm);
    if (avail < 0) return 0;
    const audio_config_t *cfg = &p->cfg;
    size_t frame_bytes = cfg->format.channels * (cfg->format.bits_per_sample / 8);
    return (size_t)avail * frame_bytes;
}

bc_err_t platform_audio_set_volume(audio_pipeline_t *p, float vol) {
    /* ALSA mixer volume control via snd_mixer_* would go here */
    (void)p; (void)vol;
    return BC_OK;
}

float platform_audio_get_volume(audio_pipeline_t *p) {
    return p->volume;
}

uint64_t platform_audio_get_latency_us(audio_pipeline_t *p) {
    alsa_data_t *d = p->platform_data;
    snd_pcm_sframes_t delay = 0;
    snd_pcm_delay(d->pcm, &delay);
    const audio_config_t *cfg = &p->cfg;
    return (uint64_t)delay * 1000000 / cfg->format.sample_rate;
}

#endif /* __linux__ */

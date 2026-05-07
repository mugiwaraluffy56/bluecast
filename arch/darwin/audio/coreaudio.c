#ifdef __APPLE__

#include "bluecast/audio.h"
#include "bluecast/ring.h"
#include "bluecast/log.h"
#include "../../audio/pipeline/pipeline_priv.h"

#include <AudioUnit/AudioUnit.h>
#include <AudioToolbox/AudioToolbox.h>
#include <CoreAudio/CoreAudio.h>

#include <stdlib.h>
#include <string.h>

typedef struct {
    AudioUnit       output_unit;
    ring_buf_t     *buf;
    uint32_t        bytes_per_frame;
    bool            running;
} coreaudio_data_t;

static OSStatus render_callback(void *inRefCon,
                                AudioUnitRenderActionFlags *ioActionFlags,
                                const AudioTimeStamp *inTimeStamp,
                                UInt32 inBusNumber,
                                UInt32 inNumberFrames,
                                AudioBufferList *ioData) {
    (void)ioActionFlags; (void)inTimeStamp; (void)inBusNumber;

    audio_pipeline_t    *p = inRefCon;
    coreaudio_data_t    *d = p->platform_data;
    UInt32               bytes = inNumberFrames * d->bytes_per_frame;

    for (UInt32 i = 0; i < ioData->mNumberBuffers; i++) {
        AudioBuffer *ab = &ioData->mBuffers[i];
        size_t n = ring_buf_read(d->buf, ab->mData, bytes);
        if (n < bytes)
            memset((uint8_t *)ab->mData + n, 0, bytes - n);
        ab->mDataByteSize = bytes;
    }
    return noErr;
}

bc_err_t platform_audio_open(audio_pipeline_t *p) {
    coreaudio_data_t *d = calloc(1, sizeof(*d));
    if (!d) return BC_ERR_NOMEM;

    const audio_config_t *cfg = &p->cfg;

    AudioComponentDescription desc = {
        .componentType         = kAudioUnitType_Output,
        .componentSubType      = kAudioUnitSubType_DefaultOutput,
        .componentManufacturer = kAudioUnitManufacturer_Apple,
    };
    AudioComponent comp = AudioComponentFindNext(NULL, &desc);
    if (!comp) {
        LOG_ERROR("CoreAudio: no default output component");
        free(d);
        return BC_ERR_AUDIO;
    }

    OSStatus err = AudioComponentInstanceNew(comp, &d->output_unit);
    if (err != noErr) {
        LOG_ERROR("AudioComponentInstanceNew: %d", (int)err);
        free(d);
        return BC_ERR_AUDIO;
    }

    AudioStreamBasicDescription fmt = {
        .mSampleRate       = cfg->format.sample_rate,
        .mFormatID         = kAudioFormatLinearPCM,
        .mFormatFlags      = kAudioFormatFlagIsSignedInteger |
                             kAudioFormatFlagIsPacked,
        .mBitsPerChannel   = cfg->format.bits_per_sample,
        .mChannelsPerFrame = cfg->format.channels,
        .mFramesPerPacket  = 1,
        .mBytesPerFrame    = (cfg->format.bits_per_sample / 8) * cfg->format.channels,
        .mBytesPerPacket   = (cfg->format.bits_per_sample / 8) * cfg->format.channels,
    };
    d->bytes_per_frame = fmt.mBytesPerFrame;

    err = AudioUnitSetProperty(d->output_unit,
                               kAudioUnitProperty_StreamFormat,
                               kAudioUnitScope_Input, 0, &fmt, sizeof(fmt));
    if (err != noErr) {
        LOG_ERROR("set stream format: %d", (int)err);
        AudioComponentInstanceDispose(d->output_unit);
        free(d);
        return BC_ERR_AUDIO;
    }

    AURenderCallbackStruct cb = { .inputProc = render_callback, .inputProcRefCon = p };
    AudioUnitSetProperty(d->output_unit, kAudioUnitProperty_SetRenderCallback,
                         kAudioUnitScope_Input, 0, &cb, sizeof(cb));

    size_t buf_bytes = (size_t)(cfg->buffer_ms) * cfg->format.sample_rate / 1000
                       * d->bytes_per_frame * 2;
    d->buf = ring_buf_create(buf_bytes);
    if (!d->buf) {
        AudioComponentInstanceDispose(d->output_unit);
        free(d);
        return BC_ERR_NOMEM;
    }

    err = AudioUnitInitialize(d->output_unit);
    if (err != noErr) {
        LOG_ERROR("AudioUnitInitialize: %d", (int)err);
        ring_buf_destroy(d->buf);
        AudioComponentInstanceDispose(d->output_unit);
        free(d);
        return BC_ERR_AUDIO;
    }

    p->platform_data = d;
    LOG_INFO("CoreAudio opened: %uHz %uch %ubit",
             cfg->format.sample_rate, cfg->format.channels,
             cfg->format.bits_per_sample);
    return BC_OK;
}

bc_err_t platform_audio_start(audio_pipeline_t *p) {
    coreaudio_data_t *d = p->platform_data;
    OSStatus err = AudioOutputUnitStart(d->output_unit);
    if (err != noErr) {
        LOG_ERROR("AudioOutputUnitStart: %d", (int)err);
        return BC_ERR_AUDIO;
    }
    d->running = true;
    return BC_OK;
}

bc_err_t platform_audio_pause(audio_pipeline_t *p) {
    coreaudio_data_t *d = p->platform_data;
    AudioOutputUnitStop(d->output_unit);
    d->running = false;
    return BC_OK;
}

bc_err_t platform_audio_stop(audio_pipeline_t *p) {
    coreaudio_data_t *d = p->platform_data;
    if (!d) return BC_OK;
    if (d->running) AudioOutputUnitStop(d->output_unit);
    AudioUnitUninitialize(d->output_unit);
    AudioComponentInstanceDispose(d->output_unit);
    ring_buf_destroy(d->buf);
    free(d);
    p->platform_data = NULL;
    return BC_OK;
}

bc_err_t platform_audio_write(audio_pipeline_t *p, const void *data, size_t len) {
    coreaudio_data_t *d = p->platform_data;
    ring_buf_write(d->buf, data, len);
    return BC_OK;
}

size_t platform_audio_writable(audio_pipeline_t *p) {
    coreaudio_data_t *d = p->platform_data;
    return ring_buf_writable(d->buf);
}

bc_err_t platform_audio_set_volume(audio_pipeline_t *p, float vol) {
    coreaudio_data_t *d = p->platform_data;
    AudioUnitSetParameter(d->output_unit, kHALOutputParam_Volume,
                          kAudioUnitScope_Output, 0, vol, 0);
    return BC_OK;
}

float platform_audio_get_volume(audio_pipeline_t *p) {
    return p->master_volume;
}

uint64_t platform_audio_get_latency_us(audio_pipeline_t *p) {
    coreaudio_data_t *d = p->platform_data;
    UInt32 frames = 0, size = sizeof(frames);
    AudioUnitGetProperty(d->output_unit, kAudioDevicePropertyBufferFrameSize,
                         kAudioUnitScope_Output, 0, &frames, &size);
    return (uint64_t)frames * 1000000 / p->cfg.format.sample_rate;
}

#endif /* __APPLE__ */

#include "bluecast/bt.h"
#include "bluecast/codec.h"
#include "bluecast/log.h"

#include <string.h>
#include <stdlib.h>

/* A2DP profile UUIDs */
#define A2DP_SOURCE_UUID "0000110A-0000-1000-8000-00805F9B34FB"
#define A2DP_SINK_UUID   "0000110B-0000-1000-8000-00805F9B34FB"

typedef enum {
    A2DP_STATE_IDLE,
    A2DP_STATE_CONFIGURED,
    A2DP_STATE_OPEN,
    A2DP_STATE_STREAMING,
    A2DP_STATE_CLOSING,
} a2dp_state_t;

typedef struct {
    bt_addr_t      addr;
    a2dp_state_t   state;
    codec_type_t   negotiated_codec;
    audio_format_t format;
    uint16_t       mtu;
    int            transport_fd;
} a2dp_conn_t;

#define MAX_A2DP_CONNS 8
static a2dp_conn_t g_conns[MAX_A2DP_CONNS];
static size_t      g_n_conns = 0;

static a2dp_conn_t *a2dp_find(const bt_addr_t addr) {
    for (size_t i = 0; i < g_n_conns; i++)
        if (memcmp(g_conns[i].addr, addr, BT_ADDR_LEN) == 0)
            return &g_conns[i];
    return NULL;
}

bc_err_t a2dp_connect(const bt_addr_t addr) {
    if (g_n_conns >= MAX_A2DP_CONNS) return BC_ERR_NOMEM;

    a2dp_conn_t *c = &g_conns[g_n_conns++];
    memcpy(c->addr, addr, BT_ADDR_LEN);
    c->state           = A2DP_STATE_IDLE;
    c->transport_fd    = -1;

    /* Codec negotiation — prefer best available */
    static const codec_type_t local[] = {
        CODEC_LDAC, CODEC_APTX_HD, CODEC_APTX, CODEC_AAC, CODEC_SBC
    };
    /* Remote capabilities would come from SDP/A2DP AVDTP SEP discovery.
     * Defaulting to SBC which is mandatory per A2DP spec. */
    static const codec_type_t remote[] = { CODEC_SBC };
    c->negotiated_codec = codec_negotiate(local, 5, remote, 1);

    /* Default format — will be refined during AVDTP capability exchange */
    c->format = (audio_format_t){
        .sample_rate      = 44100,
        .channels         = 2,
        .bits_per_sample  = 16,
    };

    LOG_INFO("A2DP connect: codec=%s fmt=%uHz/%uch/%ubit",
             codec_name(c->negotiated_codec),
             c->format.sample_rate, c->format.channels,
             c->format.bits_per_sample);

    c->state = A2DP_STATE_CONFIGURED;
    return BC_OK;
}

bc_err_t a2dp_disconnect(const bt_addr_t addr) {
    a2dp_conn_t *c = a2dp_find(addr);
    if (!c) return BC_ERR_NODEV;

    if (c->transport_fd >= 0) {
        /* close transport socket */
        c->transport_fd = -1;
    }
    c->state = A2DP_STATE_IDLE;
    LOG_INFO("A2DP disconnected");
    return BC_OK;
}

bc_err_t a2dp_start_streaming(const bt_addr_t addr) {
    a2dp_conn_t *c = a2dp_find(addr);
    if (!c || c->state != A2DP_STATE_OPEN) return BC_ERR_INVAL;
    c->state = A2DP_STATE_STREAMING;
    LOG_INFO("A2DP streaming started");
    return BC_OK;
}

bc_err_t a2dp_stop_streaming(const bt_addr_t addr) {
    a2dp_conn_t *c = a2dp_find(addr);
    if (!c) return BC_ERR_NODEV;
    if (c->state == A2DP_STATE_STREAMING)
        c->state = A2DP_STATE_OPEN;
    return BC_OK;
}

codec_type_t a2dp_get_codec(const bt_addr_t addr) {
    a2dp_conn_t *c = a2dp_find(addr);
    return c ? c->negotiated_codec : CODEC_SBC;
}

const audio_format_t *a2dp_get_format(const bt_addr_t addr) {
    a2dp_conn_t *c = a2dp_find(addr);
    return c ? &c->format : NULL;
}

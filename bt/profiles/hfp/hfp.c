#include "bluecast/bt.h"
#include "bluecast/log.h"

#include <string.h>

#define HFP_UUID "0000111E-0000-1000-8000-00805F9B34FB"

typedef enum {
    HFP_STATE_IDLE,
    HFP_STATE_SLC_CONNECTING,
    HFP_STATE_SLC_CONNECTED,
    HFP_STATE_CALL_INCOMING,
    HFP_STATE_CALL_ACTIVE,
    HFP_STATE_CALL_HELD,
} hfp_state_t;

typedef void (*hfp_call_cb_t)(hfp_state_t state, const char *number,
                               void *userdata);

static struct {
    hfp_state_t  state;
    char         number[32];
    hfp_call_cb_t call_cb;
    void         *userdata;
    float         mic_gain;
    float         spk_gain;
} g_hfp;

bc_err_t hfp_init(hfp_call_cb_t cb, void *userdata) {
    memset(&g_hfp, 0, sizeof(g_hfp));
    g_hfp.call_cb  = cb;
    g_hfp.userdata = userdata;
    g_hfp.mic_gain = 0.8f;
    g_hfp.spk_gain = 1.0f;
    LOG_DEBUG("HFP initialized");
    return BC_OK;
}

bc_err_t hfp_connect_slc(const bt_addr_t addr) {
    (void)addr;
    g_hfp.state = HFP_STATE_SLC_CONNECTING;
    LOG_INFO("HFP: establishing SLC");
    return BC_OK;
}

bc_err_t hfp_answer(void) {
    if (g_hfp.state != HFP_STATE_CALL_INCOMING) return BC_ERR_INVAL;
    g_hfp.state = HFP_STATE_CALL_ACTIVE;
    LOG_INFO("HFP: call answered");
    return BC_OK;
}

bc_err_t hfp_reject(void) {
    g_hfp.state = HFP_STATE_IDLE;
    LOG_INFO("HFP: call rejected");
    return BC_OK;
}

bc_err_t hfp_hangup(void) {
    g_hfp.state = HFP_STATE_SLC_CONNECTED;
    LOG_INFO("HFP: call ended");
    return BC_OK;
}

bc_err_t hfp_dial(const char *number) {
    strncpy(g_hfp.number, number, sizeof(g_hfp.number) - 1);
    LOG_INFO("HFP: dialing %s", number);
    return BC_OK;
}

void hfp_on_incoming_call(const char *number) {
    strncpy(g_hfp.number, number, sizeof(g_hfp.number) - 1);
    g_hfp.state = HFP_STATE_CALL_INCOMING;
    LOG_INFO("HFP: incoming call from %s", number);
    if (g_hfp.call_cb)
        g_hfp.call_cb(HFP_STATE_CALL_INCOMING, number, g_hfp.userdata);
}

bc_err_t hfp_set_mic_gain(float gain)  { g_hfp.mic_gain = gain; return BC_OK; }
bc_err_t hfp_set_spk_gain(float gain)  { g_hfp.spk_gain = gain; return BC_OK; }
hfp_state_t hfp_get_state(void)        { return g_hfp.state; }

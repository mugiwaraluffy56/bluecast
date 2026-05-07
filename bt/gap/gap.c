#include "bluecast/bt.h"
#include "bluecast/log.h"

#include <string.h>
#include <stdlib.h>
#include <stdio.h>

/* GAP — Generic Access Profile: discovery, pairing, bonding */

typedef enum {
    GAP_IO_CAP_DISPLAY_ONLY     = 0,
    GAP_IO_CAP_DISPLAY_YES_NO   = 1,
    GAP_IO_CAP_KEYBOARD_ONLY    = 2,
    GAP_IO_CAP_NO_INPUT_NO_OUT  = 3,
    GAP_IO_CAP_KEYBOARD_DISPLAY = 4,
} gap_io_cap_t;

typedef void (*gap_passkey_cb_t)(const bt_addr_t addr, uint32_t passkey,
                                 void *userdata);
typedef void (*gap_pair_done_cb_t)(const bt_addr_t addr, bc_err_t result,
                                   void *userdata);

static struct {
    gap_io_cap_t     io_cap;
    gap_passkey_cb_t passkey_cb;
    gap_pair_done_cb_t pair_done_cb;
    void            *userdata;
    char             local_name[64];
    bool             discoverable;
    bool             connectable;
} g_gap;

bc_err_t gap_init(gap_io_cap_t io_cap, const char *local_name,
                  gap_passkey_cb_t passkey_cb,
                  gap_pair_done_cb_t pair_done_cb, void *userdata) {
    memset(&g_gap, 0, sizeof(g_gap));
    g_gap.io_cap       = io_cap;
    g_gap.passkey_cb   = passkey_cb;
    g_gap.pair_done_cb = pair_done_cb;
    g_gap.userdata     = userdata;
    g_gap.connectable  = true;

    if (local_name)
        strncpy(g_gap.local_name, local_name, sizeof(g_gap.local_name) - 1);

    LOG_INFO("GAP initialized: name=\"%s\" io_cap=%d", g_gap.local_name, io_cap);
    return BC_OK;
}

bc_err_t gap_set_discoverable(bool on) {
    g_gap.discoverable = on;
    LOG_DEBUG("GAP: discoverable=%s", on ? "yes" : "no");
    return BC_OK;
}

bc_err_t gap_set_connectable(bool on) {
    g_gap.connectable = on;
    LOG_DEBUG("GAP: connectable=%s", on ? "yes" : "no");
    return BC_OK;
}

void gap_on_passkey_request(const bt_addr_t addr, uint32_t passkey) {
    char buf[18];
    bt_addr_to_str(addr, buf, sizeof(buf));
    LOG_INFO("GAP: passkey request from %s: %06u", buf, passkey);
    if (g_gap.passkey_cb)
        g_gap.passkey_cb(addr, passkey, g_gap.userdata);
}

void gap_on_pair_complete(const bt_addr_t addr, bool success) {
    char buf[18];
    bt_addr_to_str(addr, buf, sizeof(buf));
    LOG_INFO("GAP: pairing with %s %s", buf, success ? "succeeded" : "failed");
    if (g_gap.pair_done_cb)
        g_gap.pair_done_cb(addr, success ? BC_OK : BC_ERR_CONNECT,
                           g_gap.userdata);
}

#pragma once

#include "types.h"

typedef struct {
    bt_addr_t addr;
    char      name[BT_NAME_MAX];
    int       rssi;
    bool      paired;
    bool      a2dp_sink;
    bool      a2dp_source;
    bool      hfp;
} bt_device_t;

typedef struct {
    bt_addr_t   addr;
    bt_state_t  state;
    char        name[BT_NAME_MAX];
} bt_conn_t;

typedef void (*bt_scan_cb_t)(const bt_device_t *dev, void *userdata);
typedef void (*bt_conn_cb_t)(const bt_conn_t *conn, bt_state_t prev, void *userdata);
typedef void (*bt_audio_ready_cb_t)(bt_conn_t *conn, void *userdata);

typedef struct {
    bt_scan_cb_t        on_device_found;
    bt_conn_cb_t        on_conn_state;
    bt_audio_ready_cb_t on_audio_ready;
    void               *userdata;
} bt_callbacks_t;

bc_err_t bt_init(const bt_callbacks_t *cbs);
void     bt_deinit(void);

bc_err_t bt_adapter_enable(void);
bc_err_t bt_adapter_disable(void);
bool     bt_adapter_is_enabled(void);

bc_err_t bt_scan_start(uint32_t timeout_ms);
bc_err_t bt_scan_stop(void);
bool     bt_scan_is_active(void);

bc_err_t bt_connect(const bt_addr_t addr);
bc_err_t bt_disconnect(const bt_addr_t addr);
bc_err_t bt_pair(const bt_addr_t addr);
bc_err_t bt_unpair(const bt_addr_t addr);

bt_state_t bt_get_state(const bt_addr_t addr);
bc_err_t   bt_get_device(const bt_addr_t addr, bt_device_t *out);

void     bt_addr_to_str(const bt_addr_t addr, char *out, size_t len);
bc_err_t bt_str_to_addr(const char *str, bt_addr_t addr);

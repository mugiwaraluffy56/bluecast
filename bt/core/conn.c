#include "bluecast/bt.h"
#include "bluecast/log.h"

#include <string.h>
#include <stdio.h>
#include <pthread.h>

#define MAX_DEVICES 64

typedef struct {
    bt_device_t  dev;
    bt_state_t   state;
    bool         active;
} bt_entry_t;

static struct {
    bt_callbacks_t cbs;
    bt_entry_t     devices[MAX_DEVICES];
    size_t         n_devices;
    bool           scanning;
    bool           adapter_on;
    pthread_mutex_t mu;
} g_bt;

/* Implemented per-platform in drivers/bt/{bluez,corebluetooth} */
extern bc_err_t platform_bt_init(const bt_callbacks_t *cbs);
extern void     platform_bt_deinit(void);
extern bc_err_t platform_bt_adapter_enable(void);
extern bc_err_t platform_bt_adapter_disable(void);
extern bc_err_t platform_bt_scan_start(uint32_t timeout_ms);
extern bc_err_t platform_bt_scan_stop(void);
extern bc_err_t platform_bt_connect(const bt_addr_t addr);
extern bc_err_t platform_bt_disconnect(const bt_addr_t addr);
extern bc_err_t platform_bt_pair(const bt_addr_t addr);
extern bc_err_t platform_bt_unpair(const bt_addr_t addr);

bc_err_t bt_init(const bt_callbacks_t *cbs) {
    memset(&g_bt, 0, sizeof(g_bt));
    if (cbs) g_bt.cbs = *cbs;
    pthread_mutex_init(&g_bt.mu, NULL);

    bc_err_t err = platform_bt_init(cbs);
    if (err != BC_OK) {
        LOG_ERROR("platform BT init failed: %s", bc_strerror(err));
        return err;
    }
    LOG_INFO("BT subsystem initialized");
    return BC_OK;
}

void bt_deinit(void) {
    platform_bt_deinit();
    pthread_mutex_destroy(&g_bt.mu);
    LOG_INFO("BT subsystem deinitialized");
}

bc_err_t bt_adapter_enable(void) {
    bc_err_t err = platform_bt_adapter_enable();
    if (err == BC_OK) g_bt.adapter_on = true;
    return err;
}

bc_err_t bt_adapter_disable(void) {
    bc_err_t err = platform_bt_adapter_disable();
    if (err == BC_OK) g_bt.adapter_on = false;
    return err;
}

bool bt_adapter_is_enabled(void) {
    return g_bt.adapter_on;
}

bc_err_t bt_scan_start(uint32_t timeout_ms) {
    if (!g_bt.adapter_on) return BC_ERR_INIT;
    if (g_bt.scanning)    return BC_OK;

    bc_err_t err = platform_bt_scan_start(timeout_ms);
    if (err == BC_OK) {
        g_bt.scanning = true;
        LOG_INFO("BT scan started (timeout=%ums)", timeout_ms);
    }
    return err;
}

bc_err_t bt_scan_stop(void) {
    if (!g_bt.scanning) return BC_OK;
    bc_err_t err = platform_bt_scan_stop();
    if (err == BC_OK) {
        g_bt.scanning = false;
        LOG_INFO("BT scan stopped");
    }
    return err;
}

bool bt_scan_is_active(void) { return g_bt.scanning; }

static bt_entry_t *find_entry(const bt_addr_t addr) {
    for (size_t i = 0; i < g_bt.n_devices; i++) {
        if (memcmp(g_bt.devices[i].dev.addr, addr, BT_ADDR_LEN) == 0)
            return &g_bt.devices[i];
    }
    return NULL;
}

bc_err_t bt_connect(const bt_addr_t addr) {
    pthread_mutex_lock(&g_bt.mu);
    bt_entry_t *e = find_entry(addr);
    if (!e) {
        pthread_mutex_unlock(&g_bt.mu);
        return BC_ERR_NODEV;
    }
    if (e->state == BT_STATE_CONNECTED || e->state == BT_STATE_STREAMING) {
        pthread_mutex_unlock(&g_bt.mu);
        return BC_OK;
    }
    bt_state_t prev = e->state;
    e->state = BT_STATE_CONNECTING;
    pthread_mutex_unlock(&g_bt.mu);

    char addr_str[18];
    bt_addr_to_str(addr, addr_str, sizeof(addr_str));
    LOG_INFO("connecting to %s (%s)", e->dev.name, addr_str);

    bc_err_t err = platform_bt_connect(addr);
    if (err != BC_OK) {
        pthread_mutex_lock(&g_bt.mu);
        e->state = prev;
        pthread_mutex_unlock(&g_bt.mu);
        LOG_ERROR("connect failed: %s", bc_strerror(err));
    }
    return err;
}

bc_err_t bt_disconnect(const bt_addr_t addr) {
    bc_err_t err = platform_bt_disconnect(addr);
    if (err == BC_OK)
        LOG_INFO("disconnected");
    return err;
}

bc_err_t bt_pair(const bt_addr_t addr)   { return platform_bt_pair(addr); }
bc_err_t bt_unpair(const bt_addr_t addr) { return platform_bt_unpair(addr); }

bt_state_t bt_get_state(const bt_addr_t addr) {
    pthread_mutex_lock(&g_bt.mu);
    bt_entry_t *e = find_entry(addr);
    bt_state_t s = e ? e->state : BT_STATE_DISCONNECTED;
    pthread_mutex_unlock(&g_bt.mu);
    return s;
}

bc_err_t bt_get_device(const bt_addr_t addr, bt_device_t *out) {
    pthread_mutex_lock(&g_bt.mu);
    bt_entry_t *e = find_entry(addr);
    if (!e) {
        pthread_mutex_unlock(&g_bt.mu);
        return BC_ERR_NODEV;
    }
    *out = e->dev;
    pthread_mutex_unlock(&g_bt.mu);
    return BC_OK;
}

void bt_addr_to_str(const bt_addr_t addr, char *out, size_t len) {
    snprintf(out, len, "%02X:%02X:%02X:%02X:%02X:%02X",
             addr[0], addr[1], addr[2], addr[3], addr[4], addr[5]);
}

bc_err_t bt_str_to_addr(const char *str, bt_addr_t addr) {
    unsigned int b[6];
    if (sscanf(str, "%02X:%02X:%02X:%02X:%02X:%02X",
               &b[0], &b[1], &b[2], &b[3], &b[4], &b[5]) != 6)
        return BC_ERR_INVAL;
    for (int i = 0; i < 6; i++) addr[i] = (uint8_t)b[i];
    return BC_OK;
}

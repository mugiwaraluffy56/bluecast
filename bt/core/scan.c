#include "bluecast/bt.h"
#include "bluecast/log.h"

#include <pthread.h>
#include <time.h>
#include <string.h>
#include <stdlib.h>

#define SCAN_CACHE_TTL_SEC 60
#define SCAN_MAX_CACHE     256

typedef struct {
    bt_device_t dev;
    time_t      last_seen;
    uint32_t    seen_count;
} scan_cache_entry_t;

static struct {
    scan_cache_entry_t entries[SCAN_MAX_CACHE];
    size_t             count;
    pthread_mutex_t    mu;
    bt_scan_cb_t       cb;
    void              *userdata;
    bool               active;
} g_scan;

void bt_scan_init(void) {
    memset(&g_scan, 0, sizeof(g_scan));
    pthread_mutex_init(&g_scan.mu, NULL);
}

void bt_scan_deinit(void) {
    pthread_mutex_destroy(&g_scan.mu);
}

void bt_scan_set_callback(bt_scan_cb_t cb, void *userdata) {
    g_scan.cb       = cb;
    g_scan.userdata = userdata;
}

static scan_cache_entry_t *scan_find(const bt_addr_t addr) {
    for (size_t i = 0; i < g_scan.count; i++) {
        if (memcmp(g_scan.entries[i].dev.addr, addr, BT_ADDR_LEN) == 0)
            return &g_scan.entries[i];
    }
    return NULL;
}

static void scan_evict_stale(void) {
    time_t now = time(NULL);
    size_t i = 0;
    while (i < g_scan.count) {
        if (now - g_scan.entries[i].last_seen > SCAN_CACHE_TTL_SEC) {
            g_scan.entries[i] = g_scan.entries[--g_scan.count];
        } else {
            i++;
        }
    }
}

/* Called by platform drivers when a device advertisement is received */
void bt_scan_on_advertisement(const bt_device_t *dev) {
    pthread_mutex_lock(&g_scan.mu);

    scan_cache_entry_t *e = scan_find(dev->addr);
    bool is_new = (e == NULL);

    if (is_new) {
        if (g_scan.count >= SCAN_MAX_CACHE)
            scan_evict_stale();
        if (g_scan.count < SCAN_MAX_CACHE) {
            e = &g_scan.entries[g_scan.count++];
            e->seen_count = 0;
        } else {
            pthread_mutex_unlock(&g_scan.mu);
            return;
        }
    }

    e->dev       = *dev;
    e->last_seen = time(NULL);
    e->seen_count++;

    bt_scan_cb_t cb   = g_scan.cb;
    void        *data = g_scan.userdata;
    pthread_mutex_unlock(&g_scan.mu);

    if (cb && is_new)
        cb(dev, data);
}

size_t bt_scan_get_results(bt_device_t *out, size_t max) {
    pthread_mutex_lock(&g_scan.mu);
    size_t n = g_scan.count < max ? g_scan.count : max;
    for (size_t i = 0; i < n; i++)
        out[i] = g_scan.entries[i].dev;
    pthread_mutex_unlock(&g_scan.mu);
    return n;
}

void bt_scan_clear_cache(void) {
    pthread_mutex_lock(&g_scan.mu);
    g_scan.count = 0;
    pthread_mutex_unlock(&g_scan.mu);
}

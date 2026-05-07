#include "bluecast/bt.h"
#include "bluecast/log.h"

#include <string.h>
#include <pthread.h>

#define MAX_ADAPTERS 4

typedef struct {
    char   path[256];
    char   name[64];
    char   address[18];
    bool   powered;
    bool   discoverable;
    bool   pairable;
    bool   active;
} bt_adapter_t;

static struct {
    bt_adapter_t adapters[MAX_ADAPTERS];
    size_t       n_adapters;
    int          default_idx;
    pthread_mutex_t mu;
} g_adp;

void bt_adapter_init(void) {
    memset(&g_adp, 0, sizeof(g_adp));
    pthread_mutex_init(&g_adp.mu, NULL);
    g_adp.default_idx = -1;
}

void bt_adapter_deinit(void) {
    pthread_mutex_destroy(&g_adp.mu);
}

int bt_adapter_register(const char *path, const char *address, const char *name) {
    pthread_mutex_lock(&g_adp.mu);
    if (g_adp.n_adapters >= MAX_ADAPTERS) {
        pthread_mutex_unlock(&g_adp.mu);
        return -1;
    }
    bt_adapter_t *a = &g_adp.adapters[g_adp.n_adapters];
    strncpy(a->path,    path,    sizeof(a->path) - 1);
    strncpy(a->address, address, sizeof(a->address) - 1);
    strncpy(a->name,    name,    sizeof(a->name) - 1);
    a->active = true;

    if (g_adp.default_idx < 0)
        g_adp.default_idx = (int)g_adp.n_adapters;

    int idx = (int)g_adp.n_adapters++;
    pthread_mutex_unlock(&g_adp.mu);

    LOG_INFO("adapter registered: %s [%s]", name, address);
    return idx;
}

void bt_adapter_unregister(const char *path) {
    pthread_mutex_lock(&g_adp.mu);
    for (size_t i = 0; i < g_adp.n_adapters; i++) {
        if (strcmp(g_adp.adapters[i].path, path) == 0) {
            g_adp.adapters[i].active = false;
            LOG_INFO("adapter removed: %s", path);
            break;
        }
    }
    pthread_mutex_unlock(&g_adp.mu);
}

const char *bt_adapter_default_path(void) {
    if (g_adp.default_idx < 0) return NULL;
    return g_adp.adapters[g_adp.default_idx].path;
}

void bt_adapter_set_powered(const char *path, bool powered) {
    pthread_mutex_lock(&g_adp.mu);
    for (size_t i = 0; i < g_adp.n_adapters; i++) {
        if (strcmp(g_adp.adapters[i].path, path) == 0) {
            g_adp.adapters[i].powered = powered;
            LOG_DEBUG("adapter %s powered=%s", path, powered ? "on" : "off");
            break;
        }
    }
    pthread_mutex_unlock(&g_adp.mu);
}

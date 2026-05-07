#include "bluecast/bluecast.h"
#include "bluecast/log.h"
#include "bluecast/config.h"

static bc_config_t *g_cfg = NULL;

bc_err_t bluecast_init(const char *config_path) {
    g_cfg = bc_config_load(config_path);
    if (!g_cfg) return BC_ERR_NOMEM;

    bc_config_data_t *d = bc_config_get(g_cfg);

    log_level_t lvl = LOG_INFO;
    if (d->log_level[0]) {
        if      (!__builtin_strcmp(d->log_level, "debug")) lvl = LOG_DEBUG;
        else if (!__builtin_strcmp(d->log_level, "warn"))  lvl = LOG_WARN;
        else if (!__builtin_strcmp(d->log_level, "error")) lvl = LOG_ERROR;
    }
    log_set_level(lvl);

    bt_callbacks_t cbs = {0};
    bc_err_t err = bt_init(&cbs);
    if (err != BC_OK) return err;

    err = bt_adapter_enable();
    if (err != BC_OK) {
        bt_deinit();
        return err;
    }

    LOG_INFO("bluecast %s initialized", BLUECAST_VERSION_STR);
    return BC_OK;
}

void bluecast_deinit(void) {
    bt_deinit();
    if (g_cfg) {
        bc_config_free(g_cfg);
        g_cfg = NULL;
    }
    LOG_INFO("bluecast deinitialized");
}

const char *bluecast_version(void) {
    return BLUECAST_VERSION_STR;
}

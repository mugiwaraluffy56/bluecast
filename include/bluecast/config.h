#pragma once

#include "types.h"

typedef struct bc_config bc_config_t;

typedef struct {
    char    device[64];
    uint8_t quality;
    bool    auto_connect;
    bool    a2dp_only;
} bc_bt_config_t;

typedef struct {
    char     backend[32];
    char     device[64];
    uint32_t sample_rate;
    uint8_t  channels;
    uint8_t  bits_per_sample;
    uint32_t buffer_ms;
    float    volume;
} bc_audio_config_t;

typedef struct {
    char socket_path[128];
    bool enable_dbus;
    char dbus_name[128];
} bc_ipc_config_t;

typedef struct {
    char       log_level[16];
    char       log_file[256];
    bc_bt_config_t    bt;
    bc_audio_config_t audio;
    bc_ipc_config_t   ipc;
} bc_config_data_t;

bc_config_t      *bc_config_load(const char *path);
bc_config_t      *bc_config_defaults(void);
void              bc_config_free(bc_config_t *cfg);

bc_config_data_t *bc_config_get(bc_config_t *cfg);
bc_err_t          bc_config_save(const bc_config_t *cfg, const char *path);
bc_err_t          bc_config_set_str(bc_config_t *cfg, const char *key, const char *val);
const char       *bc_config_get_str(const bc_config_t *cfg, const char *key);

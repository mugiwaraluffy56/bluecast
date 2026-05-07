#include "bluecast/config.h"
#include "bluecast/log.h"

#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <ctype.h>

struct bc_config {
    bc_config_data_t data;
    /* Key-value store for raw parsed values */
    char   keys[128][64];
    char   vals[128][256];
    size_t n_kv;
};

static bc_config_t *config_alloc_defaults(void) {
    bc_config_t *c = calloc(1, sizeof(*c));
    if (!c) return NULL;

    /* Sensible defaults */
    strncpy(c->data.log_level, "info", sizeof(c->data.log_level) - 1);
    c->data.bt.quality       = 75;
    c->data.bt.auto_connect  = true;
    c->data.audio.sample_rate       = 44100;
    c->data.audio.channels          = 2;
    c->data.audio.bits_per_sample   = 16;
    c->data.audio.buffer_ms         = 200;
    c->data.audio.volume            = 1.0f;
    strncpy(c->data.audio.backend, "auto", sizeof(c->data.audio.backend) - 1);
    strncpy(c->data.ipc.socket_path, "/tmp/bluecast.sock",
            sizeof(c->data.ipc.socket_path) - 1);
    c->data.ipc.enable_dbus = true;
    strncpy(c->data.ipc.dbus_name, "org.bluecast",
            sizeof(c->data.ipc.dbus_name) - 1);
    return c;
}

bc_config_t *bc_config_defaults(void) {
    return config_alloc_defaults();
}

static void trim(char *s) {
    char *end = s + strlen(s);
    while (end > s && isspace((unsigned char)*(end - 1))) *--end = '\0';
    while (isspace((unsigned char)*s)) memmove(s, s + 1, strlen(s));
}

bc_config_t *bc_config_load(const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) {
        LOG_WARN("config: cannot open %s, using defaults", path);
        return bc_config_defaults();
    }

    bc_config_t *c = config_alloc_defaults();
    if (!c) { fclose(f); return NULL; }

    char line[512];
    while (fgets(line, sizeof(line), f)) {
        /* Strip comments and blank lines */
        char *hash = strchr(line, '#');
        if (hash) *hash = '\0';
        trim(line);
        if (!*line) continue;

        char *eq = strchr(line, '=');
        if (!eq) continue;

        *eq = '\0';
        char *key = line;
        char *val = eq + 1;
        trim(key);
        trim(val);

        bc_config_set_str(c, key, val);
    }
    fclose(f);
    LOG_INFO("config loaded: %s", path);
    return c;
}

void bc_config_free(bc_config_t *cfg) { free(cfg); }

bc_config_data_t *bc_config_get(bc_config_t *cfg) { return &cfg->data; }

bc_err_t bc_config_set_str(bc_config_t *cfg, const char *key, const char *val) {
    /* Store raw kv */
    if (cfg->n_kv < 128) {
        strncpy(cfg->keys[cfg->n_kv], key, 63);
        strncpy(cfg->vals[cfg->n_kv], val, 255);
        cfg->n_kv++;
    }

    /* Apply to structured data */
    if      (!strcmp(key, "log.level"))
        strncpy(cfg->data.log_level, val, sizeof(cfg->data.log_level) - 1);
    else if (!strcmp(key, "bt.auto_connect"))
        cfg->data.bt.auto_connect = !strcmp(val, "true") || !strcmp(val, "1");
    else if (!strcmp(key, "bt.quality"))
        cfg->data.bt.quality = (uint8_t)atoi(val);
    else if (!strcmp(key, "audio.backend"))
        strncpy(cfg->data.audio.backend, val, sizeof(cfg->data.audio.backend) - 1);
    else if (!strcmp(key, "audio.sample_rate"))
        cfg->data.audio.sample_rate = (uint32_t)atoi(val);
    else if (!strcmp(key, "audio.channels"))
        cfg->data.audio.channels = (uint8_t)atoi(val);
    else if (!strcmp(key, "audio.buffer_ms"))
        cfg->data.audio.buffer_ms = (uint32_t)atoi(val);
    else if (!strcmp(key, "audio.volume"))
        cfg->data.audio.volume = strtof(val, NULL);
    else if (!strcmp(key, "ipc.socket"))
        strncpy(cfg->data.ipc.socket_path, val, sizeof(cfg->data.ipc.socket_path) - 1);
    else if (!strcmp(key, "ipc.dbus"))
        cfg->data.ipc.enable_dbus = !strcmp(val, "true") || !strcmp(val, "1");

    return BC_OK;
}

const char *bc_config_get_str(const bc_config_t *cfg, const char *key) {
    for (size_t i = 0; i < cfg->n_kv; i++)
        if (!strcmp(cfg->keys[i], key)) return cfg->vals[i];
    return NULL;
}

bc_err_t bc_config_save(const bc_config_t *cfg, const char *path) {
    FILE *f = fopen(path, "w");
    if (!f) return BC_ERR_IO;

    fprintf(f, "# bluecast configuration\n\n");
    fprintf(f, "log.level = %s\n", cfg->data.log_level);
    fprintf(f, "\n[bt]\n");
    fprintf(f, "bt.auto_connect = %s\n", cfg->data.bt.auto_connect ? "true" : "false");
    fprintf(f, "bt.quality = %u\n", cfg->data.bt.quality);
    fprintf(f, "\n[audio]\n");
    fprintf(f, "audio.backend = %s\n", cfg->data.audio.backend);
    fprintf(f, "audio.sample_rate = %u\n", cfg->data.audio.sample_rate);
    fprintf(f, "audio.channels = %u\n", cfg->data.audio.channels);
    fprintf(f, "audio.buffer_ms = %u\n", cfg->data.audio.buffer_ms);
    fprintf(f, "audio.volume = %.2f\n", (double)cfg->data.audio.volume);
    fprintf(f, "\n[ipc]\n");
    fprintf(f, "ipc.socket = %s\n", cfg->data.ipc.socket_path);
    fprintf(f, "ipc.dbus = %s\n", cfg->data.ipc.enable_dbus ? "true" : "false");

    fclose(f);
    LOG_INFO("config saved: %s", path);
    return BC_OK;
}

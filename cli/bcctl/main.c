#include "bluecast/bt.h"
#include "bluecast/audio.h"
#include "bluecast/codec.h"
#include "bluecast/log.h"
#include "bluecast/types.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <getopt.h>

#define VERSION "0.1.0"

static volatile bool g_running = true;
static audio_pipeline_t *g_pipeline = NULL;

static void on_signal(int sig) { (void)sig; g_running = false; }

/* ── BT callbacks ─────────────────────────────────────────────────────────── */

static void on_device_found(const bt_device_t *dev, void *ud) {
    (void)ud;
    char addr[18];
    bt_addr_to_str(dev->addr, addr, sizeof(addr));
    printf("  %-18s  %-36s  rssi=%-4d  %s\n",
           addr,
           dev->name[0] ? dev->name : "(unknown)",
           dev->rssi,
           dev->a2dp_sink ? "[A2DP]" : "");
}

static void on_conn_state(const bt_conn_t *conn, bt_state_t prev,
                          void *ud) {
    (void)prev; (void)ud;
    const char *states[] = {
        "disconnected", "connecting", "connected",
        "streaming", "disconnecting"
    };
    char addr[18];
    bt_addr_to_str(conn->addr, addr, sizeof(addr));
    printf("  [%s] %s -> %s\n", addr, conn->name, states[conn->state]);
}

/* ── Audio callbacks ──────────────────────────────────────────────────────── */

static void on_audio_state(audio_state_t state, void *ud) {
    (void)ud;
    const char *s[] = { "idle", "open", "running", "paused", "error" };
    printf("  audio: %s\n", s[state]);
}

static void on_sink_change(const bt_addr_t addr, bool added, void *ud) {
    (void)ud;
    char a[18];
    bt_addr_to_str(addr, a, sizeof(a));
    printf("  sink %s: %s\n", a, added ? "added" : "removed");
}

static void on_drop(const bt_addr_t addr, uint32_t count, void *ud) {
    (void)ud;
    char a[18];
    bt_addr_to_str(addr, a, sizeof(a));
    if (count % 100 == 0)
        fprintf(stderr, "  warn: %s drop#%u\n", a, count);
}

/* ── Commands ─────────────────────────────────────────────────────────────── */

static void cmd_scan(int secs) {
    printf("scanning %ds...\n", secs);
    printf("  %-18s  %-36s  %-8s  %s\n",
           "ADDRESS", "NAME", "RSSI", "PROFILE");
    bt_scan_start((uint32_t)secs * 1000);
    sleep(secs);
    bt_scan_stop();
    printf("scan complete.\n");
}

static audio_pipeline_t *ensure_pipeline(void) {
    if (g_pipeline) return g_pipeline;

    audio_config_t acfg = {
        .backend    = AUDIO_BACKEND_AUTO,
        .format     = { .sample_rate = 44100, .channels = 2,
                        .bits_per_sample = 16 },
        .buffer_ms  = 200,
        .latency_ms = 50,
    };
    audio_callbacks_t acbs = {
        .on_state       = on_audio_state,
        .on_sink_change = on_sink_change,
        .on_drop        = on_drop,
    };
    g_pipeline = audio_pipeline_create(&acfg, &acbs);
    if (!g_pipeline) {
        fprintf(stderr, "failed to create audio pipeline\n");
        return NULL;
    }
    if (audio_pipeline_open(g_pipeline) != BC_OK) {
        fprintf(stderr, "failed to open audio pipeline\n");
        audio_pipeline_destroy(g_pipeline);
        g_pipeline = NULL;
        return NULL;
    }
    return g_pipeline;
}

static void cmd_add(const char *addr_str, const char *codec_str) {
    bt_addr_t addr;
    if (bt_str_to_addr(addr_str, addr) != BC_OK) {
        fprintf(stderr, "invalid address: %s\n", addr_str);
        return;
    }

    codec_type_t codec = CODEC_SBC;
    if (codec_str) {
        if      (!strcasecmp(codec_str, "aac"))    codec = CODEC_AAC;
        else if (!strcasecmp(codec_str, "aptx"))   codec = CODEC_APTX;
        else if (!strcasecmp(codec_str, "aptxhd")) codec = CODEC_APTX_HD;
        else if (!strcasecmp(codec_str, "ldac"))   codec = CODEC_LDAC;
        else if (!strcasecmp(codec_str, "pcm"))    codec = CODEC_PCM;
    }

    printf("connecting to %s (codec=%s)...\n", addr_str, codec_name(codec));
    bc_err_t err = bt_connect(addr);
    if (err != BC_OK) {
        fprintf(stderr, "connect failed: %s\n", bc_strerror(err));
        return;
    }
    sleep(2);

    audio_pipeline_t *p = ensure_pipeline();
    if (!p) return;

    static bt_conn_t conn;
    memcpy(conn.addr, addr, BT_ADDR_LEN);
    strncpy(conn.name, addr_str, BT_NAME_MAX - 1);
    conn.state = BT_STATE_CONNECTED;

    err = audio_pipeline_add_sink(p, &conn, -1, codec);
    if (err != BC_OK) {
        fprintf(stderr, "add sink failed: %s\n", bc_strerror(err));
        return;
    }
    if (audio_pipeline_sink_count(p) == 1)
        audio_pipeline_start(p);

    printf("sink added. active sinks: %zu\n", audio_pipeline_sink_count(p));
}

static void cmd_remove(const char *addr_str) {
    bt_addr_t addr;
    if (bt_str_to_addr(addr_str, addr) != BC_OK) {
        fprintf(stderr, "invalid address: %s\n", addr_str);
        return;
    }
    if (!g_pipeline) { fprintf(stderr, "no active pipeline\n"); return; }

    bc_err_t err = audio_pipeline_remove_sink(g_pipeline, addr);
    if (err != BC_OK) {
        fprintf(stderr, "remove failed: %s\n", bc_strerror(err));
        return;
    }
    bt_disconnect(addr);
    printf("removed. active sinks: %zu\n",
           audio_pipeline_sink_count(g_pipeline));

    if (audio_pipeline_sink_count(g_pipeline) == 0)
        printf("no sinks left — pipeline idle.\n");
}

static void cmd_status(void) {
    if (!g_pipeline || audio_pipeline_sink_count(g_pipeline) == 0) {
        printf("no active sinks.\n");
        return;
    }
    audio_sink_stats_t stats[AUDIO_MAX_SINKS];
    size_t count = AUDIO_MAX_SINKS;
    audio_pipeline_get_sink_stats(g_pipeline, stats, &count);

    printf("active sinks: %zu\n\n", count);
    printf("  %-18s  %-28s  %-6s  %-10s  %-6s\n",
           "ADDRESS", "NAME", "CODEC", "SENT(MB)", "DROPS");
    for (size_t i = 0; i < count; i++) {
        char addr[18];
        bt_addr_to_str(stats[i].addr, addr, sizeof(addr));
        printf("  %-18s  %-28s  %-6s  %-10.2f  %u\n",
               addr, stats[i].name,
               codec_name(stats[i].codec),
               (double)stats[i].bytes_sent / (1024.0 * 1024.0),
               stats[i].drop_count);
    }
}

static void cmd_volume(const char *addr_str, float vol) {
    if (!g_pipeline) { fprintf(stderr, "no active pipeline\n"); return; }
    if (!addr_str || !strcmp(addr_str, "all")) {
        audio_pipeline_set_volume(g_pipeline, vol);
        printf("master volume: %.0f%%\n", vol * 100.0f);
    } else {
        bt_addr_t addr;
        if (bt_str_to_addr(addr_str, addr) != BC_OK) {
            fprintf(stderr, "invalid address: %s\n", addr_str); return;
        }
        bc_err_t err = audio_pipeline_set_sink_volume(g_pipeline, addr, vol);
        if (err != BC_OK)
            fprintf(stderr, "set volume: %s\n", bc_strerror(err));
        else
            printf("sink %s volume: %.0f%%\n", addr_str, vol * 100.0f);
    }
}

static void print_usage(const char *prog) {
    printf("bluecast %s — multi-device Bluetooth audio gateway\n\n", VERSION);
    printf("usage: %s [options] <command> [args]\n\n", prog);
    printf("commands:\n");
    printf("  scan [secs]              scan for A2DP devices (default 10s)\n");
    printf("  add <addr> [codec]       add BT device as audio output sink\n");
    printf("  remove <addr>            remove sink and disconnect\n");
    printf("  status                   show active sinks and stats\n");
    printf("  volume [addr|all] <0-100>  set volume per-sink or master\n");
    printf("  version                  print version\n\n");
    printf("codecs: sbc (default), aac, aptx, aptxhd, ldac, pcm\n\n");
    printf("options:\n");
    printf("  -v, --verbose            debug logging\n");
    printf("  -l, --log <file>         log to file\n");
    printf("  -h, --help               this help\n\n");
    printf("example workflow:\n");
    printf("  %s scan 5\n", prog);
    printf("  %s add AA:BB:CC:DD:EE:FF          # headphones\n", prog);
    printf("  %s add 11:22:33:44:55:66 aac      # speaker\n", prog);
    printf("  %s add FF:EE:DD:CC:BB:AA aptx     # earbuds\n", prog);
    printf("  %s status\n", prog);
    printf("  %s volume 11:22:33:44:55:66 80    # speaker quieter\n", prog);
    printf("  %s remove AA:BB:CC:DD:EE:FF\n\n", prog);
}

int main(int argc, char *argv[]) {
    int         verbose = 0;
    const char *logfile = NULL;

    static struct option opts[] = {
        { "verbose", no_argument,       NULL, 'v' },
        { "log",     required_argument, NULL, 'l' },
        { "help",    no_argument,       NULL, 'h' },
        { NULL, 0, NULL, 0 }
    };
    int c;
    while ((c = getopt_long(argc, argv, "vl:h", opts, NULL)) != -1) {
        switch (c) {
        case 'v': verbose = 1;      break;
        case 'l': logfile = optarg; break;
        case 'h': print_usage(argv[0]); return 0;
        default:  print_usage(argv[0]); return 1;
        }
    }

    log_init(verbose ? LOG_DEBUG : LOG_INFO, logfile);
    signal(SIGINT,  on_signal);
    signal(SIGTERM, on_signal);

    if (optind >= argc) { print_usage(argv[0]); return 1; }
    const char *cmd = argv[optind];

    if (!strcmp(cmd, "version")) {
        printf("bluecast %s\n", VERSION);
        log_deinit();
        return 0;
    }

    bt_callbacks_t cbs = {
        .on_device_found = on_device_found,
        .on_conn_state   = on_conn_state,
    };
    if (bt_init(&cbs) != BC_OK || bt_adapter_enable() != BC_OK) {
        fprintf(stderr, "bluetooth init failed\n");
        log_deinit();
        return 1;
    }

    if (!strcmp(cmd, "scan")) {
        int secs = (optind + 1 < argc) ? atoi(argv[optind + 1]) : 10;
        cmd_scan(secs);

    } else if (!strcmp(cmd, "add")) {
        if (optind + 1 >= argc) {
            fprintf(stderr, "add requires <addr>\n");
        } else {
            const char *codec = (optind + 2 < argc) ? argv[optind + 2] : NULL;
            cmd_add(argv[optind + 1], codec);
            printf("gateway running. press Ctrl+C to stop.\n");
            while (g_running) sleep(1);
            if (g_pipeline) {
                audio_pipeline_stop(g_pipeline);
                audio_pipeline_destroy(g_pipeline);
            }
        }

    } else if (!strcmp(cmd, "remove")) {
        if (optind + 1 >= argc)
            fprintf(stderr, "remove requires <addr>\n");
        else
            cmd_remove(argv[optind + 1]);

    } else if (!strcmp(cmd, "status")) {
        cmd_status();

    } else if (!strcmp(cmd, "volume")) {
        if (optind + 1 >= argc) {
            fprintf(stderr, "volume requires [addr] <0-100>\n");
        } else if (optind + 2 < argc) {
            cmd_volume(argv[optind + 1], (float)atof(argv[optind + 2]) / 100.0f);
        } else {
            cmd_volume(NULL, (float)atof(argv[optind + 1]) / 100.0f);
        }

    } else {
        fprintf(stderr, "unknown command: %s\n\n", cmd);
        print_usage(argv[0]);
        bt_deinit();
        log_deinit();
        return 1;
    }

    bt_deinit();
    log_deinit();
    return 0;
}

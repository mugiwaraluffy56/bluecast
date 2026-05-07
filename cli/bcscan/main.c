#include "bluecast/bt.h"
#include "bluecast/log.h"
#include "bluecast/types.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <getopt.h>
#include <time.h>

#define MAX_RESULTS 128

typedef struct {
    bt_device_t dev;
    time_t      first_seen;
    time_t      last_seen;
    uint32_t    seen_count;
} scan_result_t;

static scan_result_t g_results[MAX_RESULTS];
static size_t        g_n_results = 0;
static bool          g_json      = false;
static bool          g_a2dp_only = false;
static volatile bool g_running   = true;

static void on_signal(int sig) { (void)sig; g_running = false; }

static void print_result(const scan_result_t *r) {
    char addr[18];
    bt_addr_to_str(r->dev.addr, addr, sizeof(addr));

    if (g_json) {
        printf("{"
               "\"addr\":\"%s\","
               "\"name\":\"%s\","
               "\"rssi\":%d,"
               "\"a2dp\":%s,"
               "\"paired\":%s"
               "}\n",
               addr, r->dev.name, r->dev.rssi,
               r->dev.a2dp_sink ? "true" : "false",
               r->dev.paired    ? "true" : "false");
    } else {
        printf("%-18s  %-40s  rssi=%-4d  %s%s\n",
               addr, r->dev.name[0] ? r->dev.name : "(unknown)",
               r->dev.rssi,
               r->dev.a2dp_sink ? "[A2DP] " : "",
               r->dev.paired    ? "[paired]" : "");
    }
}

static void on_device_found(const bt_device_t *dev, void *userdata) {
    (void)userdata;

    if (g_a2dp_only && !dev->a2dp_sink) return;

    for (size_t i = 0; i < g_n_results; i++) {
        if (memcmp(g_results[i].dev.addr, dev->addr, BT_ADDR_LEN) == 0) {
            g_results[i].dev       = *dev;
            g_results[i].last_seen = time(NULL);
            g_results[i].seen_count++;
            return;
        }
    }

    if (g_n_results >= MAX_RESULTS) return;

    scan_result_t *r = &g_results[g_n_results++];
    r->dev        = *dev;
    r->first_seen = r->last_seen = time(NULL);
    r->seen_count = 1;

    print_result(r);
    fflush(stdout);
}

static void print_summary(void) {
    printf("\n--- scan summary: %zu device(s) ---\n", g_n_results);
    if (!g_json) {
        printf("%-18s  %-40s  %-6s  %-5s  seen\n",
               "ADDRESS", "NAME", "RSSI", "A2DP");
        printf("%-18s  %-40s  %-6s  %-5s  ----\n",
               "------------------", "----------------------------------------",
               "------", "-----");
    }
    for (size_t i = 0; i < g_n_results; i++)
        print_result(&g_results[i]);
}

static void print_usage(const char *prog) {
    printf("bcscan — Bluetooth device scanner\n\n");
    printf("usage: %s [options]\n\n", prog);
    printf("options:\n");
    printf("  -t, --time <sec>   scan duration in seconds (default: 10)\n");
    printf("  -a, --a2dp         show only A2DP-capable devices\n");
    printf("  -j, --json         output in JSON (one object per line)\n");
    printf("  -v, --verbose      debug logging\n");
    printf("  -h, --help         show this help\n");
}

int main(int argc, char *argv[]) {
    int  scan_sec = 10;
    int  verbose  = 0;

    static struct option opts[] = {
        { "time",    required_argument, NULL, 't' },
        { "a2dp",    no_argument,       NULL, 'a' },
        { "json",    no_argument,       NULL, 'j' },
        { "verbose", no_argument,       NULL, 'v' },
        { "help",    no_argument,       NULL, 'h' },
        { NULL, 0, NULL, 0 }
    };

    int c;
    while ((c = getopt_long(argc, argv, "t:ajvh", opts, NULL)) != -1) {
        switch (c) {
        case 't': scan_sec   = atoi(optarg); break;
        case 'a': g_a2dp_only = true;        break;
        case 'j': g_json      = true;        break;
        case 'v': verbose     = 1;           break;
        case 'h': print_usage(argv[0]);      return 0;
        default:  print_usage(argv[0]);      return 1;
        }
    }

    log_init(verbose ? LOG_DEBUG : LOG_WARN, NULL);
    signal(SIGINT,  on_signal);
    signal(SIGTERM, on_signal);

    bt_callbacks_t cbs = { .on_device_found = on_device_found };
    if (bt_init(&cbs) != BC_OK) {
        fprintf(stderr, "bt_init failed\n");
        return 1;
    }
    if (bt_adapter_enable() != BC_OK) {
        fprintf(stderr, "failed to enable Bluetooth\n");
        bt_deinit();
        return 1;
    }

    if (!g_json)
        printf("scanning %ds%s...\n", scan_sec,
               g_a2dp_only ? " (A2DP only)" : "");

    bt_scan_start((uint32_t)scan_sec * 1000);

    time_t deadline = time(NULL) + scan_sec;
    while (g_running && time(NULL) < deadline)
        sleep(1);

    bt_scan_stop();
    print_summary();

    bt_deinit();
    log_deinit();
    return 0;
}

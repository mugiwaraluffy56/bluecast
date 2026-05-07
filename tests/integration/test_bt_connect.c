#include "bluecast/bt.h"
#include "bluecast/log.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <unistd.h>

/* Integration test — requires real BT hardware.
 * Set env BLUECAST_TEST_ADDR=XX:XX:XX:XX:XX:XX to run. */

static bool g_device_found = false;
static bt_addr_t g_target_addr;

static void on_device_found(const bt_device_t *dev, void *ud) {
    (void)ud;
    char addr[18];
    bt_addr_to_str(dev->addr, addr, sizeof(addr));
    printf("  device: %s [%s] rssi=%d a2dp=%d\n",
           dev->name, addr, dev->rssi, dev->a2dp_sink);

    if (memcmp(dev->addr, g_target_addr, BT_ADDR_LEN) == 0)
        g_device_found = true;
}

static void on_conn_state(const bt_conn_t *conn, bt_state_t prev, void *ud) {
    (void)ud; (void)prev;
    const char *states[] = { "disconnected", "connecting", "connected",
                              "streaming", "disconnecting" };
    printf("  state -> %s\n", states[conn->state]);
}

int main(void) {
    log_init(LOG_DEBUG, NULL);

    const char *addr_env = getenv("BLUECAST_TEST_ADDR");
    if (!addr_env) {
        printf("SKIP: set BLUECAST_TEST_ADDR=XX:XX:XX:XX:XX:XX\n");
        return 77; /* skip exit code */
    }

    if (bt_str_to_addr(addr_env, g_target_addr) != BC_OK) {
        fprintf(stderr, "invalid address: %s\n", addr_env);
        return 1;
    }

    bt_callbacks_t cbs = {
        .on_device_found = on_device_found,
        .on_conn_state   = on_conn_state,
    };
    assert(bt_init(&cbs) == BC_OK);
    assert(bt_adapter_enable() == BC_OK);

    printf("scanning 5s...\n");
    assert(bt_scan_start(5000) == BC_OK);
    sleep(5);
    bt_scan_stop();

    if (!g_device_found) {
        printf("FAIL: target device not found in scan\n");
        bt_deinit();
        log_deinit();
        return 1;
    }

    printf("connecting...\n");
    bc_err_t err = bt_connect(g_target_addr);
    if (err != BC_OK) {
        printf("FAIL: connect: %s\n", bc_strerror(err));
        bt_deinit();
        log_deinit();
        return 1;
    }

    sleep(3);
    assert(bt_disconnect(g_target_addr) == BC_OK);

    printf("PASS\n");
    bt_deinit();
    log_deinit();
    return 0;
}

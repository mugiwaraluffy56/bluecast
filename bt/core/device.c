#include "bluecast/bt.h"
#include "bluecast/log.h"

#include <stdlib.h>
#include <string.h>

/* Called by platform drivers when a device is found during scan */
void bt_core_on_device_found(const bt_device_t *dev, void *userdata) {
    LOG_DEBUG("found: %s [%02X:%02X:%02X:%02X:%02X:%02X] rssi=%d a2dp=%d",
              dev->name,
              dev->addr[0], dev->addr[1], dev->addr[2],
              dev->addr[3], dev->addr[4], dev->addr[5],
              dev->rssi, dev->a2dp_sink);
}

/* Called by platform drivers when connection state changes */
void bt_core_on_conn_state(const bt_conn_t *conn, bt_state_t prev,
                           void *userdata) {
    const char *state_names[] = {
        "DISCONNECTED", "CONNECTING", "CONNECTED",
        "STREAMING", "DISCONNECTING"
    };
    LOG_INFO("conn state: %s -> %s",
             state_names[prev], state_names[conn->state]);
}

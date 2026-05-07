#ifdef __linux__

#include "bluecast/bt.h"
#include "bluecast/log.h"

#include <dbus/dbus.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>

#define BLUEZ_SERVICE       "org.bluez"
#define BLUEZ_ADAPTER_IFACE "org.bluez.Adapter1"
#define BLUEZ_DEVICE_IFACE  "org.bluez.Device1"
#define BLUEZ_MEDIA_IFACE   "org.bluez.MediaTransport1"
#define DBUS_OM_IFACE       "org.freedesktop.DBus.ObjectManager"
#define DBUS_PROP_IFACE     "org.freedesktop.DBus.Properties"

static struct {
    DBusConnection  *conn;
    bt_callbacks_t   cbs;
    char             adapter_path[256];
    pthread_t        event_thread;
    bool             running;
} g_bluez;

static void *bluez_event_loop(void *arg);
static bc_err_t bluez_find_adapter(void);
static void     bluez_process_device(const char *path, DBusMessageIter *props);

bc_err_t platform_bt_init(const bt_callbacks_t *cbs) {
    DBusError err;
    dbus_error_init(&err);

    g_bluez.conn = dbus_bus_get(DBUS_BUS_SYSTEM, &err);
    if (dbus_error_is_set(&err)) {
        LOG_ERROR("DBus connect failed: %s", err.message);
        dbus_error_free(&err);
        return BC_ERR_INIT;
    }
    if (!g_bluez.conn) return BC_ERR_INIT;

    if (cbs) g_bluez.cbs = *cbs;

    bc_err_t ret = bluez_find_adapter();
    if (ret != BC_OK) {
        dbus_connection_unref(g_bluez.conn);
        g_bluez.conn = NULL;
        return ret;
    }

    g_bluez.running = true;
    pthread_create(&g_bluez.event_thread, NULL, bluez_event_loop, NULL);
    LOG_INFO("BlueZ initialized, adapter: %s", g_bluez.adapter_path);
    return BC_OK;
}

void platform_bt_deinit(void) {
    if (g_bluez.running) {
        g_bluez.running = false;
        pthread_join(g_bluez.event_thread, NULL);
    }
    if (g_bluez.conn) {
        dbus_connection_unref(g_bluez.conn);
        g_bluez.conn = NULL;
    }
}

static bc_err_t bluez_find_adapter(void) {
    DBusMessage *msg = dbus_message_new_method_call(
        BLUEZ_SERVICE, "/", DBUS_OM_IFACE, "GetManagedObjects");
    if (!msg) return BC_ERR_NOMEM;

    DBusError err;
    dbus_error_init(&err);
    DBusMessage *reply = dbus_connection_send_with_reply_and_block(
        g_bluez.conn, msg, 2000, &err);
    dbus_message_unref(msg);

    if (dbus_error_is_set(&err)) {
        LOG_ERROR("GetManagedObjects failed: %s", err.message);
        dbus_error_free(&err);
        return BC_ERR_INIT;
    }

    DBusMessageIter iter, obj_iter;
    dbus_message_iter_init(reply, &iter);
    dbus_message_iter_recurse(&iter, &obj_iter);

    g_bluez.adapter_path[0] = '\0';
    while (dbus_message_iter_get_arg_type(&obj_iter) == DBUS_TYPE_DICT_ENTRY) {
        DBusMessageIter entry, ifaces;
        dbus_message_iter_recurse(&obj_iter, &entry);
        const char *path;
        dbus_message_iter_get_basic(&entry, &path);
        dbus_message_iter_next(&entry);
        dbus_message_iter_recurse(&entry, &ifaces);

        while (dbus_message_iter_get_arg_type(&ifaces) == DBUS_TYPE_DICT_ENTRY) {
            DBusMessageIter iface_entry;
            dbus_message_iter_recurse(&ifaces, &iface_entry);
            const char *iface;
            dbus_message_iter_get_basic(&iface_entry, &iface);
            if (strcmp(iface, BLUEZ_ADAPTER_IFACE) == 0) {
                strncpy(g_bluez.adapter_path, path, sizeof(g_bluez.adapter_path) - 1);
                goto found;
            }
            dbus_message_iter_next(&ifaces);
        }
        dbus_message_iter_next(&obj_iter);
    }
found:
    dbus_message_unref(reply);

    if (g_bluez.adapter_path[0] == '\0') {
        LOG_ERROR("no Bluetooth adapter found");
        return BC_ERR_NODEV;
    }
    return BC_OK;
}

static bc_err_t adapter_set_bool(const char *prop, bool val) {
    DBusMessage *msg = dbus_message_new_method_call(
        BLUEZ_SERVICE, g_bluez.adapter_path, DBUS_PROP_IFACE, "Set");
    if (!msg) return BC_ERR_NOMEM;

    DBusMessageIter iter, variant;
    dbus_message_iter_init_append(msg, &iter);
    dbus_message_iter_append_basic(&iter, DBUS_TYPE_STRING, &(const char *){BLUEZ_ADAPTER_IFACE});
    dbus_message_iter_append_basic(&iter, DBUS_TYPE_STRING, &prop);
    dbus_message_iter_open_container(&iter, DBUS_TYPE_VARIANT, "b", &variant);
    dbus_message_iter_append_basic(&variant, DBUS_TYPE_BOOLEAN, &val);
    dbus_message_iter_close_container(&iter, &variant);

    DBusError err;
    dbus_error_init(&err);
    DBusMessage *reply = dbus_connection_send_with_reply_and_block(
        g_bluez.conn, msg, 2000, &err);
    dbus_message_unref(msg);

    if (dbus_error_is_set(&err)) {
        LOG_ERROR("Set %s failed: %s", prop, err.message);
        dbus_error_free(&err);
        return BC_ERR_IO;
    }
    if (reply) dbus_message_unref(reply);
    return BC_OK;
}

bc_err_t platform_bt_adapter_enable(void)  { return adapter_set_bool("Powered", true); }
bc_err_t platform_bt_adapter_disable(void) { return adapter_set_bool("Powered", false); }

bc_err_t platform_bt_scan_start(uint32_t timeout_ms) {
    (void)timeout_ms;
    DBusMessage *msg = dbus_message_new_method_call(
        BLUEZ_SERVICE, g_bluez.adapter_path, BLUEZ_ADAPTER_IFACE,
        "StartDiscovery");
    if (!msg) return BC_ERR_NOMEM;

    DBusError err;
    dbus_error_init(&err);
    DBusMessage *reply = dbus_connection_send_with_reply_and_block(
        g_bluez.conn, msg, 5000, &err);
    dbus_message_unref(msg);

    if (dbus_error_is_set(&err)) {
        LOG_ERROR("StartDiscovery failed: %s", err.message);
        dbus_error_free(&err);
        return BC_ERR_IO;
    }
    if (reply) dbus_message_unref(reply);
    return BC_OK;
}

bc_err_t platform_bt_scan_stop(void) {
    DBusMessage *msg = dbus_message_new_method_call(
        BLUEZ_SERVICE, g_bluez.adapter_path, BLUEZ_ADAPTER_IFACE,
        "StopDiscovery");
    if (!msg) return BC_ERR_NOMEM;

    DBusError err;
    dbus_error_init(&err);
    DBusMessage *reply = dbus_connection_send_with_reply_and_block(
        g_bluez.conn, msg, 5000, &err);
    dbus_message_unref(msg);

    if (dbus_error_is_set(&err)) {
        LOG_WARN("StopDiscovery: %s", err.message);
        dbus_error_free(&err);
    }
    if (reply) dbus_message_unref(reply);
    return BC_OK;
}

static bc_err_t device_method(const bt_addr_t addr, const char *method) {
    char addr_str[18];
    bt_addr_to_str(addr, addr_str, sizeof(addr_str));

    /* Build DBus path from address: /org/bluez/hci0/dev_XX_XX_XX_XX_XX_XX */
    char path[128];
    snprintf(path, sizeof(path), "%s/dev_%02X_%02X_%02X_%02X_%02X_%02X",
             g_bluez.adapter_path,
             addr[0], addr[1], addr[2], addr[3], addr[4], addr[5]);

    DBusMessage *msg = dbus_message_new_method_call(
        BLUEZ_SERVICE, path, BLUEZ_DEVICE_IFACE, method);
    if (!msg) return BC_ERR_NOMEM;

    DBusError err;
    dbus_error_init(&err);
    DBusMessage *reply = dbus_connection_send_with_reply_and_block(
        g_bluez.conn, msg, 15000, &err);
    dbus_message_unref(msg);

    if (dbus_error_is_set(&err)) {
        LOG_ERROR("%s failed for %s: %s", method, addr_str, err.message);
        dbus_error_free(&err);
        return BC_ERR_CONNECT;
    }
    if (reply) dbus_message_unref(reply);
    return BC_OK;
}

bc_err_t platform_bt_connect(const bt_addr_t addr)    { return device_method(addr, "Connect"); }
bc_err_t platform_bt_disconnect(const bt_addr_t addr) { return device_method(addr, "Disconnect"); }
bc_err_t platform_bt_pair(const bt_addr_t addr)       { return device_method(addr, "Pair"); }
bc_err_t platform_bt_unpair(const bt_addr_t addr)     { return device_method(addr, "RemoveDevice"); }

static void *bluez_event_loop(void *arg) {
    (void)arg;
    while (g_bluez.running) {
        dbus_connection_read_write_dispatch(g_bluez.conn, 100);
    }
    return NULL;
}

#endif /* __linux__ */

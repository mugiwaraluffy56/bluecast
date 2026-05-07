#include "bluecast/bt.h"
#include "bluecast/log.h"

#include <string.h>
#include <stdlib.h>

#define AVRCP_TARGET_UUID     "0000110C-0000-1000-8000-00805F9B34FB"
#define AVRCP_CONTROLLER_UUID "0000110E-0000-1000-8000-00805F9B34FB"

typedef enum {
    AVRCP_OP_PLAY          = 0x44,
    AVRCP_OP_PAUSE         = 0x46,
    AVRCP_OP_STOP          = 0x45,
    AVRCP_OP_NEXT          = 0x4B,
    AVRCP_OP_PREV          = 0x4C,
    AVRCP_OP_VOL_UP        = 0x41,
    AVRCP_OP_VOL_DOWN      = 0x42,
} avrcp_op_t;

typedef enum {
    AVRCP_PLAY_STATUS_STOPPED = 0,
    AVRCP_PLAY_STATUS_PLAYING,
    AVRCP_PLAY_STATUS_PAUSED,
    AVRCP_PLAY_STATUS_FWD_SEEK,
    AVRCP_PLAY_STATUS_REV_SEEK,
    AVRCP_PLAY_STATUS_ERROR = 0xFF,
} avrcp_play_status_t;

typedef struct {
    char title[256];
    char artist[256];
    char album[256];
    uint32_t duration_ms;
    uint32_t position_ms;
} avrcp_track_info_t;

typedef void (*avrcp_op_cb_t)(avrcp_op_t op, void *userdata);
typedef void (*avrcp_track_cb_t)(const avrcp_track_info_t *info, void *userdata);

static struct {
    avrcp_op_cb_t    op_cb;
    avrcp_track_cb_t track_cb;
    void            *userdata;
    avrcp_play_status_t play_status;
    avrcp_track_info_t  current_track;
    uint8_t             volume;
} g_avrcp;

bc_err_t avrcp_init(avrcp_op_cb_t op_cb, avrcp_track_cb_t track_cb,
                    void *userdata) {
    g_avrcp.op_cb    = op_cb;
    g_avrcp.track_cb = track_cb;
    g_avrcp.userdata = userdata;
    g_avrcp.volume   = 127;
    LOG_DEBUG("AVRCP controller initialized");
    return BC_OK;
}

bc_err_t avrcp_send_key(const bt_addr_t addr, avrcp_op_t op) {
    (void)addr;
    LOG_DEBUG("AVRCP key: 0x%02X", op);
    /* Platform-specific key press via BlueZ MediaPlayer1 / IOBluetooth */
    if (g_avrcp.op_cb)
        g_avrcp.op_cb(op, g_avrcp.userdata);
    return BC_OK;
}

bc_err_t avrcp_play(const bt_addr_t addr)  { return avrcp_send_key(addr, AVRCP_OP_PLAY); }
bc_err_t avrcp_pause(const bt_addr_t addr) { return avrcp_send_key(addr, AVRCP_OP_PAUSE); }
bc_err_t avrcp_stop(const bt_addr_t addr)  { return avrcp_send_key(addr, AVRCP_OP_STOP); }
bc_err_t avrcp_next(const bt_addr_t addr)  { return avrcp_send_key(addr, AVRCP_OP_NEXT); }
bc_err_t avrcp_prev(const bt_addr_t addr)  { return avrcp_send_key(addr, AVRCP_OP_PREV); }

bc_err_t avrcp_set_volume(const bt_addr_t addr, uint8_t vol) {
    (void)addr;
    g_avrcp.volume = vol;
    LOG_DEBUG("AVRCP volume: %u/127", vol);
    return BC_OK;
}

uint8_t avrcp_get_volume(void) { return g_avrcp.volume; }

/* Called by platform when remote sends track metadata */
void avrcp_on_track_changed(const avrcp_track_info_t *info) {
    g_avrcp.current_track = *info;
    LOG_INFO("AVRCP track: \"%s\" by %s", info->title, info->artist);
    if (g_avrcp.track_cb)
        g_avrcp.track_cb(info, g_avrcp.userdata);
}

void avrcp_on_play_status(avrcp_play_status_t status) {
    g_avrcp.play_status = status;
    const char *s[] = { "stopped", "playing", "paused",
                        "fwd-seek", "rev-seek", "error" };
    LOG_DEBUG("AVRCP play status: %s", s[status < 5 ? status : 5]);
}

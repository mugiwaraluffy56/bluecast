#pragma once

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#define BT_ADDR_LEN     6
#define BT_NAME_MAX     248
#define BT_UUID_LEN     16

typedef uint8_t bt_addr_t[BT_ADDR_LEN];
typedef uint8_t bt_uuid_t[BT_UUID_LEN];

typedef enum {
    BC_OK          =  0,
    BC_ERR_INIT    = -1,
    BC_ERR_NODEV   = -2,
    BC_ERR_CONNECT = -3,
    BC_ERR_AUDIO   = -4,
    BC_ERR_CODEC   = -5,
    BC_ERR_IO      = -6,
    BC_ERR_NOMEM   = -7,
    BC_ERR_TIMEOUT = -8,
    BC_ERR_PERM    = -9,
    BC_ERR_INVAL   = -10,
} bc_err_t;

typedef enum {
    BT_STATE_DISCONNECTED,
    BT_STATE_CONNECTING,
    BT_STATE_CONNECTED,
    BT_STATE_STREAMING,
    BT_STATE_DISCONNECTING,
} bt_state_t;

typedef enum {
    AUDIO_STATE_IDLE,
    AUDIO_STATE_OPEN,
    AUDIO_STATE_RUNNING,
    AUDIO_STATE_PAUSED,
    AUDIO_STATE_ERROR,
} audio_state_t;

typedef struct {
    uint32_t sample_rate;
    uint8_t  channels;
    uint8_t  bits_per_sample;
    uint32_t frame_size;
} audio_format_t;

const char *bc_strerror(bc_err_t err);

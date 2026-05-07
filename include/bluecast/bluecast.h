#pragma once

/* Single-include umbrella header for libbluecast */

#include "bluecast/version.h"
#include "bluecast/types.h"
#include "bluecast/log.h"
#include "bluecast/bt.h"
#include "bluecast/audio.h"
#include "bluecast/codec.h"
#include "bluecast/config.h"

#ifdef __cplusplus
extern "C" {
#endif

bc_err_t bluecast_init(const char *config_path);
void     bluecast_deinit(void);
const char *bluecast_version(void);

#ifdef __cplusplus
}
#endif

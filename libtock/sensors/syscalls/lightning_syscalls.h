#pragma once

#include "../../tock.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DRIVER_NUM_LIGHTNING 0x6000C

// Check if the lightning driver is installed.
bool libtock_lightning_driver_exists(void);

// Configure the upcall for when a lightning strike is detected.
returncode_t libtock_lightning_set_upcall(subscribe_upcall callback, void* opaque);

// Configure the upcall for when the estimated distance to the storm changes
// without a new lightning strike.
returncode_t libtock_lightning_set_distance_upcall(subscribe_upcall callback, void* opaque);

// Start listening for lightning strikes.
returncode_t libtock_lightning_command_start(void);

// Stop listening for lightning strikes.
returncode_t libtock_lightning_command_stop(void);

#ifdef __cplusplus
}
#endif

#pragma once

#include "../tock.h"

#ifdef __cplusplus
extern "C" {
#endif

// Distance reported when the storm is out of the sensor's range.
#define LIBTOCK_LIGHTNING_OUT_OF_RANGE 0

// Function signature for lightning strike callback.
//
// - `arg1` (`int`): Returncode indicating status from the sensor.
// - `arg2` (`uint32_t`): the estimated distance to the storm in kilometers,
//   or `LIBTOCK_LIGHTNING_OUT_OF_RANGE` if the storm is out of range.
typedef void (*libtock_lightning_callback)(returncode_t, uint32_t);

// Function signature for the storm distance change callback.
//
// - `arg1` (`uint32_t`): the new estimated distance to the storm in
//   kilometers, or `LIBTOCK_LIGHTNING_OUT_OF_RANGE` if the storm is now out of
//   range.
typedef void (*libtock_lightning_distance_callback)(uint32_t);

// Check if the driver exists.
bool libtock_lightning_exists(void);

// Start listening for lightning strikes. The callback is called for every
// strike detected until `libtock_lightning_stop()` is called.
returncode_t libtock_lightning_start(libtock_lightning_callback cb);

// Set a callback for when the estimated distance to the storm changes without
// a new lightning strike, for example as old strikes age out of the sensor's
// statistics. Only called while listening. Pass `NULL` to remove the callback.
returncode_t libtock_lightning_set_distance_callback(libtock_lightning_distance_callback cb);

// Stop listening for lightning strikes. This also removes the distance
// callback.
returncode_t libtock_lightning_stop(void);

#ifdef __cplusplus
}
#endif

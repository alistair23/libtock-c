#pragma once

#include <libtock/sensors/lightning.h>
#include <libtock/tock.h>

#ifdef __cplusplus
extern "C" {
#endif

bool libtocksync_lightning_exists(void);

// Wait for the next lightning strike.
//
// This starts listening for lightning strikes if this process is not already
// listening. Listening continues after this returns, until
// `libtocksync_lightning_stop()` is called.
//
// ## Arguments
//
// - `distance`: Set to the estimated distance to the storm in kilometers, or
//               `LIBTOCK_LIGHTNING_OUT_OF_RANGE` if the storm is out of range.
//
// ## Return Value
//
// A returncode indicating whether a strike was detected successfully.
returncode_t libtocksync_lightning_wait_for_strike(uint32_t* distance);

// Stop listening for lightning strikes.
returncode_t libtocksync_lightning_stop(void);

#ifdef __cplusplus
}
#endif

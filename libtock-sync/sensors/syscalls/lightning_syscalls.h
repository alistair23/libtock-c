#pragma once

#include <libtock/sensors/syscalls/lightning_syscalls.h>
#include <libtock/tock.h>

#ifdef __cplusplus
extern "C" {
#endif

// Wait for a lightning strike to be detected.
returncode_t libtocksync_lightning_yield_wait_for(uint32_t* distance);

#ifdef __cplusplus
}
#endif

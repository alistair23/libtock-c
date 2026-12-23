#include "lightning.h"

#include "syscalls/lightning_syscalls.h"

bool libtocksync_lightning_exists(void) {
  return libtock_lightning_driver_exists();
}

returncode_t libtocksync_lightning_wait_for_strike(uint32_t* distance) {
  returncode_t err;

  err = libtock_lightning_command_start();
  if (err != RETURNCODE_SUCCESS) return err;

  err = libtocksync_lightning_yield_wait_for(distance);
  return err;
}

returncode_t libtocksync_lightning_stop(void) {
  return libtock_lightning_command_stop();
}

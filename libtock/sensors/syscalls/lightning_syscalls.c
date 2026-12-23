#include "lightning_syscalls.h"

bool libtock_lightning_driver_exists(void) {
  return driver_exists(DRIVER_NUM_LIGHTNING);
}

returncode_t libtock_lightning_set_upcall(subscribe_upcall callback, void* opaque) {
  subscribe_return_t sval = subscribe(DRIVER_NUM_LIGHTNING, 0, callback, opaque);
  return tock_subscribe_return_to_returncode(sval);
}

returncode_t libtock_lightning_set_distance_upcall(subscribe_upcall callback, void* opaque) {
  subscribe_return_t sval = subscribe(DRIVER_NUM_LIGHTNING, 1, callback, opaque);
  return tock_subscribe_return_to_returncode(sval);
}

returncode_t libtock_lightning_command_start(void) {
  syscall_return_t rval = command(DRIVER_NUM_LIGHTNING, 1, 0, 0);
  return tock_command_return_novalue_to_returncode(rval);
}

returncode_t libtock_lightning_command_stop(void) {
  syscall_return_t rval = command(DRIVER_NUM_LIGHTNING, 2, 0, 0);
  return tock_command_return_novalue_to_returncode(rval);
}

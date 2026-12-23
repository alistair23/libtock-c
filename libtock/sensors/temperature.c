#include "syscalls/temperature_syscalls.h"
#include "temperature.h"

// Internal upcall for passing to the syscall driver.
static void temperature_upcall(int                          status,
                               int                          temp,
                               __attribute__ ((unused)) int unused,
                               void*                        opaque) {
  libtock_temperature_callback cb = (libtock_temperature_callback) opaque;
  cb(tock_status_to_returncode(status), temp);
}

bool libtock_temperature_exists(void) {
  return libtock_temperature_driver_exists();
}

returncode_t libtock_temperature_read(libtock_temperature_callback cb) {
  returncode_t ret;

  ret = libtock_temperature_set_upcall(temperature_upcall, cb);
  if (ret != RETURNCODE_SUCCESS) return ret;

  ret = libtock_temperature_command_read();
  return ret;
}

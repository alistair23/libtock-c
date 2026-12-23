#include "lightning.h"

#include "syscalls/lightning_syscalls.h"

static void lightning_upcall(int status,
                             int distance,
                             __attribute__ ((unused)) int unused2, void* opaque) {
  libtock_lightning_callback cb = (libtock_lightning_callback) opaque;
  cb(tock_status_to_returncode(status), distance);
}

static void lightning_distance_upcall(__attribute__ ((unused)) int status,
                                      int                          distance,
                                      __attribute__ ((unused)) int unused2, void* opaque) {
  libtock_lightning_distance_callback cb = (libtock_lightning_distance_callback) opaque;
  cb(distance);
}

bool libtock_lightning_exists(void) {
  return libtock_lightning_driver_exists();
}

returncode_t libtock_lightning_start(libtock_lightning_callback cb) {
  returncode_t err;

  err = libtock_lightning_set_upcall(lightning_upcall, cb);
  if (err != RETURNCODE_SUCCESS) return err;

  err = libtock_lightning_command_start();
  return err;
}

returncode_t libtock_lightning_set_distance_callback(libtock_lightning_distance_callback cb) {
  if (cb == NULL) {
    return libtock_lightning_set_distance_upcall(NULL, NULL);
  }
  return libtock_lightning_set_distance_upcall(lightning_distance_upcall, cb);
}

returncode_t libtock_lightning_stop(void) {
  returncode_t err;

  err = libtock_lightning_command_stop();
  if (err != RETURNCODE_SUCCESS) return err;

  err = libtock_lightning_set_upcall(NULL, NULL);
  if (err != RETURNCODE_SUCCESS) return err;

  err = libtock_lightning_set_distance_upcall(NULL, NULL);
  return err;
}

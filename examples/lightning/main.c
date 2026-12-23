#include <inttypes.h>
#include <stdio.h>

#include <libtock-sync/sensors/lightning.h>

int main(void) {
  if (!libtocksync_lightning_exists()) {
    printf("No lightning sensor found\n");
    return -1;
  }

  printf("Listening for lightning\n");

  while (1) {
    uint32_t distance;
    returncode_t ret = libtocksync_lightning_wait_for_strike(&distance);

    if (ret != RETURNCODE_SUCCESS) {
      printf("Lightning sensor error: %d\n", ret);
    } else if (distance == LIBTOCK_LIGHTNING_OUT_OF_RANGE) {
      printf("Lightning detected, storm out of range\n");
    } else {
      printf("Lightning detected, storm %" PRIu32 " km away\n", distance);
    }
  }
}

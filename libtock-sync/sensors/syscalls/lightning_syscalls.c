#include "lightning_syscalls.h"

returncode_t libtocksync_lightning_yield_wait_for(uint32_t* distance) {
  yield_waitfor_return_t ywf;
  returncode_t ret;
  ywf = yield_wait_for(DRIVER_NUM_LIGHTNING, 0);
  ret = tock_status_to_returncode(ywf.data0);
  if (ret != RETURNCODE_SUCCESS) return ret;
  *distance = (uint32_t) ywf.data1;
  return ret;
}

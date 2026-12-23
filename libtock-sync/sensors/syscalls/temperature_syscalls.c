#include "temperature_syscalls.h"

returncode_t libtocksync_temperature_yield_wait_for(int* temp) {
  yield_waitfor_return_t ywf;
  returncode_t ret;
  ywf = yield_wait_for(DRIVER_NUM_TEMPERATURE, 1);
  ret = tock_status_to_returncode(ywf.data0);
  if (ret != RETURNCODE_SUCCESS) return ret;
  *temp = (int) ywf.data1;
  return ret;
}

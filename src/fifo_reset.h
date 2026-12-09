#pragma once
#include <stdint.h>
// The MPU-6050 FIFO_RESET bit works only with FIFO_EN cleared. All steps are
// checked: a failure leaves the caller to invalidate and reinitialize the IMU.
template <typename Bus>
bool resetAndEnableFifo(Bus &bus) {
  uint8_t user=0, after=0;
  uint16_t count=0;
  if (!bus.readUser(user)) return false;
  const uint8_t disabled = user & static_cast<uint8_t>(~0x44u);
  if (!bus.writeUser(disabled) || !bus.writeUser(disabled | 0x04u)) return false;
  if (!bus.readCount(count) || count != 0) return false;
  if (!bus.writeUser(disabled | 0x40u) || !bus.readUser(after)) return false;
  return (after & 0x44u) == 0x40u;
}

#pragma once
#include <stdint.h>
// MPU-6050 register map: validate the frame layout, scale, filter and rate
// assumed by the parsing and impact detector. Ignore unrelated reserved bits.
inline bool imuConfigurationMatches(uint8_t fifo, uint8_t user, uint8_t rate,
                                    uint8_t config, uint8_t gyro, uint8_t accel,
                                    uint8_t power, uint8_t intEnable, uint8_t intPinConfig) {
  return fifo == 0x78 && (user & 0x40) != 0 && rate == 9 &&
         (config & 0x07) == 0x04 && (gyro & 0x18) == 0x08 &&
         (accel & 0x18) == 0x08 && (power & 0x40) == 0 &&
         (intEnable & 0x10) != 0 && (intPinConfig & 0x10) == 0;
}

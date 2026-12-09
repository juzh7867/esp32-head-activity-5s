#pragma once
#include <stdint.h>

// Keep each I2Cdev::readBytes result <= INT8_MAX and frame aligned.
constexpr uint8_t FIFO_FRAME_BYTES = 12;
constexpr uint8_t MAX_FIFO_FRAMES = 8;
struct FifoBatch { uint8_t frames; bool morePending; };
inline FifoBatch planFifoBatch(uint16_t bytes) {
  const uint16_t complete = bytes / FIFO_FRAME_BYTES;
  return {static_cast<uint8_t>(complete > MAX_FIFO_FRAMES ? MAX_FIFO_FRAMES : complete),
          complete > MAX_FIFO_FRAMES};
}

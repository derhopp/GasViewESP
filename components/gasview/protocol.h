#pragma once

#include <cstddef>
#include <cstdint>

namespace esphome {
namespace gasview {

struct Measurement {
  uint32_t gross_grams;
  uint8_t raw_status;
  uint8_t battery_raw;
};

inline uint8_t sum8(const uint8_t *data, size_t size) {
  uint8_t sum = 0;
  for (size_t i = 0; i < size; ++i)
    sum = static_cast<uint8_t>(sum + data[i]);
  return sum;
}

// Only the observed complete measurement notification is accepted.
inline bool decode_measurement(const uint8_t *data, size_t size, Measurement &out) {
  if (data == nullptr || size != 10 || data[0] != 0xAA || data[1] != 0x06 ||
      data[2] != 0x83 || sum8(data + 1, 8) != data[9])
    return false;
  // Four-byte LE field is provisional; observed upper two bytes are zero.
  out.gross_grams = static_cast<uint32_t>(data[3]) |
                    (static_cast<uint32_t>(data[4]) << 8) |
                    (static_cast<uint32_t>(data[5]) << 16) |
                    (static_cast<uint32_t>(data[6]) << 24);
  out.raw_status = data[7];
  out.battery_raw = data[8];
  return true;
}

inline float gas_remaining(float gross, float tare) {
  return gross > tare ? gross - tare : 0.0f;
}

inline float fill_percent(float gas, float capacity) {
  if (capacity <= 0.0f || gas <= 0.0f)
    return 0.0f;
  const float value = 100.0f * gas / capacity;
  return value > 100.0f ? 100.0f : value;
}

}  // namespace gasview
}  // namespace esphome

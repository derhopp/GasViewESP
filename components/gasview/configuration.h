#pragma once

#include <cmath>
#include <cstdint>

namespace esphome {
namespace gasview {

enum class Setting : uint8_t { CYLINDER_TARE = 0, REGULATOR = 1, CAPACITY = 2 };

// One versioned, trivially copyable preference record; weights in whole grams.
struct EspConfiguration {
  uint32_t version;
  uint32_t cylinder_grams;
  uint32_t regulator_grams;
  uint32_t capacity_grams;

  static constexpr uint32_t VERSION = 1;
  bool valid() const {
    return version == VERSION && cylinder_grams <= 1000000u &&
           regulator_grams <= 10000u && capacity_grams >= 1u &&
           capacity_grams <= 1000000u;
  }
  uint32_t tare_grams() const { return cylinder_grams + regulator_grams; }
  uint32_t full_grams() const { return tare_grams() + capacity_grams; }
  bool operator==(const EspConfiguration &other) const {
    return version == other.version && cylinder_grams == other.cylinder_grams &&
           regulator_grams == other.regulator_grams && capacity_grams == other.capacity_grams;
  }
};

// HA values: cylinder and capacity in kg, regulator in g.
// Reject non-finite/out-of-range input before rounding; do not silently clamp.
inline bool apply_setting(EspConfiguration &config, Setting field, float value) {
  if (!std::isfinite(value))
    return false;
  EspConfiguration next = config;
  switch (field) {
    case Setting::CYLINDER_TARE:
      if (value < 0.0f || value > 1000.0f) return false;
      next.cylinder_grams = static_cast<uint32_t>(std::lround(value * 1000.0f));
      break;
    case Setting::REGULATOR:
      if (value < 0.0f || value > 10000.0f) return false;
      next.regulator_grams = static_cast<uint32_t>(std::lround(value));
      break;
    case Setting::CAPACITY:
      if (value < 0.001f || value > 1000.0f) return false;
      next.capacity_grams = static_cast<uint32_t>(std::lround(value * 1000.0f));
      break;
    default:
      return false;
  }
  if (!next.valid())
    return false;
  config = next;
  return true;
}

// Stable across firmware updates and entity renames; changing BLE MAC
// selects another record. Domain-specific seed separates other components.
inline uint32_t configuration_preference_key(uint64_t mac) {
  uint32_t hash = 0x47565331u;
  for (uint8_t i = 0; i < 6; ++i) {
    hash ^= static_cast<uint8_t>(mac >> (8 * i));
    hash *= 16777619u;
  }
  return hash;
}

}  // namespace gasview
}  // namespace esphome

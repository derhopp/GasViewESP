#pragma once

#include <cmath>
#include <cstdint>

namespace esphome {
namespace gasview {

constexpr uint32_t MIN_CYCLE_SECONDS = 30;
constexpr uint32_t MAX_CYCLE_SECONDS = 86400;
constexpr uint32_t MIN_CYCLE_MS = MIN_CYCLE_SECONDS * 1000u;

inline bool valid_cycle_seconds(uint32_t seconds) {
  return seconds >= MIN_CYCLE_SECONDS && seconds <= MAX_CYCLE_SECONDS;
}

// Clamp finite GUI/API input at the firmware boundary, independently of
// the limits advertised by the Number entity. Store whole seconds.
inline bool normalize_cycle_seconds(float value, uint32_t &seconds) {
  if (!std::isfinite(value))
    return false;
  if (value <= MIN_CYCLE_SECONDS)
    seconds = MIN_CYCLE_SECONDS;
  else if (value >= MAX_CYCLE_SECONDS)
    seconds = MAX_CYCLE_SECONDS;
  else
    seconds = static_cast<uint32_t>(std::lround(value));
  return true;
}

// Independent preference record: never change the key or size of the
// existing cylinder configuration record.
inline uint32_t cycle_preference_key(uint64_t mac) {
  uint32_t hash = 0x47564331u;
  for (uint8_t i = 0; i < 6; ++i) {
    hash ^= static_cast<uint8_t>(mac >> (8 * i));
    hash *= 16777619u;
  }
  return hash;
}

class CycleSchedule {
 public:
  // Multiple manual requests during cooldown/offline coalesce into one.
  void request_refresh() { refresh_pending_ = true; }
  // Internal retries also record a wake, but do not reset the user setting.
  void record_wake(uint32_t now) {
    has_wake_ = true;
    last_wake_ = now;
    refresh_pending_ = false;
  }

  uint32_t delay_ms(uint32_t now, uint32_t interval_ms) const {
    // Preserve ESPHome's "never" setting for fixed YAML configurations.
    if (!refresh_pending_ && interval_ms == UINT32_MAX)
      return UINT32_MAX;
    if (!has_wake_)
      return 0;
    const uint32_t required = refresh_pending_ || interval_ms < MIN_CYCLE_MS
                                  ? MIN_CYCLE_MS : interval_ms;
    // Unsigned subtraction tolerates millis() rollover.
    const uint32_t elapsed = now - last_wake_;
    return elapsed >= required ? 0u : required - elapsed;
  }

 private:
  bool has_wake_{false};
  bool refresh_pending_{false};
  uint32_t last_wake_{0};
};

}  // namespace gasview
}  // namespace esphome

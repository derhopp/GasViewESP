#pragma once
#include <cstdint>

namespace esphome {
namespace gasview {

enum class ConnectionMode : uint8_t { PERSISTENT = 0, ON_DEMAND = 1 };
inline bool valid_connection_mode(uint8_t value) { return value <= 1; }

inline uint32_t connection_preference_key(uint64_t mac) {
  uint32_t hash = 0x47564D31u;
  for (uint8_t i = 0; i < 6; ++i) {
    hash ^= static_cast<uint8_t>(mac >> (8 * i));
    hash *= 16777619u;
  }
  return hash;
}

enum class LinkAction : uint8_t { WAIT, MEASURE, CONNECT };
inline LinkAction link_action(ConnectionMode mode, bool ready, bool busy, bool link_idle) {
  if (busy) return LinkAction::WAIT;
  if (ready) return LinkAction::MEASURE;
  if (mode == ConnectionMode::ON_DEMAND && link_idle) return LinkAction::CONNECT;
  return LinkAction::WAIT;
}

inline bool link_loss_is_active(bool ready, bool acquiring, bool discovering) {
  return ready || acquiring || discovering;
}

}  // namespace gasview
}  // namespace esphome

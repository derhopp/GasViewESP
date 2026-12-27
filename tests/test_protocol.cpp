#include "gasview/protocol.h"
#include "gasview/configuration.h"
#include "gasview/cycle.h"
#include "gasview/connection.h"
#include <limits>
#include <cassert>
#include <cmath>
#include <iostream>

using namespace esphome::gasview;

static void check(const uint8_t (&frame)[10], uint32_t grams) {
  Measurement value{};
  assert(decode_measurement(frame, sizeof(frame), value));
  assert(value.gross_grams == grams);
  assert(value.raw_status == 50);
  assert(value.battery_raw == 86);
}

int main() {
  // Captured responses from the iOS trace and independent macOS BLE tests.
  const uint8_t a[] = {0xAA,0x06,0x83,0xBD,0x34,0,0,0x32,0x56,0x02};
  const uint8_t b[] = {0xAA,0x06,0x83,0xA2,0x34,0,0,0x32,0x56,0xE7};
  const uint8_t c[] = {0xAA,0x06,0x83,0x18,0x35,0,0,0x32,0x56,0x5E};
  const uint8_t d[] = {0xAA,0x06,0x83,0x37,0x35,0,0,0x32,0x56,0x7D};
  const uint8_t e[] = {0xAA,0x06,0x83,0x20,0x35,0,0,0x32,0x56,0x66};
  const uint8_t f[] = {0xAA,0x06,0x83,0x0C,0x35,0,0,0x32,0x56,0x52};
  const uint8_t g[] = {0xAA,0x06,0x83,0x1C,0x35,0,0,0x32,0x56,0x62};
  const uint8_t h[] = {0xAA,0x06,0x83,0x26,0x35,0,0,0x32,0x56,0x6C};
  const uint8_t i[] = {0xAA,0x06,0x83,0x2D,0x35,0,0,0x32,0x56,0x73};
  const uint8_t j[] = {0xAA,0x06,0x83,0x3B,0x35,0,0,0x32,0x56,0x81};
  const uint8_t k[] = {0xAA,0x06,0x83,0x38,0x35,0,0,0x32,0x56,0x7E};
  check(a,13501); check(b,13474); check(c,13592); check(d,13623);
  check(e,13600); check(f,13580); check(g,13596); check(h,13606);
  check(i,13613); check(j,13627); check(k,13624);

  Measurement value{123, 4, 5};
  assert(!decode_measurement(nullptr, 10, value));
  assert(!decode_measurement(a, 0, value));
  assert(!decode_measurement(a, 9, value));
  const uint8_t long_frame[11] = {};
  assert(!decode_measurement(long_frame, sizeof(long_frame), value));
  const uint8_t request[] = {0xAA,0x00,0x03,0x03};
  assert(!decode_measurement(request,sizeof(request),value));
  assert(sum8(request+1, 2) == request[3]);
  const uint8_t status[] = {'A','T','+','P','W','R','M','0',13,10};
  assert(!decode_measurement(status,sizeof(status),value));
  uint8_t corrupt[] = {0xAA,0x06,0x83,0xBD,0x34,0,0,0x32,0x56,0x03};
  assert(!decode_measurement(corrupt,sizeof(corrupt),value));
  corrupt[0] = 0xAB; corrupt[9] = 0x02;
  assert(!decode_measurement(corrupt,sizeof(corrupt),value));
  corrupt[0] = 0xAA; corrupt[1] = 0x05;
  corrupt[9] = sum8(corrupt+1,8);
  assert(!decode_measurement(corrupt,sizeof(corrupt),value));
  corrupt[1] = 0x06; corrupt[2] = 0x82;
  corrupt[9] = sum8(corrupt+1,8);
  assert(!decode_measurement(corrupt,sizeof(corrupt),value));
  assert(value.gross_grams == 123 && value.raw_status == 4 && value.battery_raw == 5);

  // Synthetic edge case tests the provisional 32-bit implementation,
  // not a claim about the actual hardware's weight range.
  uint8_t high[] = {0xAA,0x06,0x83,0x12,0x34,0x56,0x78,0,0,0};
  high[9] = sum8(high+1,8);
  assert(decode_measurement(high,sizeof(high),value));
  assert(value.gross_grams == 0x78563412u);
  const float gas = gas_remaining(13.624f,9.3f);
  assert(std::fabs(gas-4.324f) < 0.001f);
  assert(std::fabs(fill_percent(gas,8.0f)-54.05f) < 0.01f);
  assert(gas_remaining(2,3) == 0);
  assert(fill_percent(12,8) == 100);
  assert(fill_percent(0,8) == 0);
  assert(fill_percent(1,0) == 0);
  // December 21 binary capture: configuration writes and measurement notifications.
  struct ConfigFixture { uint8_t frame[20]; uint32_t tare; uint32_t full; };
  const ConfigFixture configurations[] = {
    {{0xAA,0x10,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x11,0x53,0x24,0x00,0x00,0x94,0x43,0x00,0x00,0x70}, 9299, 17300},
    {{0xAA,0x10,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x11,0x53,0x24,0x00,0x00,0xF8,0x43,0x00,0x00,0xD4}, 9299, 17400},
    {{0xAA,0x10,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x11,0xB7,0x24,0x00,0x00,0xF8,0x43,0x00,0x00,0x38}, 9399, 17400},
    {{0xAA,0x10,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x11,0x8C,0x23,0x00,0x00,0xCC,0x42,0x00,0x00,0xDF}, 9100, 17100},
    {{0xAA,0x10,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x11,0x5E,0x24,0x00,0x00,0x9E,0x43,0x00,0x00,0x85}, 9310, 17310},
  };
  ConfigurationReadback readback;
  assert(!readback.available());
  for (const auto &fixture : configurations) {
    assert(readback.accept(fixture.frame, sizeof(fixture.frame)));
    assert(readback.available());
    assert(readback.value().tare_grams == fixture.tare);
    assert(readback.value().full_grams == fixture.full);
    assert(readback.value().capacity_grams() == fixture.full - fixture.tare);
  }
  // Reject missing, stale command echoes, corrupt and impossible configurations.
  assert(!readback.accept(nullptr, 0));
  assert(!readback.available() && readback.value().tare_grams == 0);
  assert(readback.accept(configurations[0].frame, 20));
  assert(!readback.accept(request, sizeof(request)));
  assert(!readback.available());
  assert(!readback.accept(a, sizeof(a)));
  assert(!readback.accept(configurations[0].frame, 19));
  uint8_t bad_config[20];
  for (size_t pos = 0; pos < 20; ++pos) bad_config[pos] = configurations[0].frame[pos];
  bad_config[19] ^= 1;
  assert(!readback.accept(bad_config, 20));
  bad_config[2] = 0x81;
  bad_config[19] = sum8(bad_config+1, 18);
  assert(!readback.accept(bad_config, 20)); // No observed 0x81 response format.
  bad_config[2] = 1;
  for (size_t pos = 0; pos < 4; ++pos) bad_config[15+pos] = bad_config[11+pos];
  bad_config[19] = sum8(bad_config+1, 18);
  assert(!readback.accept(bad_config, 20)); // zero capacity
  assert(readback.accept(configurations[4].frame, 20));
  readback.clear();
  assert(!readback.available() && readback.value().full_grams == 0);

  struct MeasurementFixture { uint8_t frame[10]; uint32_t grams; };
  const MeasurementFixture measurements[] = {
    {{0xAA,0x06,0x83,0x22,0x35,0x00,0x00,0x32,0x55,0x67}, 13602},
    {{0xAA,0x06,0x83,0x2C,0x35,0x00,0x00,0x32,0x55,0x71}, 13612},
    {{0xAA,0x06,0x83,0x2B,0x35,0x00,0x00,0x32,0x55,0x70}, 13611},
    {{0xAA,0x06,0x83,0x24,0x35,0x00,0x00,0x32,0x55,0x69}, 13604},
    {{0xAA,0x06,0x83,0x2C,0x35,0x00,0x00,0x32,0x55,0x71}, 13612},
    {{0xAA,0x06,0x83,0x18,0x35,0x00,0x00,0x32,0x55,0x5D}, 13592},
    {{0xAA,0x06,0x83,0x24,0x35,0x00,0x00,0x32,0x55,0x69}, 13604},
    {{0xAA,0x06,0x83,0x1F,0x35,0x00,0x00,0x32,0x55,0x64}, 13599},
    {{0xAA,0x06,0x83,0x34,0x35,0x00,0x00,0x32,0x55,0x79}, 13620},
    {{0xAA,0x06,0x83,0x21,0x35,0x00,0x00,0x32,0x55,0x66}, 13601},
    {{0xAA,0x06,0x83,0x20,0x35,0x00,0x00,0x32,0x55,0x65}, 13600},
    {{0xAA,0x06,0x83,0x27,0x35,0x00,0x00,0x32,0x55,0x6C}, 13607},
    {{0xAA,0x06,0x83,0x1D,0x35,0x00,0x00,0x32,0x55,0x62}, 13597},
    {{0xAA,0x06,0x83,0x19,0x35,0x00,0x00,0x32,0x55,0x5E}, 13593},
    {{0xAA,0x06,0x83,0x0C,0x35,0x00,0x00,0x32,0x55,0x51}, 13580},
    {{0xAA,0x06,0x83,0x1B,0x35,0x00,0x00,0x32,0x55,0x60}, 13595},
    {{0xAA,0x06,0x83,0x18,0x35,0x00,0x00,0x32,0x55,0x5D}, 13592},
    {{0xAA,0x06,0x83,0x2A,0x35,0x00,0x00,0x32,0x55,0x6F}, 13610},
  };
  for (const auto &fixture : measurements) {
    assert(decode_measurement(fixture.frame, sizeof(fixture.frame), value));
    assert(value.gross_grams == fixture.grams);
    assert(value.raw_status == 50 && value.battery_raw == 85);
  }
  // ESP master: seed, update, conversion, invalid settings and preference key.
  EspConfiguration settings{EspConfiguration::VERSION, 9100, 200, 8000};
  assert(settings.valid() && settings.tare_grams() == 9300 && settings.full_grams() == 17300);
  assert(apply_setting(settings, Setting::CYLINDER_TARE, 9.2f));
  assert(settings.tare_grams() == 9400 && settings.full_grams() == 17400);
  assert(apply_setting(settings, Setting::REGULATOR, 0));
  assert(settings.tare_grams() == 9200);
  assert(apply_setting(settings, Setting::CAPACITY, 8.1f));
  assert(settings.capacity_grams == 8100 && settings.full_grams() == 17300);
  const EspConfiguration unchanged = settings;
  assert(!apply_setting(settings, Setting::CAPACITY, 0));
  assert(!apply_setting(settings, Setting::REGULATOR, -1));
  assert(!apply_setting(settings, Setting::CYLINDER_TARE, 100.001f));
  assert(!apply_setting(settings, Setting::CAPACITY, 100.001f));
  assert(!apply_setting(settings, Setting::REGULATOR, 2001));
  assert(!apply_setting(settings, Setting::CAPACITY, std::numeric_limits<float>::quiet_NaN()));
  assert(!apply_setting(settings, Setting::REGULATOR, std::numeric_limits<float>::infinity()));
  assert(settings == unchanged);
  assert(!EspConfiguration({0, 9100, 200, 8000}).valid());
  assert(!EspConfiguration({1, 9100, 200, 0}).valid());
  assert(!EspConfiguration({1, 9100, 2001, 8000}).valid());
  assert(!EspConfiguration({1, 90000, 2000, 8001}).valid());
  assert(!EspConfiguration({1, 100001, 0, 1}).valid());
  assert(!EspConfiguration({1, 0, 0, 100001}).valid());
  assert(EspConfiguration({1, 90000, 2000, 8000}).valid());

  // The field edited by the user absorbs the excess; other fields never change.
  EspConfiguration limited{1, 9100, 200, 8000};
  assert(apply_setting(limited, Setting::CYLINDER_TARE, 100.0f));
  assert(limited.cylinder_grams == 91800 && limited.regulator_grams == 200 &&
         limited.capacity_grams == 8000 && limited.full_grams() == 100000);
  limited = EspConfiguration{1, 9100, 200, 8000};
  assert(apply_setting(limited, Setting::CAPACITY, 100.0f));
  assert(limited.capacity_grams == 90700 && limited.cylinder_grams == 9100 &&
         limited.regulator_grams == 200 && limited.full_grams() == 100000);
  limited = EspConfiguration{1, 91000, 200, 8000};
  assert(apply_setting(limited, Setting::REGULATOR, 2000));
  assert(limited.regulator_grams == 1000 && limited.cylinder_grams == 91000 &&
         limited.capacity_grams == 8000 && limited.full_grams() == 100000);
  // No remaining regulator budget; an attempted edit republishes the same state.
  limited = EspConfiguration{1, 92000, 0, 8000};
  const EspConfiguration no_room = limited;
  assert(apply_setting(limited, Setting::REGULATOR, 2000));
  assert(limited == no_room);
  // Free space and use it in another edit.
  assert(apply_setting(limited, Setting::CYLINDER_TARE, 91.999f));
  assert(limited.full_grams() == 99999);
  assert(apply_setting(limited, Setting::REGULATOR, 2000));
  assert(limited.regulator_grams == 1 && limited.full_grams() == 100000);
  // One-gram minimum capacity and exact maximum are both supported.
  limited = EspConfiguration{1, 99999, 0, 1};
  assert(apply_setting(limited, Setting::CAPACITY, 100));
  assert(limited.capacity_grams == 1 && limited.valid());
  limited = EspConfiguration{1, 0, 0, 1};
  assert(apply_setting(limited, Setting::CAPACITY, 100));
  assert(limited.capacity_grams == 100000 && limited.valid());
  // An old invalid record cannot be edited into a valid configuration by accident.
  limited = EspConfiguration{1, 100000, 200, 8000};
  assert(!apply_setting(limited, Setting::CYLINDER_TARE, 10.0f));
  assert(!limited.valid());
  assert(configuration_preference_key(0x020000000001ULL) ==
         configuration_preference_key(0x020000000001ULL));
  assert(configuration_preference_key(0x020000000001ULL) !=
         configuration_preference_key(0x020000000002ULL));
  // Regression: the first successful ESP32 observation, then a local change.
  settings = EspConfiguration{EspConfiguration::VERSION, 9100, 200, 8000};
  float measured_gas = gas_remaining(13.647f, settings.tare_grams() / 1000.0f);
  assert(std::fabs(measured_gas - 4.347f) < 0.001f);
  assert(std::fabs(fill_percent(measured_gas, settings.capacity_grams / 1000.0f) - 54.3375f) < 0.01f);
  assert(apply_setting(settings, Setting::REGULATOR, 300));
  measured_gas = gas_remaining(13.647f, settings.tare_grams() / 1000.0f);
  assert(std::fabs(measured_gas - 4.247f) < 0.001f);
  // Cycle settings: validate persisted values and constrain every GUI/API input.
  uint32_t seconds = 300;
  assert(valid_cycle_seconds(30) && valid_cycle_seconds(86400));
  assert(!valid_cycle_seconds(29) && !valid_cycle_seconds(86401));
  assert(normalize_cycle_seconds(5, seconds) && seconds == 30);
  assert(normalize_cycle_seconds(30.49f, seconds) && seconds == 30);
  assert(normalize_cycle_seconds(30.5f, seconds) && seconds == 31);
  assert(normalize_cycle_seconds(90000, seconds) && seconds == 86400);
  assert(!normalize_cycle_seconds(std::numeric_limits<float>::quiet_NaN(), seconds));
  assert(!normalize_cycle_seconds(std::numeric_limits<float>::infinity(), seconds));
  assert(seconds == 86400);
  assert(cycle_preference_key(0x020000000001ULL) != configuration_preference_key(0x020000000001ULL));
  assert(cycle_preference_key(0x020000000001ULL) != cycle_preference_key(0x020000000002ULL));

  CycleSchedule schedule;
  // First connection, then regular cycle at the configured interval.
  assert(schedule.delay_ms(1000, 300000) == 0);
  schedule.record_wake(1000);
  assert(schedule.delay_ms(2000, 300000) == 299000);
  // Changed interval re-arms from the last wake without a premature cycle.
  assert(schedule.delay_ms(11000, 30000) == 20000);
  assert(schedule.delay_ms(11000, 60000) == 50000);
  assert(schedule.delay_ms(11000, 1000) == 20000);
  // Manual refresh requested during cooldown, including repeated presses.
  schedule.request_refresh();
  schedule.request_refresh();
  assert(schedule.delay_ms(11000, 300000) == 20000);
  assert(schedule.delay_ms(30999, 300000) == 1);
  assert(schedule.delay_ms(31000, 300000) == 0);
  schedule.record_wake(31000);
  assert(schedule.delay_ms(32000, 300000) == 299000);
  // Retry is part of the same cycle; next normal wake is measured from it.
  schedule.record_wake(35500);
  schedule.request_refresh();
  assert(schedule.delay_ms(61000, 300000) == 4500);
  assert(schedule.delay_ms(65500, 300000) == 0);
  schedule.record_wake(65500);
  // Indefinitely disabled automatic polling can still be manually refreshed.
  assert(schedule.delay_ms(100000, UINT32_MAX) == UINT32_MAX);
  schedule.request_refresh();
  assert(schedule.delay_ms(100000, UINT32_MAX) == 0);
  // Rollover-safe cooldown, including reconnect within the window.
  schedule.record_wake(UINT32_MAX - 1000);
  schedule.request_refresh();
  assert(schedule.delay_ms(1000, 300000) == 27999);
  assert(schedule.delay_ms(28999, 300000) == 0);

  assert(valid_connection_mode(0) && valid_connection_mode(1));
  assert(!valid_connection_mode(2) && !valid_connection_mode(255));
  assert(connection_preference_key(0x020000000001ULL) != configuration_preference_key(0x020000000001ULL));
  assert(connection_preference_key(0x020000000001ULL) != cycle_preference_key(0x020000000001ULL));
  assert(connection_preference_key(0x020000000001ULL) != connection_preference_key(0x020000000002ULL));
  const auto demand = ConnectionMode::ON_DEMAND;
  const auto persistent = ConnectionMode::PERSISTENT;
  assert(link_action(demand, false, false, true) == LinkAction::CONNECT);
  assert(link_action(demand, false, false, false) == LinkAction::WAIT);
  assert(link_action(demand, false, true, true) == LinkAction::WAIT);
  assert(link_action(demand, true, true, false) == LinkAction::WAIT);
  assert(link_action(demand, true, false, false) == LinkAction::MEASURE);
  assert(link_action(persistent, false, false, true) == LinkAction::WAIT);
  assert(link_action(persistent, true, false, false) == LinkAction::MEASURE);
  assert(!link_loss_is_active(false, false, false));
  assert(link_loss_is_active(true, false, false));
  assert(link_loss_is_active(false, true, false));
  assert(link_loss_is_active(false, false, true));
  CycleSchedule demand_schedule;
  assert(demand_schedule.delay_ms(1000, 1800000) == 0);
  demand_schedule.record_wake(1000);
  assert(demand_schedule.delay_ms(2000, 1800000) == 1799000);
  demand_schedule.request_refresh();
  assert(demand_schedule.delay_ms(2000, 1800000) == 29000);
  assert(demand_schedule.delay_ms(31000, 1800000) == 0);
  demand_schedule.record_wake(61000);
  assert(demand_schedule.delay_ms(61000, 1800000) == 1800000);
  std::cout << "All GasView protocol, cycle and connection tests passed\n";
}

#pragma once

#include "esphome/core/component.h"
#include "esphome/core/preferences.h"
#include "esphome/components/ble_client/ble_client.h"
#include "esphome/components/binary_sensor/binary_sensor.h"
#include "esphome/components/number/number.h"
#include "esphome/components/button/button.h"
#include "esphome/components/sensor/sensor.h"
#include "configuration.h"
#include "cycle.h"
#include "connection.h"
#include "esphome/components/select/select.h"
#include "protocol.h"

#ifdef USE_ESP32
namespace esphome {
namespace gasview {

class GasView : public PollingComponent, public ble_client::BLEClientNode {
 public:
  void setup() override;
  void loop() override {}
  void update() override;
  void dump_config() override;
  void gattc_event_handler(esp_gattc_cb_event_t event, esp_gatt_if_t gattc_if,
                           esp_ble_gattc_cb_param_t *param) override;

  void set_initial_configuration(uint32_t cylinder, uint32_t regulator, uint32_t capacity) {
    esp_master_ = true;
    config_ = EspConfiguration{EspConfiguration::VERSION, cylinder, regulator, capacity};
  }
  void set_cylinder_number(number::Number *n) { cylinder_number_ = n; }
  void set_regulator_number(number::Number *n) { regulator_number_ = n; }
  void set_capacity_number(number::Number *n) { capacity_number_ = n; }
  void set_configuration_saved_sensor(binary_sensor::BinarySensor *s) { saved_sensor_ = s; }
  void control_setting(Setting field, float value);
  void set_cycle_number(number::Number *n) { cycle_number_ = n; }
  void set_refresh_button(button::Button *b) { refresh_button_ = b; }
  void control_cycle_time(float seconds);
  void request_refresh();
  void set_connection_select(select::Select *s) { connection_select_ = s; }
  void set_initial_connection_mode(uint8_t mode) { connection_mode_ = static_cast<ConnectionMode>(mode); }
  void control_connection_mode(size_t index);

  void set_total_tare_weight_sensor(sensor::Sensor *s) { total_tare_sensor_ = s; }
  void set_full_weight_sensor(sensor::Sensor *s) { full_weight_sensor_ = s; }
  void set_nominal_capacity_sensor(sensor::Sensor *s) { capacity_sensor_ = s; }
  void set_tare_weight(float value) { tare_ = value; }
  void set_gas_capacity(float value) { capacity_ = value; }
  void set_gross_weight_sensor(sensor::Sensor *s) { gross_ = s; }
  void set_gas_weight_sensor(sensor::Sensor *s) { gas_ = s; }
  void set_fill_level_sensor(sensor::Sensor *s) { fill_ = s; }
  void set_battery_level_sensor(sensor::Sensor *s) { battery_ = s; }
  void set_raw_status_sensor(sensor::Sensor *s) { raw_status_ = s; }
  void set_failed_requests_sensor(sensor::Sensor *s) { failed_ = s; }
  void set_connected_sensor(binary_sensor::BinarySensor *s) { connected_ = s; }

 protected:
  enum class Phase : uint8_t { IDLE, WAKING, WAITING, RETRY };
  void restore_configuration_();
  void restore_cycle_time_();
  void persist_cycle_time_();
  void publish_save_status_();
  void restore_connection_mode_();
  void persist_connection_mode_();
  void begin_acquisition_();
  void fail_acquisition_(const char *reason);
  void finish_cycle_();
  void park_link_();
  bool on_demand_() const { return connection_mode_ == ConnectionMode::ON_DEMAND; }
  void schedule_cycle_();
  void run_cycle_();
  void persist_configuration_();
  void publish_configuration_();
  void publish_derived_();
  void start_attempt_();
  void send_request_();
  void fail_attempt_(const char *reason);
  void fail_subscription_(const char *reason);
  void reset_link_(bool intentional = false);
  void invalidate_();
  void publish_(const Measurement &measurement);

  bool esp_master_{false};
  bool settings_ready_{false};
  bool save_pending_{false};
  EspConfiguration config_{};
  ESPPreferenceObject preference_;
  ESPPreferenceObject cycle_preference_;
  ESPPreferenceObject connection_preference_;
  ConnectionMode connection_mode_{ConnectionMode::PERSISTENT};
  select::Select *connection_select_{nullptr};
  bool connection_save_pending_{false};
  bool acquiring_{false};
  CycleSchedule cycle_schedule_;
  uint32_t cycle_seconds_{0};
  bool cycle_save_pending_{false};
  number::Number *cycle_number_{nullptr};
  button::Button *refresh_button_{nullptr};
  number::Number *cylinder_number_{nullptr};
  number::Number *regulator_number_{nullptr};
  number::Number *capacity_number_{nullptr};
  binary_sensor::BinarySensor *saved_sensor_{nullptr};
  sensor::Sensor *total_tare_sensor_{nullptr};
  sensor::Sensor *full_weight_sensor_{nullptr};
  sensor::Sensor *capacity_sensor_{nullptr};

  float tare_{0.0f};
  float capacity_{1.0f};
  float last_gross_{0.0f};
  bool last_gross_valid_{false};
  sensor::Sensor *gross_{nullptr};
  sensor::Sensor *gas_{nullptr};
  sensor::Sensor *fill_{nullptr};
  sensor::Sensor *battery_{nullptr};
  sensor::Sensor *raw_status_{nullptr};
  sensor::Sensor *failed_{nullptr};
  binary_sensor::BinarySensor *connected_{nullptr};

  uint16_t handle_{0};
  uint16_t cccd_handle_{0};
  bool ready_{false};
  Phase phase_{Phase::IDLE};
  uint8_t attempt_{0};
  uint32_t failures_{0};
};

class GasViewNumber : public number::Number {
 public:
  void set_parent(GasView *parent) { parent_ = parent; }
  void set_field(uint8_t field) { field_ = static_cast<Setting>(field); }

 protected:
  void control(float value) override {
    if (parent_ != nullptr)
      parent_->control_setting(field_, value);
  }
  GasView *parent_{nullptr};
  Setting field_{Setting::CYLINDER_TARE};
};

class GasViewCycleNumber : public number::Number {
 public:
  void set_parent(GasView *parent) { parent_ = parent; }

 protected:
  void control(float value) override {
    if (parent_ != nullptr)
      parent_->control_cycle_time(value);
  }
  GasView *parent_{nullptr};
};

class GasViewConnectionSelect : public select::Select {
 public:
  void set_parent(GasView *parent) { parent_ = parent; }

 protected:
  void control(size_t index) override {
    if (parent_ != nullptr)
      parent_->control_connection_mode(index);
  }
  GasView *parent_{nullptr};
};

class GasViewRefreshButton : public button::Button {
 public:
  void set_parent(GasView *parent) { parent_ = parent; }

 protected:
  void press_action() override {
    if (parent_ != nullptr)
      parent_->request_refresh();
  }
  GasView *parent_{nullptr};
};

}  // namespace gasview
}  // namespace esphome
#endif

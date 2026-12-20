#pragma once

#include "esphome/core/component.h"
#include "esphome/components/ble_client/ble_client.h"
#include "esphome/components/binary_sensor/binary_sensor.h"
#include "esphome/components/sensor/sensor.h"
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
  void start_attempt_();
  void send_request_();
  void fail_attempt_(const char *reason);
  void fail_subscription_(const char *reason);
  void reset_link_();
  void invalidate_();
  void publish_(const Measurement &measurement);

  float tare_{0.0f};
  float capacity_{1.0f};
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

}  // namespace gasview
}  // namespace esphome
#endif

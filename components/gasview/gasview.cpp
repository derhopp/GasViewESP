#include "gasview.h"
#include "esphome/core/log.h"

#include <limits>

#ifdef USE_ESP32
namespace esphome {
namespace gasview {

static const char *const TAG = "gasview";
static constexpr uint32_t WAKE_DELAY_MS = 500;
static constexpr uint32_t CONFIG_READ_TIMEOUT_MS = 2000;
static constexpr uint32_t RESPONSE_TIMEOUT_MS = 2000;
static constexpr uint32_t RETRY_DELAY_MS = 2000;
static constexpr uint32_t SUBSCRIBE_TIMEOUT_MS = 10000;
static constexpr uint8_t MAX_ATTEMPTS = 2;

void GasView::setup() {
  this->disable_loop();
  if (connected_ != nullptr)
    connected_->publish_state(false);
  if (failed_ != nullptr)
    failed_->publish_state(0);
  this->publish_configuration_();
}

void GasView::dump_config() {
  ESP_LOGCONFIG(TAG, "GasViewESP:");
  ESP_LOGCONFIG(TAG, "  Configuration source: %s", device_readback_ ? "experimental FFE1 readback" : "local YAML");
  if (!device_readback_)
    ESP_LOGCONFIG(TAG, "  Tare: %.3f kg; nominal gas capacity: %.3f kg", tare_, capacity_);
  LOG_SENSOR("  ", "Total tare weight", total_tare_sensor_);
  LOG_SENSOR("  ", "Full weight", full_weight_sensor_);
  LOG_SENSOR("  ", "Nominal capacity", capacity_sensor_);
  LOG_UPDATE_INTERVAL(this);
  LOG_SENSOR("  ", "Gross weight", gross_);
  LOG_SENSOR("  ", "Gas weight", gas_);
  LOG_SENSOR("  ", "Fill level", fill_);
  LOG_SENSOR("  ", "Estimated battery", battery_);
  LOG_SENSOR("  ", "Raw status", raw_status_);
  LOG_SENSOR("  ", "Failed requests", failed_);
}

void GasView::update() {
  if (!ready_ || phase_ != Phase::IDLE)
    return;
  attempt_ = 0;
  if (device_readback_)
    this->read_configuration_();
  else
    this->start_attempt_();
}

// A standard ATT READ only. No guessed application command, configuration
// write, or assumption that the last characteristic value is stored settings.
void GasView::read_configuration_() {
  phase_ = Phase::READING_CONFIG;
  if (!can_read_) {
    this->finish_configuration_read_(nullptr, 0);
    return;
  }
  const auto status = esp_ble_gattc_read_char(
      this->parent()->get_gattc_if(), this->parent()->get_conn_id(), handle_,
      ESP_GATT_AUTH_REQ_NONE);
  if (status != ESP_OK) {
    this->finish_configuration_read_(nullptr, 0);
    return;
  }
  this->set_timeout("config_read", CONFIG_READ_TIMEOUT_MS, [this]() {
    if (phase_ == Phase::READING_CONFIG)
      this->finish_configuration_read_(nullptr, 0);
  });
}

void GasView::finish_configuration_read_(const uint8_t *data, size_t size) {
  if (!ready_ || phase_ != Phase::READING_CONFIG)
    return;
  this->cancel_timeout("config_read");
  const bool had_value = readback_.available();
  const auto previous = readback_.value();
  if (readback_.accept(data, size)) {
    const auto &current = readback_.value();
    tare_ = static_cast<float>(current.tare_grams) / 1000.0f;
    capacity_ = static_cast<float>(current.capacity_grams()) / 1000.0f;
    if (!had_value || previous.tare_grams != current.tare_grams ||
        previous.full_grams != current.full_grams) {
      ESP_LOGI(TAG, "Experimental configuration readback changed: tare %.3f kg, capacity %.3f kg",
               tare_, capacity_);
      // Do not mix previous derived states with changed configuration.
      const float unknown = std::numeric_limits<float>::quiet_NaN();
      if (gas_ != nullptr) gas_->publish_state(unknown);
      if (fill_ != nullptr) fill_->publish_state(unknown);
    }
  } else {
    ESP_LOGW(TAG, "No valid configuration readback; net gas and fill level unavailable");
    const float unknown = std::numeric_limits<float>::quiet_NaN();
    tare_ = unknown;
    capacity_ = unknown;
    if (gas_ != nullptr) gas_->publish_state(unknown);
    if (fill_ != nullptr) fill_->publish_state(unknown);
  }
  this->publish_configuration_();
  this->start_attempt_();
}

void GasView::publish_configuration_() {
  const float unknown = std::numeric_limits<float>::quiet_NaN();
  const bool available = this->configuration_available_();
  if (total_tare_sensor_ != nullptr)
    total_tare_sensor_->publish_state(available ? tare_ : unknown);
  if (capacity_sensor_ != nullptr)
    capacity_sensor_->publish_state(available ? capacity_ : unknown);
  if (full_weight_sensor_ != nullptr)
    full_weight_sensor_->publish_state(available ? tare_ + capacity_ : unknown);
  if (readback_sensor_ != nullptr)
    readback_sensor_->publish_state(device_readback_ && readback_.available());
}

void GasView::start_attempt_() {
  if (!ready_)
    return;
  ++attempt_;
  phase_ = Phase::WAKING;
  uint8_t wake[] = {'A', 'T', '+', 'O', 'P', 'E', 'N'};
  const auto status = esp_ble_gattc_write_char(
      this->parent()->get_gattc_if(), this->parent()->get_conn_id(), handle_,
      sizeof(wake), wake, ESP_GATT_WRITE_TYPE_NO_RSP, ESP_GATT_AUTH_REQ_NONE);
  if (status != ESP_OK) {
    this->fail_attempt_("AT+OPEN write failed");
    return;
  }
  this->set_timeout("wake", WAKE_DELAY_MS, [this]() { this->send_request_(); });
}

void GasView::send_request_() {
  if (!ready_ || phase_ != Phase::WAKING)
    return;
  uint8_t request[] = {0xAA, 0x00, 0x03, 0x03};
  phase_ = Phase::WAITING;
  const auto status = esp_ble_gattc_write_char(
      this->parent()->get_gattc_if(), this->parent()->get_conn_id(), handle_,
      sizeof(request), request, ESP_GATT_WRITE_TYPE_RSP, ESP_GATT_AUTH_REQ_NONE);
  if (status != ESP_OK) {
    this->fail_attempt_("Measurement write failed");
    return;
  }
  this->set_timeout("response", RESPONSE_TIMEOUT_MS, [this]() {
    if (phase_ == Phase::WAITING)
      this->fail_attempt_("Measurement notification timed out");
  });
}

void GasView::fail_attempt_(const char *reason) {
  this->cancel_timeout("wake");
  this->cancel_timeout("response");
  ESP_LOGW(TAG, "%s (attempt %u)", reason, static_cast<unsigned>(attempt_));
  ++failures_;
  if (failed_ != nullptr)
    failed_->publish_state(static_cast<float>(failures_));
  if (ready_ && attempt_ < MAX_ATTEMPTS) {
    phase_ = Phase::RETRY;
    this->set_timeout("retry", RETRY_DELAY_MS, [this]() {
      if (ready_ && phase_ == Phase::RETRY)
        this->start_attempt_();
    });
    return;
  }
  phase_ = Phase::IDLE;
  this->status_set_warning();
  this->invalidate_();
}

void GasView::invalidate_() {
  const float unknown = std::numeric_limits<float>::quiet_NaN();
  for (auto *s : {gross_, gas_, fill_, battery_, raw_status_}) {
    if (s != nullptr)
      s->publish_state(unknown);
  }
}

void GasView::reset_link_() {
  this->cancel_timeout("subscribe");
  this->cancel_timeout("config_read");
  this->cancel_timeout("first");
  this->cancel_timeout("wake");
  this->cancel_timeout("response");
  this->cancel_timeout("retry");
  const bool was_ready = ready_;
  ready_ = false;
  phase_ = Phase::IDLE;
  handle_ = 0;
  cccd_handle_ = 0;
  can_read_ = false;
  if (device_readback_) {
    readback_.clear();
    tare_ = std::numeric_limits<float>::quiet_NaN();
    capacity_ = std::numeric_limits<float>::quiet_NaN();
    this->publish_configuration_();
  }
  if (connected_ != nullptr)
    connected_->publish_state(false);
  if (was_ready)
    this->invalidate_();
  this->status_set_warning();
}

void GasView::fail_subscription_(const char *reason) {
  ESP_LOGW(TAG, "%s; reconnecting", reason);
  this->reset_link_();
  this->parent()->disconnect();
}

void GasView::publish_(const Measurement &measurement) {
  const float gross = static_cast<float>(measurement.gross_grams) / 1000.0f;
  const bool config_available = this->configuration_available_();
  const float gas = config_available ? gas_remaining(gross, tare_) :
                                      std::numeric_limits<float>::quiet_NaN();
  if (gross_ != nullptr)
    gross_->publish_state(gross);
  if (gas_ != nullptr)
    gas_->publish_state(gas);
  if (fill_ != nullptr)
    fill_->publish_state(config_available ? fill_percent(gas, capacity_) :
                                            std::numeric_limits<float>::quiet_NaN());
  if (battery_ != nullptr) {
    const float value = measurement.battery_raw <= 100
                            ? static_cast<float>(measurement.battery_raw)
                            : std::numeric_limits<float>::quiet_NaN();
    battery_->publish_state(value);
  }
  if (raw_status_ != nullptr)
    raw_status_->publish_state(measurement.raw_status);
  ESP_LOGD(TAG, "Gross %.3f kg, gas %.3f kg, raw status %u, battery candidate %u",
           gross, gas, static_cast<unsigned>(measurement.raw_status),
           static_cast<unsigned>(measurement.battery_raw));
}

void GasView::gattc_event_handler(esp_gattc_cb_event_t event, esp_gatt_if_t gattc_if,
                                  esp_ble_gattc_cb_param_t *param) {
  switch (event) {
    case ESP_GATTC_OPEN_EVT:
      if (param->open.status != ESP_GATT_OK)
        this->reset_link_();
      break;
    case ESP_GATTC_DISCONNECT_EVT:
    case ESP_GATTC_CLOSE_EVT:
      this->reset_link_();
      break;
    case ESP_GATTC_SEARCH_CMPL_EVT: {
      if (param->search_cmpl.status != ESP_GATT_OK) {
        this->fail_subscription_("GATT discovery failed");
        break;
      }
      auto *chr = this->parent()->get_characteristic(0xFFE0, 0xFFE1);
      auto *cccd = this->parent()->get_descriptor(0xFFE0, 0xFFE1, 0x2902);
      constexpr uint8_t required = ESP_GATT_CHAR_PROP_BIT_NOTIFY |
                                   ESP_GATT_CHAR_PROP_BIT_WRITE |
                                   ESP_GATT_CHAR_PROP_BIT_WRITE_NR;
      if (chr == nullptr || cccd == nullptr || (chr->properties & required) != required) {
        this->fail_subscription_("Required FFE1 characteristic or CCCD not found");
        break;
      }
      handle_ = chr->handle;
      can_read_ = (chr->properties & ESP_GATT_CHAR_PROP_BIT_READ) != 0;
      cccd_handle_ = cccd->handle;
      this->set_timeout("subscribe", SUBSCRIBE_TIMEOUT_MS, [this]() {
        if (!ready_)
          this->fail_subscription_("Notification subscription timed out");
      });
      const auto status = esp_ble_gattc_register_for_notify(
          gattc_if, this->parent()->get_remote_bda(), handle_);
      if (status != ESP_OK)
        this->fail_subscription_("Notification registration failed");
      break;
    }
    case ESP_GATTC_REG_FOR_NOTIFY_EVT:
      // ESPHome's standard V1 BLE client writes the CCCD automatically.
      if (handle_ != 0 && param->reg_for_notify.handle == handle_ &&
          param->reg_for_notify.status != ESP_GATT_OK)
        this->fail_subscription_("Notification registration rejected");
      break;
    case ESP_GATTC_WRITE_DESCR_EVT:
      if (cccd_handle_ == 0 || param->write.handle != cccd_handle_ || ready_)
        break;
      if (param->write.status != ESP_GATT_OK) {
        this->fail_subscription_("CCCD write rejected");
        break;
      }
      this->cancel_timeout("subscribe");
      this->node_state = esp32_ble_tracker::ClientState::ESTABLISHED;
      ready_ = true;
      if (connected_ != nullptr)
        connected_->publish_state(true);
      this->set_timeout("first", 0, [this]() { this->update(); });
      break;
    case ESP_GATTC_READ_CHAR_EVT:
      if (ready_ && phase_ == Phase::READING_CONFIG && param->read.handle == handle_) {
        if (param->read.status == ESP_GATT_OK)
          this->finish_configuration_read_(param->read.value, param->read.value_len);
        else
          this->finish_configuration_read_(nullptr, 0);
      }
      break;
    case ESP_GATTC_WRITE_CHAR_EVT:
      if (ready_ && param->write.handle == handle_ &&
          param->write.status != ESP_GATT_OK &&
          (phase_ == Phase::WAKING || phase_ == Phase::WAITING))
        this->fail_attempt_("GATT write rejected");
      break;
    case ESP_GATTC_NOTIFY_EVT: {
      if (!ready_ || param->notify.handle != handle_ || phase_ != Phase::WAITING)
        break;
      Measurement measurement{};
      if (!decode_measurement(param->notify.value, param->notify.value_len, measurement)) {
        // ASCII status, command echoes and corrupt frames cannot satisfy a request.
        ESP_LOGV(TAG, "Ignoring non-measurement or invalid notification");
        break;
      }
      this->cancel_timeout("response");
      phase_ = Phase::IDLE;
      if (this->configuration_available_())
        this->status_clear_warning();
      else
        this->status_set_warning();
      this->publish_(measurement);
      break;
    }
    default:
      break;
  }
}

}  // namespace gasview
}  // namespace esphome
#endif

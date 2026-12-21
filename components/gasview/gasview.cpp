#include "gasview.h"
#include "esphome/core/log.h"

#include <limits>

#ifdef USE_ESP32
namespace esphome {
namespace gasview {

static const char *const TAG = "gasview";
static constexpr uint32_t WAKE_DELAY_MS = 500;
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
  if (esp_master_)
    this->restore_configuration_();
  settings_ready_ = true;
  this->publish_configuration_();
}

void GasView::dump_config() {
  ESP_LOGCONFIG(TAG, "GasViewESP:");
  ESP_LOGCONFIG(TAG, "  Configuration source: %s", esp_master_ ? "ESP32 preferences" : "fixed local YAML");
  ESP_LOGCONFIG(TAG, "  Tare: %.3f kg; nominal gas capacity: %.3f kg", tare_, capacity_);
  LOG_NUMBER("  ", "Cylinder tare", cylinder_number_);
  LOG_NUMBER("  ", "Regulator weight", regulator_number_);
  LOG_NUMBER("  ", "Gas capacity setting", capacity_number_);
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
  // A failed preference save can be retried even while BLE is offline.
  if (save_pending_)
    this->persist_configuration_();
  if (!ready_ || phase_ != Phase::IDLE)
    return;
  attempt_ = 0;
  this->start_attempt_();
}

void GasView::restore_configuration_() {
  preference_ = global_preferences->make_preference<EspConfiguration>(
      configuration_preference_key(this->parent()->get_address()), true);
  EspConfiguration restored{};
  const bool loaded = preference_.load(&restored);
  if (loaded && restored.valid()) {
    config_ = restored;
    ESP_LOGI(TAG, "Restored ESP-owned cylinder configuration");
    if (saved_sensor_ != nullptr)
      saved_sensor_->publish_state(true);
  } else {
    if (loaded)
      ESP_LOGW(TAG, "Saved cylinder configuration is invalid or exceeds new limits; using YAML initial values");
    else
      ESP_LOGI(TAG, "No saved cylinder configuration; using YAML initial values");
    save_pending_ = true;
    this->persist_configuration_();
  }
}

void GasView::persist_configuration_() {
  if (!esp_master_ || !save_pending_)
    return;
  // Writes happen only when settings change, on initial setup, or on retry.
  // Flush now so an ordinary immediate reboot preserves the change.
  const bool saved = preference_.save(&config_) && global_preferences->sync();
  save_pending_ = !saved;
  if (saved_sensor_ != nullptr)
    saved_sensor_->publish_state(saved);
  if (!saved)
    ESP_LOGW(TAG, "Configuration is active in RAM but flash save failed; will retry");
}

void GasView::control_setting(Setting field, float value) {
  if (!esp_master_ || !settings_ready_)
    return;
  EspConfiguration next = config_;
  if (!apply_setting(next, field, value)) {
    ESP_LOGW(TAG, "Rejected invalid cylinder setting");
    this->publish_configuration_();
    return;
  }
  if (!(next == config_)) {
    config_ = next;
    save_pending_ = true;
    this->persist_configuration_();
  }
  this->publish_configuration_();
  this->publish_derived_();
}

void GasView::publish_configuration_() {
  if (esp_master_) {
    tare_ = static_cast<float>(config_.tare_grams()) / 1000.0f;
    capacity_ = static_cast<float>(config_.capacity_grams) / 1000.0f;
    if (cylinder_number_ != nullptr)
      cylinder_number_->publish_state(static_cast<float>(config_.cylinder_grams) / 1000.0f);
    if (regulator_number_ != nullptr)
      regulator_number_->publish_state(static_cast<float>(config_.regulator_grams));
    if (capacity_number_ != nullptr)
      capacity_number_->publish_state(capacity_);
  }
  if (total_tare_sensor_ != nullptr)
    total_tare_sensor_->publish_state(tare_);
  if (capacity_sensor_ != nullptr)
    capacity_sensor_->publish_state(capacity_);
  if (full_weight_sensor_ != nullptr)
    full_weight_sensor_->publish_state(esp_master_ ? static_cast<float>(config_.full_grams()) / 1000.0f :
                                                  tare_ + capacity_);
}

void GasView::publish_derived_() {
  const float unknown = std::numeric_limits<float>::quiet_NaN();
  const float gas = last_gross_valid_ ? gas_remaining(last_gross_, tare_) : unknown;
  if (gas_ != nullptr)
    gas_->publish_state(gas);
  if (fill_ != nullptr)
    fill_->publish_state(last_gross_valid_ ? fill_percent(gas, capacity_) : unknown);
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
  last_gross_valid_ = false;
  const float unknown = std::numeric_limits<float>::quiet_NaN();
  for (auto *s : {gross_, gas_, fill_, battery_, raw_status_}) {
    if (s != nullptr)
      s->publish_state(unknown);
  }
}

void GasView::reset_link_() {
  this->cancel_timeout("subscribe");
  this->cancel_timeout("first");
  this->cancel_timeout("wake");
  this->cancel_timeout("response");
  this->cancel_timeout("retry");
  const bool was_ready = ready_;
  ready_ = false;
  phase_ = Phase::IDLE;
  handle_ = 0;
  cccd_handle_ = 0;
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
  last_gross_ = gross;
  last_gross_valid_ = true;
  if (gross_ != nullptr)
    gross_->publish_state(gross);
  this->publish_derived_();
  if (battery_ != nullptr) {
    const float value = measurement.battery_raw <= 100
                            ? static_cast<float>(measurement.battery_raw)
                            : std::numeric_limits<float>::quiet_NaN();
    battery_->publish_state(value);
  }
  if (raw_status_ != nullptr)
    raw_status_->publish_state(measurement.raw_status);
  ESP_LOGD(TAG, "Gross %.3f kg, gas %.3f kg, raw status %u, battery candidate %u",
           gross, gas_remaining(gross, tare_), static_cast<unsigned>(measurement.raw_status),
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
      this->status_clear_warning();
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

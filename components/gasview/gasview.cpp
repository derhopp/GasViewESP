#include "gasview.h"
#include "esphome/core/log.h"
#include "esphome/core/hal.h"

#include <limits>

#ifdef USE_ESP32
namespace esphome {
namespace gasview {

static const char *const TAG = "gasview";
static constexpr uint32_t WAKE_DELAY_MS = 500;
static constexpr uint32_t RESPONSE_TIMEOUT_MS = 2000;
static constexpr uint32_t RETRY_DELAY_MS = 2000;
static constexpr uint32_t SUBSCRIBE_TIMEOUT_MS = 10000;
static constexpr uint32_t ACQUISITION_TIMEOUT_MS = 30000;
static constexpr uint32_t LINK_SETTLE_MS = 1000;
static constexpr uint8_t MAX_ATTEMPTS = 2;

void GasView::setup() {
  this->disable_loop();
  // Use one re-armable deadline for regular, reconnect and manual cycles.
  // PollingComponent starts its own poller before calling setup().
  this->stop_poller();
  if (connected_ != nullptr)
    connected_->publish_state(false);
  if (failed_ != nullptr)
    failed_->publish_state(0);
  if (esp_master_)
    this->restore_configuration_();
  if (cycle_number_ != nullptr)
    this->restore_cycle_time_();
  if (connection_select_ != nullptr) {
    this->restore_connection_mode_();
    this->parent()->set_auto_connect(!this->on_demand_());
  }
  settings_ready_ = true;
  this->publish_configuration_();
  this->publish_save_status_();
  // Keep failed flash saves retryable even when the BLE link is offline.
  this->set_interval("save", MIN_CYCLE_MS, [this]() {
    this->persist_configuration_();
    this->persist_cycle_time_();
    this->persist_connection_mode_();
  });
  if (this->on_demand_())
    this->request_refresh();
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
  LOG_NUMBER("  ", "Cycle time", cycle_number_);
  LOG_BUTTON("  ", "Refresh", refresh_button_);
  LOG_SELECT("  ", "Connection mode", connection_select_);
  LOG_UPDATE_INTERVAL(this);
  LOG_SENSOR("  ", "Gross weight", gross_);
  LOG_SENSOR("  ", "Gas weight", gas_);
  LOG_SENSOR("  ", "Fill level", fill_);
  LOG_SENSOR("  ", "Estimated battery", battery_);
  LOG_SENSOR("  ", "Raw status", raw_status_);
  LOG_SENSOR("  ", "Failed requests", failed_);
}

void GasView::update() { this->request_refresh(); }

void GasView::request_refresh() {
  // The in-flight measurement already satisfies a manual request. Do not
  // queue extra BLE traffic if a wake, response or retry is in progress.
  if (phase_ != Phase::IDLE || acquiring_)
    return;
  cycle_schedule_.request_refresh();
  this->schedule_cycle_();
}

void GasView::schedule_cycle_() {
  this->cancel_timeout("cycle");
  if (phase_ != Phase::IDLE || acquiring_ || (!ready_ && !this->on_demand_()))
    return;
  const uint32_t delay = cycle_schedule_.delay_ms(millis(), this->get_update_interval());
  if (delay != UINT32_MAX)
    this->set_timeout("cycle", delay, [this]() { this->run_cycle_(); });
}

void GasView::run_cycle_() {
  if (phase_ != Phase::IDLE || acquiring_ || (!ready_ && !this->on_demand_()))
    return;
  // Recheck the deadline when the timeout fires, even if a setting or
  // connection changed after it was scheduled.
  if (cycle_schedule_.delay_ms(millis(), this->get_update_interval()) != 0) {
    this->schedule_cycle_();
    return;
  }
  using esp32_ble_tracker::ClientState;
  const auto state = this->parent()->state();
  const auto action = link_action(connection_mode_, ready_, false,
                                  state == ClientState::IDLE || state == ClientState::INIT);
  if (action == LinkAction::CONNECT) {
    this->begin_acquisition_();
  } else if (action == LinkAction::MEASURE) {
    attempt_ = 0;
    this->start_attempt_();
  } else if (this->on_demand_()) {
    // Let ESPHome finish asynchronous link teardown before reconnecting.
    this->set_timeout("cycle", LINK_SETTLE_MS, [this]() { this->run_cycle_(); });
  }
}

void GasView::restore_connection_mode_() {
  connection_preference_ = global_preferences->make_preference<uint8_t>(
      connection_preference_key(this->parent()->get_address()), true);
  uint8_t stored = 0;
  if (connection_preference_.load(&stored) && valid_connection_mode(stored)) {
    connection_mode_ = static_cast<ConnectionMode>(stored);
  } else {
    connection_save_pending_ = true;
    this->persist_connection_mode_();
  }
  connection_select_->publish_state(static_cast<size_t>(connection_mode_));
}

void GasView::persist_connection_mode_() {
  if (connection_select_ == nullptr || !connection_save_pending_)
    return;
  const uint8_t value = static_cast<uint8_t>(connection_mode_);
  connection_save_pending_ = !(connection_preference_.save(&value) && global_preferences->sync());
  this->publish_save_status_();
  if (connection_save_pending_)
    ESP_LOGW(TAG, "Connection mode active in RAM but flash save failed; will retry");
}

void GasView::control_connection_mode(size_t index) {
  if (connection_select_ == nullptr || !settings_ready_ || index > 1)
    return;
  const auto next = static_cast<ConnectionMode>(index);
  if (next != connection_mode_) {
    connection_mode_ = next;
    connection_save_pending_ = true;
    this->persist_connection_mode_();
    if (this->on_demand_()) {
      // Finish an active cycle; adopt an ongoing persistent acquisition.
      using esp32_ble_tracker::ClientState;
      const auto state = this->parent()->state();
      if (!ready_ && !acquiring_ &&
          (state == ClientState::DISCOVERED || state == ClientState::CONNECTING ||
           state == ClientState::CONNECTED || state == ClientState::ESTABLISHED)) {
        this->begin_acquisition_();
      } else if (phase_ == Phase::IDLE && !acquiring_) {
        this->park_link_();
      }
      this->schedule_cycle_();
    } else {
      this->parent()->set_enabled(true);
      this->parent()->set_auto_connect(true);
      this->schedule_cycle_();
    }
  }
  connection_select_->publish_state(static_cast<size_t>(connection_mode_));
}

void GasView::begin_acquisition_() {
  acquiring_ = true;
  ESP_LOGD(TAG, "On-demand: acquiring BLE connection");
  this->set_timeout("acquire", ACQUISITION_TIMEOUT_MS, [this]() {
    if (acquiring_)
      this->fail_acquisition_("BLE connection/discovery timed out");
  });
  this->parent()->set_enabled(true);
  this->parent()->set_auto_connect(true);
}

void GasView::fail_acquisition_(const char *reason) {
  ESP_LOGW(TAG, "%s", reason);
  ++failures_;
  if (failed_ != nullptr)
    failed_->publish_state(static_cast<float>(failures_));
  this->invalidate_();
  this->status_set_warning();
  // Back off even when no wake was sent: prevent a tight connect loop.
  cycle_schedule_.record_wake(millis());
  if (this->on_demand_()) {
    this->park_link_();
    this->schedule_cycle_();
  } else {
    this->reset_link_();
    this->parent()->disconnect();
  }
}

void GasView::park_link_() {
  // Clear local state before closing; later close events are ignored.
  // Keep the scanner and other BLE clients running.
  this->parent()->set_auto_connect(false);
  this->reset_link_(true);
  using esp32_ble_tracker::ClientState;
  const auto state = this->parent()->state();
  if (state == ClientState::CONNECTING || state == ClientState::CONNECTED ||
      state == ClientState::ESTABLISHED)
    this->parent()->disconnect();
  ESP_LOGD(TAG, "On-demand: BLE auto-connect disabled between measurements");
}

void GasView::finish_cycle_() {
  if (this->on_demand_())
    this->park_link_();
  this->schedule_cycle_();
}

void GasView::restore_cycle_time_() {
  cycle_preference_ = global_preferences->make_preference<uint32_t>(
      cycle_preference_key(this->parent()->get_address()), true);
  cycle_seconds_ = this->get_update_interval() / 1000u;
  uint32_t restored = 0;
  if (cycle_preference_.load(&restored) && valid_cycle_seconds(restored)) {
    cycle_seconds_ = restored;
    ESP_LOGI(TAG, "Restored cycle time: %u s", static_cast<unsigned>(cycle_seconds_));
  } else {
    cycle_save_pending_ = true;
    this->persist_cycle_time_();
  }
  this->set_update_interval(cycle_seconds_ * 1000u);
  cycle_number_->publish_state(static_cast<float>(cycle_seconds_));
}

void GasView::persist_cycle_time_() {
  if (cycle_number_ == nullptr || !cycle_save_pending_)
    return;
  cycle_save_pending_ = !(cycle_preference_.save(&cycle_seconds_) && global_preferences->sync());
  this->publish_save_status_();
  if (cycle_save_pending_)
    ESP_LOGW(TAG, "Cycle time active in RAM but flash save failed; will retry");
}

void GasView::control_cycle_time(float seconds) {
  if (cycle_number_ == nullptr || !settings_ready_)
    return;
  uint32_t accepted = cycle_seconds_;
  if (!normalize_cycle_seconds(seconds, accepted)) {
    cycle_number_->publish_state(static_cast<float>(cycle_seconds_));
    return;
  }
  if (accepted != cycle_seconds_) {
    cycle_seconds_ = accepted;
    this->set_update_interval(cycle_seconds_ * 1000u);
    cycle_save_pending_ = true;
    this->persist_cycle_time_();
    this->schedule_cycle_();
  }
  cycle_number_->publish_state(static_cast<float>(cycle_seconds_));
}

void GasView::publish_save_status_() {
  if (saved_sensor_ != nullptr)
    saved_sensor_->publish_state(!save_pending_ && !cycle_save_pending_ && !connection_save_pending_);
}

void GasView::restore_configuration_() {
  preference_ = global_preferences->make_preference<EspConfiguration>(
      configuration_preference_key(this->parent()->get_address()), true);
  EspConfiguration restored{};
  const bool loaded = preference_.load(&restored);
  if (loaded && restored.valid()) {
    config_ = restored;
    ESP_LOGI(TAG, "Restored ESP-owned cylinder configuration");
    this->publish_save_status_();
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
  this->publish_save_status_();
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
  // Every wake (including the existing bounded failure retry) moves the
  // next regular/manual cycle beyond the device's 30-second cooldown.
  cycle_schedule_.record_wake(millis());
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
  this->finish_cycle_();
}

void GasView::invalidate_() {
  last_gross_valid_ = false;
  const float unknown = std::numeric_limits<float>::quiet_NaN();
  for (auto *s : {gross_, gas_, fill_, battery_, raw_status_}) {
    if (s != nullptr)
      s->publish_state(unknown);
  }
}

void GasView::reset_link_(bool intentional) {
  this->cancel_timeout("acquire");
  this->cancel_timeout("subscribe");
  this->cancel_timeout("first");
  this->cancel_timeout("cycle");
  this->cancel_timeout("wake");
  this->cancel_timeout("response");
  this->cancel_timeout("retry");
  ready_ = false;
  acquiring_ = false;
  phase_ = Phase::IDLE;
  handle_ = 0;
  cccd_handle_ = 0;
  if (connected_ != nullptr)
    connected_->publish_state(false);
  if (!intentional) {
    this->invalidate_();
    this->status_set_warning();
  }
}

void GasView::fail_subscription_(const char *reason) {
  if (acquiring_ || this->on_demand_()) {
    this->fail_acquisition_(reason);
    return;
  }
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
      if (param->open.status != ESP_GATT_OK && param->open.status != ESP_GATT_ALREADY_OPEN) {
        if (acquiring_)
          this->fail_acquisition_("BLE connection open failed");
        else if (!this->on_demand_())
          this->reset_link_();
      } else if (this->on_demand_() && !acquiring_ && !ready_) {
        this->parent()->disconnect();
      }
      break;
    case ESP_GATTC_DISCONNECT_EVT:
    case ESP_GATTC_CLOSE_EVT:
      if (link_loss_is_active(ready_, acquiring_, handle_ != 0)) {
        if (acquiring_ || this->on_demand_())
          this->fail_acquisition_("BLE link lost during acquisition/measurement");
        else
          this->reset_link_();
      }
      // Ignore planned close and duplicate events after local state reset.
      break;
    case ESP_GATTC_SEARCH_CMPL_EVT: {
      if (this->on_demand_() && !acquiring_) {
        this->parent()->disconnect();
        break;
      }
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
      this->cancel_timeout("acquire");
      acquiring_ = false;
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
      this->finish_cycle_();
      break;
    }
    default:
      break;
  }
}

}  // namespace gasview
}  // namespace esphome
#endif

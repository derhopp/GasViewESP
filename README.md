# GasViewESP

ESPHome external component for IGT iGasView Bluetooth LE gas cylinder scales, providing local gas level monitoring in Home Assistant without the vendor app or cloud.

**Development status:** experimental. The BLE measurement protocol has been tested with macOS/Python Bleak and a physical ESP32. The ESP32 returned valid gross weight and battery data while operating as a Bluetooth proxy. Long-term reliability, configuration persistence on hardware and other scale models are still to be tested.

## Features

- Native ESPHome BLE client; no custom Home Assistant integration required.
- Gross weight (kg), calculated gas remaining (kg) and fill level (%).
- ESP32 as the single source of truth for cylinder settings, with persistent, editable Home Assistant Number entities.
- Separate cylinder tare, regulator weight and nominal gas capacity.
- Instant recalculation using the latest valid gross weight after a setting changes.
- Optional estimated battery, raw status, failed request counter, BLE subscription status and configuration save status.
- Checksum-validated notifications, timed wake-up, bounded retry and automatic BLE reconnection through ESPHome.
- No vendor account, cloud service or Android device required.

## Hardware

Use a BLE-capable ESP32 with ESPHome, within radio range of the scale. ESP32-S2 and ESP8266 are not supported. The original ESP32 and ESP32-C3 are CI build targets. Keep ordinary non-explosion-protected electronics outside potentially explosive areas. Use the scale according to its manufacturer instructions.

## Installation

The example uses the current development code on main (not a release tag). Add it to an existing ESPHome node with Wi-Fi and the native API configured, adjusting the board and framework to match your device. Replace the example MAC address and initial values. Close the vendor app while testing; simultaneous connections are unverified.

```yaml
external_components:
  - source:
      type: git
      url: https://github.com/derhopp/GasViewESP
      ref: main
    components: [gasview]
    refresh: 1h

esp32_ble_tracker:

ble_client:
  - mac_address: "02:00:00:00:00:01"  # Replace with the scale's public MAC
    id: gas_scale

sensor:
  - platform: gasview
    ble_client_id: gas_scale
    configuration_source: esp
    update_interval: 5min
    cylinder_tare_weight:
      name: "Cylinder Tare Weight"
      initial_value: 9.10
    regulator_weight:
      name: "Regulator Weight"
      initial_value: 200
    gas_capacity_setting:
      name: "Gas Capacity Setting"
      initial_value: 8.00
    gross_weight:
      name: "Gas Cylinder Gross Weight"
    gas_weight:
      name: "Gas Remaining"
    fill_level:
      name: "Gas Fill Level"
    battery_level:
      name: "Gas Scale Estimated Battery"
    total_tare_weight:
      name: "Total Tare Weight"
    full_weight:
      name: "Full Cylinder Weight"
    nominal_capacity:
      name: "Gas Capacity"
    configuration_saved:
      name: "Configuration Saved"
    raw_status:
      name: "Gas Scale Raw Status"
    failed_requests:
      name: "Gas Scale Failed Requests"
    connected:
      name: "Gas Scale Connected"
```

The optional RSSI sensor can be configured separately using ESPHome's built-in BLE client RSSI sensor. Append this entry to the existing sensor list:

```yaml
  - platform: ble_client
    type: rssi
    ble_client_id: gas_scale
    name: "Gas Scale RSSI"
```

## Configuration

| Option | Required | Description |
| --- | --- | --- |
| ble_client_id | Yes | ESPHome BLE client targeting the scale |
| configuration_source | No | esp (recommended persistent settings) or local (legacy fixed YAML, default for compatibility) |
| cylinder_tare_weight | ESP mode | Number entity; initial_value in kg, range 0–100 kg, step 0.001 kg |
| regulator_weight | ESP mode | Number entity; initial_value in g, range 0–2000 g, step 1 g |
| gas_capacity_setting | ESP mode | Number entity; initial_value in kg, range 0.001–100 kg, step 0.001 kg |
| tare_weight | Local only | Required in legacy mode; combined tare in kg, 0–100 kg |
| gas_capacity | Local only | Required in legacy mode; nominal gas mass in kg, 0.001–100 kg |
| total_tare_weight | No | Read-only cylinder plus regulator mass in kg |
| full_weight | No | Read-only total tare plus nominal capacity in kg |
| nominal_capacity | No | Read-only nominal gas mass in kg |
| configuration_saved | No | ESP mode only; true if the current settings have been saved and flash sync succeeded |
| update_interval | No | Default 5min; minimum 30s |
| gross_weight | Yes | Gross weight sensor in kg |
| gas_weight | No | Net gas weight, floored at zero |
| fill_level | No | Net weight divided by nominal capacity, clamped to 0–100% |
| battery_level | No | Estimated raw battery percentage; values >100 are invalid |
| raw_status | No | Uninterpreted byte at offset 7 |
| failed_requests | No | Failed measurement attempts since ESP restart |
| connected | No | Binary sensor indicating GATT notification subscription readiness |

### ESP32 as single source of truth

The three Number entities are editable in Home Assistant and the ESPHome web interface (if enabled). Their initial values are used only when there is no valid saved configuration. One versioned preference record holds all three weights in whole grams and is keyed by the configured scale MAC address. A valid saved record overrides YAML defaults on restart and should survive normal OTA updates. Renaming entities does not change the key; changing the MAC or erasing ESP preferences selects a fresh configuration.

### Full cylinder weight limit

The configured full cylinder weight (cylinder tare + regulator weight + nominal gas capacity) must not exceed 100 kg. Cylinder tare and capacity inputs have a maximum of 100 kg; the regulator input has a maximum of 2000 g. Capacity retains a minimum of 0.001 kg.

When a valid individual Number input would exceed the combined limit, only the edited field is reduced to the remaining weight budget. The other two values stay unchanged. The accepted (possibly reduced) value is published back to Home Assistant and the ESPHome web interface, and only the accepted configuration is persisted. All calculations for the limit use whole grams. For example, with 9.1 kg cylinder tare and 200 g regulator weight, entering 100 kg capacity results in 90.7 kg capacity.

The YAML configuration must also obey the combined limit, in both ESP and legacy local modes. Invalid initial values are rejected during configuration validation because there is no last-edited field. Existing saved settings that violate the new limits are treated as invalid on boot and replaced by valid YAML initial values, with a warning in the logs. Valid saved settings are retained. The limit applies to configured full weight, not the raw measured gross-weight sensor.

A changed setting is applied locally, saved using ESPHome preferences and flushed immediately; unchanged settings do not cause repeated flash writes. If saving fails, the new value remains active in RAM, the optional configuration_saved sensor is false and the component retries on a subsequent poll. An abrupt power loss during a failed save can lose the latest change. Persistence still requires a real reboot/OTA test.

Total tare = cylinder tare + regulator weight. Full weight = total tare + nominal capacity. Gas remaining = gross weight minus total tare, floored at zero. Fill level = gas remaining / nominal capacity, clamped to 0–100%. Editing a setting immediately recalculates net gas and fill from the latest valid gross measurement, without Bluetooth traffic. When measurements are unavailable, derived values remain unknown; settings remain available and editable offline.

### Migration from experimental device readback

The readback experiment did not work: three independent macOS connections returned AA 00 03 03, the last measurement query, and the ESP32 showed configuration readback unavailable. No authoritative device configuration query is known. The scale is therefore a measurement source only; the ESP32 owns cylinder settings.

Replace configuration_source: experimental_device_readback with configuration_source: esp and add the three Number blocks shown above. Remove configuration_readback_available. Keep existing measurement sensor names/IDs to retain Home Assistant history where possible. Do not mix the legacy tare_weight/gas_capacity keys with ESP mode. The configuration_readback_available entity is no longer provided. An explicit configuration_source: local with fixed tare_weight and gas_capacity (or old YAML without a source) still works for backward compatibility.

No configuration is read from or written to the scale in either operating mode. Vendor app settings are independent and are not synchronized. A sync-to-scale button is intentionally deferred because write persistence and acknowledgement remain unverified.

## Measurement behavior

The component keeps the BLE link open and requests a fresh measurement after subscribing and periodically thereafter. Each request sends AT+OPEN without response, waits 500 ms, then writes AA 00 03 03 with response. A valid measurement notification must arrive within two seconds; on failure one retry follows after two seconds. If both attempts fail, measurement sensors publish NaN (unknown); disconnects also invalidate measurements. The next regular poll tries again; ESPHome's BLE client handles reconnects. The BLE connection status is not a guarantee of valid measurement data.

## Home Assistant

Add the ESPHome node through the native ESPHome integration. Configured sensors and Number entities appear automatically. Configure your own low-fill notifications, history and dashboards. The output is not suitable for leak detection or any safety-critical control.

## Protocol and development

See [docs/protocol.md](docs/protocol.md) for wire format, observed timings and remaining uncertainties. The historical [read-only probe](tools/probe_configuration.py) is retained for protocol research.

### Tests

Run the standalone C++ decoder and settings tests from the repository root:

```sh
c++ -std=c++11 -Wall -Wextra -Werror -pedantic -I components tests/test_protocol.cpp -o /tmp/gasview-test
/tmp/gasview-test
```

Run ESPHome config validation and firmware builds (toolchain dependencies may download on first run):

```sh
python3 -m venv .venv
source .venv/bin/activate
pip install esphome==2026.1.0
esphome config tests/esp32.yaml
esphome compile tests/esp32.yaml
esphome config tests/esp32-c3.yaml
esphome compile tests/esp32-c3.yaml
```

CI builds the legacy local configuration on ESP32 and the ESP-master configuration with Number entities on ESP32-C3. Tests exercise captured frames, settings validation, weight calculations and preference-key stability; they do not prove physical flash persistence or BLE runtime.

Hardware checklist: change settings online and offline; verify immediate recalculation with a valid gross measurement; restart and verify restored settings; test OTA, disconnect/reconnect, multi-hour polling and battery consumption. Report failures with ESPHome version, board, logs and sanitized frames.

## License and disclaimer

See [LICENSE](LICENSE). Independent community project; not affiliated with or endorsed by IGT, iGasView or ESPHome. All trademarks belong to their respective owners.

# GasViewESP

ESPHome external component for IGT iGasView Bluetooth LE gas cylinder scales, providing local gas level monitoring in Home Assistant without the vendor app or cloud.

**Development status:** experimental, pre-release. The BLE protocol has been validated on one physical scale using macOS/Python Bleak (4/5 short-interval requests and 5/5 one-minute requests). ESP32 runtime and long-term battery consumption still require hardware testing. No stable release is available.

## Features

- Native ESPHome BLE client; no custom Home Assistant integration required.
- Gross weight (kg), calculated gas remaining (kg) and fill level (%).
- Optional estimated battery percentage, unknown raw status, failed request counter, and BLE subscription status.
- Checksum-validated notifications, timed wake-up, bounded retry and automatic BLE reconnection through ESPHome.
- Local cylinder tare and nominal capacity for existing installations.
- Opt-in experimental device configuration readback, with read-only configuration sensors and no local fallback or automatic writes.
- No vendor account, cloud service or Android device required.

## Hardware

Use a BLE-capable ESP32 with ESPHome, within radio range of the scale. ESP32-S2 and ESP8266 are not supported. The original ESP32 and ESP32-C3 are CI build targets, not claims of hardware compatibility testing. Keep ordinary non-explosion-protected electronics outside potentially explosive areas. Use the scale according to its manufacturer instructions.

## Installation

The following example targets the main development branch (not a release tag). Add it to an existing ESPHome node with Wi-Fi and the native API configured, adjusting the board and framework to match your device. Replace the example MAC address with your scale's address and use your actual tare and capacity. Close the vendor app while testing; simultaneous connections are unverified.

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
    tare_weight: 9.30
    gas_capacity: 8.00
    update_interval: 5min
    gross_weight:
      name: "Gas Cylinder Gross Weight"
    gas_weight:
      name: "Gas Remaining"
    fill_level:
      name: "Gas Fill Level"
    battery_level:
      name: "Gas Scale Estimated Battery"
    raw_status:
      name: "Gas Scale Raw Status"
    failed_requests:
      name: "Gas Scale Failed Requests"
    connected:
      name: "Gas Scale Connected"
```

The optional RSSI sensor can be configured separately using ESPHome's built-in BLE client RSSI sensor:

```yaml
sensor:
  - platform: ble_client
    type: rssi
    ble_client_id: gas_scale
    name: "Gas Scale RSSI"
```

Append this entry to the existing sensor list rather than duplicating the sensor key.

## Configuration

| Option | Required | Description |
| --- | --- | --- |
| ble_client_id | Yes | ESPHome BLE client targeting the scale |
| configuration_source | No | local (default, backward compatible) or experimental_device_readback |
| tare_weight | Local only | Required in local mode; empty cylinder plus supported accessories in kg (>= 0) |
| gas_capacity | Local only | Required in local mode; nominal gas mass in kg (> 0) |
| total_tare_weight | No | Read-only total tare in kg |
| full_weight | No | Read-only full cylinder gross weight in kg |
| nominal_capacity | No | Read-only nominal gas mass in kg |
| configuration_readback_available | No | Experimental mode only; a structurally valid frame was returned by the latest ATT READ, not proof of persistent configuration |
| update_interval | No | Default 5min; minimum 30s; 60s verified on macOS |
| gross_weight | Yes | Gross weight sensor in kg |
| gas_weight | No | Net gas weight, floored at zero |
| fill_level | No | Net weight divided by nominal capacity, clamped to 0–100% |
| battery_level | No | Provisional raw battery percentage; values >100 are invalid |
| raw_status | No | Uninterpreted byte at offset 7 |
| failed_requests | No | Failed measurement attempts since ESP restart |
| connected | No | Binary sensor indicating GATT notification subscription readiness |

The component keeps the BLE link open and requests a fresh measurement after subscribing and periodically thereafter. Each request sends AT+OPEN without response, waits 500 ms, then writes AA 00 03 03 with response. A valid measurement notification must arrive within two seconds; on failure one retry follows after two seconds. If both attempts fail, measurement sensors publish NaN (unknown); disconnects also invalidate measurements. The next regular poll tries again; ESPHome's BLE client handles reconnects. The BLE connection status is not a guarantee of valid measurement data.

## Experimental device-master readback

The design goal is to make the scale the source of truth. **This is not yet a verified device-master implementation.** The app writes a 20-byte configuration frame on connect and on changes. No application-level configuration query, response, or persistence has been observed. Earlier FFE1 reads returned command echoes.

Opt in to a non-mutating experiment by replacing the local sensor platform entry with:

```yaml
sensor:
  - platform: gasview
    ble_client_id: gas_scale
    configuration_source: experimental_device_readback
    update_interval: 5min
    gross_weight:
      name: "Gas Cylinder Gross Weight"
    gas_weight:
      name: "Gas Remaining (Experimental)"
    fill_level:
      name: "Gas Fill Level (Experimental)"
    total_tare_weight:
      name: "Scale Total Tare (Readback)"
    nominal_capacity:
      name: "Scale Gas Capacity (Readback)"
    full_weight:
      name: "Scale Full Weight (Readback)"
    configuration_readback_available:
      name: "Configuration Readback Available"
```

Do not specify local tare_weight or gas_capacity in this mode. Before the first measurement and each regular poll, the ESP reads FFE1 using standard ATT READ, before its own wake and measurement writes. Only a complete, checksum-valid AA 10 01 frame with plausible weights is accepted as a **candidate**. Changed values replace the prior candidate; derived measurements are updated with the next valid gross reading. On missing/invalid readback, read timeout or disconnect, configuration and derived gas/fill sensors become unknown; gross weight and battery can still be read. The flag indicates structural validity, not that the configuration is current or stored persistently. Normal measurement command echoes are rejected. No application-level configuration query is guessed and no configuration is sent by the ESP.

The scale protocol currently exposes combined tare only, not separate cylinder and regulator weights. Writable number entities, persistent local overrides in device mode, and a sync-to-scale button are intentionally deferred until actual authoritative readback and write acknowledgement can be verified. No cached local values are pushed to the scale. Local mode remains an explicitly separate operating mode, not a device-master fallback.

Use the read-only [probe](tools/probe_configuration.py) on macOS to test characteristic readback across reconnects and app changes. Close the app between each test; simultaneous BLE client connections are not established. The probe never sends application writes. With Bleak installed, run e.g. `python tools/probe_configuration.py --name "iGasView YOUR_ID"`. Repeat after changing a known value in the app and disconnecting it.

## Home Assistant

Add the ESPHome node through the native ESPHome integration. Configured sensors appear automatically. Configure your own low-fill notifications, history and dashboards. The output is not suitable for leak detection or any safety-critical control. Do not rely on experimental readback-derived values for decisions until verified on hardware.

## Protocol and development

See [docs/protocol.md](docs/protocol.md) for wire format, observed timings, and remaining uncertainties.

### Tests

Run the standalone C++ decoder tests from the repository root:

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

The pinned baseline is for reproducible CI; other ESPHome versions are not yet qualified. CI runs decoder tests and both firmware builds. These automated tests do not exercise a physical BLE device.

Before a release, validate the ESP32 against a real scale, confirm the battery field and weight scaling at several known weights, test disconnect/reconnect, multi-hour polling and vendor app coexistence, and review battery consumption. Report failures with ESPHome version, board, logs and sanitized frames.

## License and disclaimer

See [LICENSE](LICENSE). Independent community project; not affiliated with or endorsed by IGT, iGasView or ESPHome. All trademarks belong to their respective owners.

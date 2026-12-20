# GasViewESP

ESPHome external component for IGT iGasView Bluetooth LE gas cylinder scales, providing local gas level monitoring in Home Assistant without the vendor app or cloud.

**Development status:** experimental, pre-release. The BLE protocol has been validated on one physical scale using macOS/Python Bleak (4/5 short-interval requests and 5/5 one-minute requests). ESP32 runtime and long-term battery consumption still require hardware testing. No stable release is available.

## Features

- Native ESPHome BLE client; no custom Home Assistant integration required.
- Gross weight (kg), calculated gas remaining (kg) and fill level (%).
- Optional estimated battery percentage, unknown raw status, failed request counter, and BLE subscription status.
- Checksum-validated notifications, timed wake-up, bounded retry and automatic BLE reconnection through ESPHome.
- Configurable cylinder tare (including any supported accessories) and nominal gas capacity.
- No vendor account, cloud service or Android device required.

## Hardware

Use a BLE-capable ESP32 with ESPHome, within radio range of the scale. ESP32-S2 and ESP8266 are not supported. The original ESP32 and ESP32-C3 are CI build targets, not claims of hardware compatibility testing. Keep ordinary non-explosion-protected electronics outside potentially explosive areas. Use the scale according to its manufacturer instructions.

## Installation

The following example targets the development branch. Add it to an existing ESPHome node with Wi-Fi and the native API configured, adjusting the board and framework to match your device. Replace the example MAC address with your scale's address and use your actual tare and capacity. Close the vendor app while testing; simultaneous connections are unverified.

```yaml
external_components:
  - source:
      type: git
      url: https://github.com/derhopp/GasViewESP
      ref: develop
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
| tare_weight | Yes | Empty cylinder plus supported regulator/accessories in kg (>= 0) |
| gas_capacity | Yes | Nominal gas mass in kg (> 0) |
| update_interval | No | Default 5min; minimum 30s; 60s verified on macOS |
| gross_weight | Yes | Gross weight sensor in kg |
| gas_weight | No | Net gas weight, floored at zero |
| fill_level | No | Net weight divided by nominal capacity, clamped to 0–100% |
| battery_level | No | Provisional raw battery percentage; values >100 are invalid |
| raw_status | No | Uninterpreted byte at offset 7 |
| failed_requests | No | Failed measurement attempts since ESP restart |
| connected | No | Binary sensor indicating GATT notification subscription readiness |

The component keeps the BLE link open and requests a fresh measurement after subscribing and periodically thereafter. Each request sends AT+OPEN without response, waits 500 ms, then writes AA 00 03 03 with response. A valid measurement notification must arrive within two seconds; on failure one retry follows after two seconds. If both attempts fail, measurement sensors publish NaN (unknown); disconnects also invalidate measurements. The next regular poll tries again; ESPHome's BLE client handles reconnects. The BLE connection status is not a guarantee of valid measurement data.

## Home Assistant

Add the ESPHome node through the native ESPHome integration. Configured sensors appear automatically. Configure your own low-fill notifications, history and dashboards. The output is not suitable for leak detection or any safety-critical control.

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

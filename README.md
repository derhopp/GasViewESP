# GasViewESP

**Your gas cylinder. Your data. Fully local.**

ESPHome external component for IGT iGasView Bluetooth LE gas cylinder scales. Monitor remaining gas in Home Assistant and configure your cylinder directly from your ESP32 — no vendor app or cloud required for normal operation.

[![CI](https://github.com/derhopp/GasViewESP/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/derhopp/GasViewESP/actions/workflows/ci.yml)
[![Releases](https://img.shields.io/github/v/release/derhopp/GasViewESP?include_prereleases)](https://github.com/derhopp/GasViewESP/releases)
[![ESPHome](https://img.shields.io/badge/ESPHome-2026.1.0%20CI-03a9f4)](https://esphome.io/)
[![License](https://img.shields.io/github/license/derhopp/GasViewESP)](LICENSE)

> [!NOTE]
> **v0.2.0 is experimental.** BLE measurement has been demonstrated on a real iGasView scale with both macOS and an ESP32. Configuration persistence across reboot/OTA, long-term reliability and other scale variants still need hardware validation.

[Quick start](#quick-start) · [Configuration](docs/configuration.md) · [Troubleshooting](docs/troubleshooting.md) · [BLE protocol](docs/protocol.md) · [Changelog](CHANGELOG.md)

## Features

| Monitor | Configure | Diagnose |
| --- | --- | --- |
| Gross cylinder weight | Cylinder tare (kg) | BLE connection |
| Remaining gas (kg) | Regulator weight (g) | Failed requests |
| Fill level (%) | Nominal gas capacity (kg) | Configuration saved |
| Estimated battery (%) | Automatic 100 kg full-weight limit | Raw status |
| Immediate refresh button | Persistent cycle time (30s–24h) | |

- **Local by design:** ESPHome BLE client and native Home Assistant integration.
- **Persistent settings:** the ESP32 owns cylinder settings, with editable Number entities and immediate recalculation.
- **Robust measurements:** checksum validation, bounded retries, reconnect handling and unknown states when data is unavailable. Change the polling interval or request a fresh measurement through the GUI/API without overlapping BLE requests.

## How it works

```mermaid
flowchart LR
    S["iGasView scale"] -->|"BLE: gross weight, battery, status"| E["ESP32 / GasViewESP"]
    E <-->|"Local settings"| P[("ESP32 flash")]
    E -->|"Sensor values"| H["Home Assistant"]
    H -->|"Number settings"| E
```

The scale provides measurements. The ESP32 is the single source of truth for cylinder configuration. Changes in Home Assistant update the ESP32, **not** the vendor app or scale.

## Requirements

- IGT iGasView BLE gas cylinder scale (one hardware variant tested).
- BLE-capable ESP32 running ESPHome, within radio range of the scale. ESP32 and ESP32-C3 are CI build targets using ESP-IDF and ESPHome 2026.1.0.
- Wi-Fi and ESPHome native API for Home Assistant. ESP8266 and ESP32-S2 are not supported.

## Quick start

Add the following to your existing ESPHome node. Merge existing top-level lists instead of declaring duplicate YAML keys. Replace the example MAC address and cylinder settings with your own.

```yaml
external_components:
  - source:
      type: git
      url: https://github.com/derhopp/GasViewESP
      ref: main
    components: [gasview]

esp32_ble_tracker:

ble_client:
  - mac_address: "02:00:00:00:00:01"  # Replace with your scale MAC
    id: gas_scale

sensor:
  - platform: gasview
    ble_client_id: gas_scale
    configuration_source: esp
    update_interval: 5min  # Initial cycle time if no saved value exists
    cycle_time:
      name: "Gas Scale Cycle Time"
      mode: box
    refresh:
      name: "Gas Scale Refresh"
    connection_mode:
      name: "Gas Scale Connection Mode"
      initial_value: Persistent

    # Editable, persistent settings
    cylinder_tare_weight:
      name: "Cylinder Tare Weight"
      initial_value: 9.10
    regulator_weight:
      name: "Regulator Weight"
      initial_value: 200
    gas_capacity_setting:
      name: "Gas Capacity Setting"
      initial_value: 8.00

    # Measurements
    gross_weight:
      name: "Gas Cylinder Gross Weight"
    gas_weight:
      name: "Gas Remaining"
    fill_level:
      name: "Gas Fill Level"
    battery_level:
      name: "Gas Scale Estimated Battery"

    # Calculated settings
    total_tare_weight:
      name: "Total Tare Weight"
    full_weight:
      name: "Full Cylinder Weight"
    nominal_capacity:
      name: "Gas Capacity"

    # Diagnostics
    configuration_saved:
      name: "Configuration Saved"
    raw_status:
      name: "Gas Scale Raw Status"
    failed_requests:
      name: "Gas Scale Failed Requests"
    connected:
      name: "Gas Scale Connected"
```

1. Close the vendor app while testing.
2. Build and install the firmware using ESPHome.
3. Add the node to Home Assistant through the native ESPHome integration.
4. Adjust the three cylinder Number entities and the cycle-time Number as needed. The initial YAML values are used only when no valid stored settings exist. Press **Gas Scale Refresh** to request a measurement; the 30-second cooldown and in-flight request guard still apply.

This example uses unreleased development code (`ref: main`). See the tagged README for released versions. Select **On-demand** to disconnect between measurements; battery savings are not yet measured. See [configuration reference](docs/configuration.md) for all options, limits, legacy YAML and migration instructions.

## Smart weight limits

| Setting | Range | Step |
| --- | ---: | ---: |
| Cylinder tare | 0–100 kg | 1 g |
| Regulator | 0–2,000 g | 1 g |
| Gas capacity | 0.001–100 kg | 1 g |

The sum of all three settings cannot exceed **100 kg**. If an individually valid edit would exceed that limit, only the edited value is reduced; the other two remain unchanged.

**Example:** 9.1 kg tare + 200 g regulator leaves a maximum gas capacity of 90.7 kg. Entering 100 kg capacity automatically results in 90.7 kg.

## Documentation

| Guide | Contents |
| --- | --- |
| [Configuration reference](docs/configuration.md) | YAML options, formulas, persistence, limits and migration |
| [Troubleshooting](docs/troubleshooting.md) | Missing values, BLE conflicts, settings and battery |
| [BLE protocol](docs/protocol.md) | Captured packets, byte offsets, checksum and unknown fields |
| [Development and testing](docs/development.md) | Reproducible builds, tests and hardware acceptance checklist |
| [Changelog](CHANGELOG.md) | Version history and release changes |

## Safety and license

This project is a convenience monitor, not a leak detector or safety-critical control system. Keep ordinary non-explosion-protected electronics outside potentially explosive areas and follow the scale manufacturer's instructions. Do not treat the configured 100 kg limit as a certified hardware load rating.

See [LICENSE](LICENSE). Independent community project; not affiliated with or endorsed by IGT, iGasView or ESPHome. All trademarks belong to their respective owners.

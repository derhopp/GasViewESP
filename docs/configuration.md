# Configuration reference

[Back to README](../README.md) · [Troubleshooting](troubleshooting.md)

## Operating modes

| Mode | Source of truth | Editable | Persistence |
| --- | --- | --- | --- |
| `esp` (recommended) | ESP32 | Home Assistant / web interface | ESPHome preferences |
| `local` (legacy default) | YAML | Firmware configuration only | YAML |

Neither mode reads or writes cylinder configuration on the scale. The vendor app's settings are independent. Standard FFE1 readback returned the last measurement command, not the current configuration; see [protocol research](protocol.md).

## Required settings

All options below are nested under `sensor: - platform: gasview`. Use the [quick-start example](../README.md#quick-start) for a complete configuration.

| Key | Required | Meaning |
| --- | --- | --- |
| `ble_client_id` | Yes | ESPHome BLE client ID targeting the scale |
| `configuration_source` | No | `esp` or `local` (default for compatibility) |
| `update_interval` | No | Default 5min; minimum 30s |
| `gross_weight` | Yes | Gross measured weight sensor, kg |

### ESP-owned settings

All three Number blocks are required in ESP mode. Each takes standard Number options and a required `initial_value`.

| Key | Unit | Range | Step |
| --- | --- | --- | --- |
| `cylinder_tare_weight` | kg | 0–100 | 0.001 |
| `regulator_weight` | g | 0–2000 | 1 |
| `gas_capacity_setting` | kg | 0.001–100 | 0.001 |

### Optional sensors and diagnostics

| Key | Type / unit | Meaning |
| --- | --- | --- |
| `gas_weight` | Sensor / kg | Calculated net gas mass, floored at zero |
| `fill_level` | Sensor / % | Net gas divided by capacity, clamped to 0–100% |
| `battery_level` | Sensor / % | Estimated battery; raw values above 100 are invalid |
| `total_tare_weight` | Sensor / kg | Cylinder tare plus regulator |
| `full_weight` | Sensor / kg | Total tare plus capacity |
| `nominal_capacity` | Sensor / kg | Configured nominal gas capacity |
| `raw_status` | Sensor | Uninterpreted byte at offset 7 |
| `failed_requests` | Sensor | Failed measurement attempts since ESP restart |
| `connected` | Binary sensor | GATT notification subscription readiness |
| `configuration_saved` | Binary sensor | ESP mode only; current configuration saved and flash sync succeeded |

Optional RSSI can use ESPHome's standard BLE client sensor. Append to the existing sensor list:

```yaml
  - platform: ble_client
    type: rssi
    ble_client_id: gas_scale
    name: "Gas Scale RSSI"
```

## Calculation and limits

All configured weights in ESP mode are stored as whole grams.

- Total tare (kg) = cylinder tare (kg) + regulator (g) / 1000.
- Full weight (kg) = total tare + nominal capacity.
- Gas remaining (kg) = max(0, measured gross weight − total tare).
- Fill level (%) = clamp(100 × gas remaining / capacity, 0, 100).

The configured full weight cannot exceed 100 kg. An individually valid Number edit is reduced to the remaining budget if necessary, leaving other fields unchanged. The accepted value is published back to the interface and saved. Individually invalid or non-finite inputs are rejected.

| Starting settings (tare / regulator / capacity) | Requested edit | Accepted value |
| --- | --- | --- |
| 9.1 kg / 200 g / 8 kg | Tare → 100 kg | 91.8 kg |
| 9.1 kg / 200 g / 8 kg | Capacity → 100 kg | 90.7 kg |
| 91 kg / 200 g / 8 kg | Regulator → 2000 g | 1000 g |

The 1 g minimum capacity avoids division by zero. The limit applies to the **configured** full weight, not the measured gross-weight sensor. YAML initial values must already satisfy the combined limit; there is no last-edited field at boot.

## Persistence and availability

The three settings share a versioned ESPHome preference record keyed by the configured scale MAC address.

- First boot or no valid record: use YAML initial values.
- Later boot: valid stored settings override YAML.
- OTA: settings are intended to survive ordinary updates; hardware verification is still pending.
- Entity rename: does not change the key.
- MAC change or erased preferences: selects a fresh configuration.
- Old stored values outside the new limits: log a warning and replace with valid YAML initial values.

On a changed setting, the component saves and flushes preferences immediately. Unchanged settings do not trigger repeated writes. On save failure, the active RAM values remain in use, `configuration_saved` is false and saving is retried on a subsequent poll. Abrupt power loss may lose unsaved changes.

Changing settings recalculates net gas/fill immediately from the last valid gross measurement, without extra BLE traffic. During disconnect or failed measurement cycles, derived measurement values are unknown, but settings remain editable offline.

## Migration

### From v0.1.0 (fixed YAML)

Existing fixed YAML remains supported, subject to the 100 kg combined limit. To enable editable settings, replace `tare_weight` and `gas_capacity` with the three Number blocks from the quick start and set `configuration_source: esp`. Split your old combined tare correctly; do not count the regulator twice.

### From experimental device-readback builds

Remove `configuration_readback_available` and replace `configuration_source: experimental_device_readback` with `configuration_source: esp`. Add the three required Number blocks. The failed readback mode is no longer available.

Retain existing sensor names and IDs where possible to preserve Home Assistant entity history. No automatic synchronization with the vendor app is performed.

### Legacy YAML example

```yaml
sensor:
  - platform: gasview
    ble_client_id: gas_scale
    configuration_source: local
    tare_weight: 9.30
    gas_capacity: 8.00
    gross_weight:
      name: "Gas Cylinder Gross Weight"
    gas_weight:
      name: "Gas Remaining"
    fill_level:
      name: "Gas Fill Level"
```

Legacy tare is the **combined** tare in kg (0–100); capacity is 0.001–100 kg. Their sum must not exceed 100 kg. Do not mix the legacy fields with ESP-mode Number blocks.

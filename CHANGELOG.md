# Changelog

## Unreleased

- Optional persistent `connection_mode` Select: `Persistent` or `On-demand`. On-demand connects for scheduled/manual measurements and disconnects afterward, retaining valid sensor values during planned disconnects. Bounded acquisition timeout, failure backoff and shared wake cooldown; connection-policy tests and both CI fixtures updated. Hardware validation pending.

- Optional persistent `cycle_time` Number entity (30–86,400 seconds) and `refresh` Button entity for Home Assistant, the native ESPHome API and web UI.
- Shared cooldown and non-overlapping scheduling for all normal cycles, manual refreshes and BLE reconnects; existing bounded failure retries preserved.
- Existing cylinder preference record unchanged; cycle time is saved independently.
- Added C++ scheduling/validation tests and enabled the new entities in ESP32/ESP32-C3 CI fixtures.

## v0.2.0 — Persistent configuration and smart weight limits

### Added

- ESP32-owned cylinder configuration with native Home Assistant Number entities.
- Separate cylinder tare, regulator weight and gas capacity, saved as a versioned preference record keyed by scale MAC.
- Immediate recalculation of net gas and fill level on configuration changes.
- Read-only total tare, full weight and nominal capacity sensors; configuration save diagnostic.
- 100 kg full-weight limit, 100 kg maxima for kg inputs and 2000 g regulator maximum. Only the edited setting is reduced when the combined limit would be exceeded.
- Extended protocol fixtures, settings validation and boundary tests.
- Organized English documentation, migration guide and troubleshooting.

### Changed

- The ESP32 is the configuration source of truth in the recommended ESP mode.
- Invalid YAML initial values are rejected; saved settings outside the new limits are replaced by valid initial values with a warning.
- Existing fixed YAML remains supported within the new limits.
- Experimental FFE1 configuration readback removed after three independent reads returned the last measurement command instead of settings.

### Validation and limitations

BLE measurement demonstrated on macOS and a physical ESP32. C++ tests and ESP32/ESP32-C3 firmware builds validated against ESPHome 2026.1.0. Persistence across reboot/OTA, long-term reliability and other variants still require hardware testing. Battery decoding remains estimated. No scale-configuration writes or vendor-app synchronization.

See [migration instructions](docs/configuration.md#migration).

## v0.1.0 — Initial experimental release

- Local iGasView BLE measurement and checksum validation.
- Gross weight, net gas, fill percentage, estimated battery and diagnostic sensors.
- Timed wake-up, bounded retry and ESPHome BLE reconnect.
- Fixed YAML cylinder settings and initial automated tests.

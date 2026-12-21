# Development and testing

[Back to README](../README.md) · [BLE protocol](protocol.md)

## Repository layout

```text
components/gasview/   ESPHome schema, BLE state machine, protocol and settings
tests/                C++ fixtures and ESPHome build configurations
tools/                Historical read-only configuration probe
docs/                 Configuration, protocol and development guides
.github/workflows/    Continuous integration
```

## Reproducible tests

From the repository root, run the standalone C++ decoder and settings tests:

```sh
c++ -std=c++11 -Wall -Wextra -Werror -pedantic -I components tests/test_protocol.cpp -o /tmp/gasview-test
/tmp/gasview-test
```

The tests cover captured measurement/configuration frames, invalid checksums and lengths, settings validation, whole-gram conversions, individual and combined weight limits, clamping of each edited field, fill calculations and stable preference keys.

Firmware configuration validation and compilation:

```sh
python3 -m venv .venv
source .venv/bin/activate
pip install esphome==2026.1.0
esphome config tests/esp32.yaml
esphome compile tests/esp32.yaml
esphome config tests/esp32-c3.yaml
esphome compile tests/esp32-c3.yaml
```

| CI target | Framework | Coverage |
| --- | --- | --- |
| Host C++ | C++11 | Protocol and settings logic |
| ESP32 | ESP-IDF | Legacy fixed YAML |
| ESP32-C3 | ESP-IDF | Persistent ESP settings with Number entities |

The pinned ESPHome baseline makes builds reproducible; other versions are not yet qualified. See [GitHub Actions](https://github.com/derhopp/GasViewESP/actions/workflows/ci.yml).

## Hardware validation

Already demonstrated: independent macOS BLE polling (5/5 one-minute measurements) and first valid gross-weight/battery measurement from an ESP32 also running a Bluetooth proxy.

Still to verify on physical hardware:

- [ ] Change all three Number entities and check immediate recalculation.
- [ ] Confirm accepted values at the 100 kg and 2000 g limits (configuration only; do not physically overload the scale).
- [ ] Confirm settings survive restart and normal OTA.
- [ ] Confirm settings remain editable while BLE is offline.
- [ ] Verify disconnect/reconnect and stale-state behavior.
- [ ] Run a multi-hour/24-hour polling test and evaluate battery consumption.
- [ ] Confirm battery decoding, weight-field width and other scale variants.

Automated tests do not prove physical flash persistence or BLE runtime. Releases are published only on explicit request; CI does not automatically publish future versions.

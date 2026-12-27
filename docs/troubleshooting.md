# Troubleshooting

[Back to README](../README.md) · [Configuration reference](configuration.md)

| Symptom | What to check |
| --- | --- |
| Scale never connects | Correct public MAC, BLE-capable ESP32, battery and radio range. Close the vendor app and other BLE clients while diagnosing. |
| Connected but no gross weight | Check notification subscription, measurement timeouts and debug logs. Try the default 5min interval. |
| Gross weight valid, gas/fill unknown | Check the selected configuration mode, required settings, latest measurement validity and migration from the removed readback mode. |
| Input is automatically reduced | Full cylinder weight cannot exceed 100 kg; the edited value is limited to the remaining weight budget. |
| YAML initial values not reflected | Saved ESP settings take priority. Change the Number entities instead. |
| Configuration Saved is off | Inspect flash/preference errors. The component retries saving on a later update. |
| Battery differs from the app | Battery decoding is estimated; a one-percentage-point difference has been observed. |
| Raw status is 50 | Byte 7 was consistently 0x32 in the captured measurements. Its meaning is unknown. |

## Measurement cycle

Persistent mode maintains the BLE connection. On-demand connects only for measurements, with a 30-second acquisition timeout, and disconnects afterward. After subscription and on each periodic poll, GasViewESP sends `AT+OPEN` without response, waits 500 ms, then sends `AA 00 03 03` with response. A checksum-valid notification must arrive within two seconds. One retry follows after a two-second delay if needed.

If both attempts fail, measurement sensors become unknown; unexpected disconnects also invalidate them; intentional on-demand disconnects retain the last valid sample. A connected status alone does not guarantee current measurements. The next regular poll tries again.

## Bluetooth proxy and vendor app

A first hardware test successfully received measurements while the ESP32 operated as a Bluetooth proxy. That is not proof of long-term coexistence or simultaneous connections from the vendor app. Close the app during testing and avoid additional clients competing for the same scale.

## Reporting an issue

Include your ESPHome version, ESP32 board/framework, component tag or commit, relevant YAML with secrets removed, sensor states and sanitized BLE/ESPHome logs. Do not post private device addresses or credentials.

The project is not suitable for leak detection or any safety-critical control.

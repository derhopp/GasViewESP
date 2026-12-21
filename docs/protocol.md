# iGasView BLE protocol

[Back to README](../README.md) · [Development and testing](development.md)

> [!IMPORTANT]
> Reverse-engineered, unofficial protocol notes. Configuration writes are documented for research only; GasViewESP v0.2.0 never sends them.

Based on the owner's BLE captures and macOS Bleak tests on a single IGT iGasView scale using the DA14531 Bluetooth chip. No vendor protocol specification was available. No device addresses, personal logs or credentials are included here.

## 1. Transport

Connect to the scale with its public MAC address, discover service FFE0 and characteristic FFE1, and subscribe to notifications (CCCD 2902). The ATT handles observed in one device are not assumed by the component.

| Direction | Data | GATT operation |
| --- | --- | --- |
| Host to scale | ASCII AT+OPEN (41 54 2B 4F 50 45 4E), no CR/LF | Write without response |
| Host | Wait 500 ms | |
| Host to scale | AA 00 03 03 | Write with response |
| Scale to host | AA 06 83 ... | Notification |

A READ on FFE1 returned the last written command, not the measurement. The longer configuration command in the vendor trace was not needed for the independent readout. Do not send unknown configuration commands.

## 2. Measurement frame

Example: AA 06 83 38 35 00 00 32 56 7E.

| Zero-based offset | Size | Meaning |
| --- | --- | --- |
| 0 | 1 | Start byte AA |
| 1 | 1 | Payload length 06 (inferred) |
| 2 | 1 | Response command 83 |
| 3 | 4 | Little-endian gross grams (provisional width; upper two bytes always zero in captures) |
| 7 | 1 | Unknown status; observed 0x32 |
| 8 | 1 | Battery candidate; previous captures 0x56 = 86, all 18 December 21 frames 0x55 = 85, consistent with app report |
| 9 | 1 | SUM8 of bytes 1 through 8 |

The example decodes to 13.624 kg.

```text
AA 06 83 | 38 35 00 00 | 32     | 56      | 7E
Header   | gross grams | status | battery | SUM8
```
 The checksum is the low eight bits of the sum, excluding the start byte and checksum. Only complete ten-byte frames with the expected header and checksum are accepted.

### Checksum

```text
checksum = sum(frame[1:-1]) & 0xFF
```

This applies to the observed measurement requests, replies and configuration writes.

## 3. Timing and reliability

Five independent requests at roughly 60-second intervals over one BLE connection succeeded, with response latencies of 83–141 ms after writing the query. ASCII AT+PWRM0 followed by CR/LF appeared (three times) around 15.2 seconds after each wake. This is consistent with a sleep transition, not proof of the internal power state. In a separate five-second test, one of five queries failed around the status notification. Therefore the minimum regular interval is 30 seconds; default is five minutes (not yet hardware-tested). Short bounded retries are used only on failure. The firmware now also applies the 30-second cooldown to manual refresh and reconnect cycles, measured from the last wake, to avoid starting a second regular cycle during the observed power-state transition.

The battery interpretation, exact weight field width, unknown status, other scale variants, and long-term battery life remain unverified. An ESP32 hardware test subsequently returned valid gross weight and battery measurements. This is a convenience monitor, not a safety device.

## 4. Configuration writes (December 21 binary capture)

Eight host-to-scale writes, five distinct frames, all valid SUM8. No matching configuration read or device-originated configuration response was observed.

| Offset | Size | Meaning |
| --- | --- | --- |
| 0 | 1 | AA start byte |
| 1 | 1 | 10 (16 payload bytes) |
| 2 | 1 | 01 configuration write |
| 3–9 | 7 | Unknown, all zero in capture |
| 10 | 1 | Unknown, 11 in capture |
| 11–14 | 4 | Combined tare, little-endian grams |
| 15–18 | 4 | Full gross weight, little-endian grams |
| 19 | 1 | SUM8 of bytes 1–18 |

| Captured frame | Tare (g) | Full (g) | Difference (g) |
| --- | ---: | ---: | ---: |
| `AA 10 01 00 00 00 00 00 00 00 11 53 24 00 00 94 43 00 00 70` | 9299 | 17300 | 8001 |
| `AA 10 01 00 00 00 00 00 00 00 11 53 24 00 00 F8 43 00 00 D4` | 9299 | 17400 | 8101 |
| `AA 10 01 00 00 00 00 00 00 00 11 B7 24 00 00 F8 43 00 00 38` | 9399 | 17400 | 8001 |
| `AA 10 01 00 00 00 00 00 00 00 11 8C 23 00 00 CC 42 00 00 DF` | 9100 | 17100 | 8000 |
| `AA 10 01 00 00 00 00 00 00 00 11 5E 24 00 00 9E 43 00 00 85` | 9310 | 17310 | 8000 |

The 1 g differences may be rounding; the final tare was actually 9310 g, not 9300 g. Cylinder tare and regulator mass cannot be recovered individually from their sum. The 18 measurement replies were 13580–13620 g, all valid checksums, consistent with gross weight independent of configured tare/capacity. Battery candidate was 85 in every reply; status byte remained 50.

The app used two ATT Write Requests for configuration on connection and six Write Commands for changes. It sent settings again on reconnect; this is evidence of app-to-device configuration, not device persistence. A successful ATT write response acknowledges the characteristic write, not necessarily application-level storage.

## 5. Device-master investigation and outcome

An FFE1 ATT READ is non-mutating, but earlier reads returned the last written command. A subsequent hardware test confirmed that three independent macOS BLE connections each returned AA 00 03 03, not a configuration frame. The ESP32 also reported no valid configuration readback, while the measurement path returned 13.647 kg, battery candidate 86, raw status 50 and zero failed measurement requests.

This rules out standard FFE1 readback as a reliable configuration source for the tested device. It does not prove that no undocumented application-level query exists. The ESP32 is now the source of truth for GasViewESP settings. The failed runtime readback experiment is removed; the configuration decoder and probe are retained for offline research only. No configuration writes are sent to the scale, and vendor app settings are independent.

A future synchronization feature would require a separately verified application query, response, persistence and write acknowledgement. Unknown commands must not be sent speculatively.

## 6. Open questions

| Field / behavior | Status |
| --- | --- |
| Weight field width | Upper two bytes zero in all observed measurements |
| Battery interpretation | Strong candidate: values 85 and 86 observed |
| Raw status 0x32 | Unknown |
| Configuration byte 0x11 | Unknown |
| Authoritative scale configuration query | Not identified |
| Scale-side configuration persistence | Not demonstrated |
| Long-term battery consumption | Not measured |

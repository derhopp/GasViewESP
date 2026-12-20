# iGasView BLE protocol (experimental)

Based on the owner's BLE captures and macOS Bleak tests on a single IGT iGasView scale using the DA14531 Bluetooth chip. No vendor protocol specification was available. No device addresses, personal logs or credentials are included here.

## Transport

Connect to the scale with its public MAC address, discover service FFE0 and characteristic FFE1, and subscribe to notifications (CCCD 2902). The ATT handles observed in one device are not assumed by the component.

| Direction | Data | GATT operation |
| --- | --- | --- |
| Host to scale | ASCII AT+OPEN (41 54 2B 4F 50 45 4E), no CR/LF | Write without response |
| Host | Wait 500 ms | |
| Host to scale | AA 00 03 03 | Write with response |
| Scale to host | AA 06 83 ... | Notification |

A READ on FFE1 returned the last written command, not the measurement. The longer configuration command in the vendor trace was not needed for the independent readout. Do not send unknown configuration commands.

## Measurement

Example: AA 06 83 38 35 00 00 32 56 7E.

| Zero-based offset | Size | Meaning |
| --- | --- | --- |
| 0 | 1 | Start byte AA |
| 1 | 1 | Payload length 06 (inferred) |
| 2 | 1 | Response command 83 |
| 3 | 4 | Little-endian gross grams (provisional width; upper two bytes always zero in captures) |
| 7 | 1 | Unknown status; observed 0x32 |
| 8 | 1 | Battery candidate; observed 0x56 = 86, vendor app reported 85% at another time |
| 9 | 1 | SUM8 of bytes 1 through 8 |

The example decodes to 13.624 kg. The checksum is the low eight bits of the sum, excluding the start byte and checksum. Only complete ten-byte frames with the expected header and checksum are accepted.

## Timing

Five independent requests at roughly 60-second intervals over one BLE connection succeeded, with response latencies of 83–141 ms after writing the query. ASCII AT+PWRM0 followed by CR/LF appeared (three times) around 15.2 seconds after each wake. This is consistent with a sleep transition, not proof of the internal power state. In a separate five-second test, one of five queries failed around the status notification. Therefore the minimum regular interval is 30 seconds; default is five minutes (not yet hardware-tested). Short bounded retries are used only on failure.

The battery interpretation, exact weight field width, unknown status, other scale variants, battery life, and actual ESP32 behavior remain unverified. This is a convenience monitor, not a safety device.

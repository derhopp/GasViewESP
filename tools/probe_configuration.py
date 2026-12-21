"""Read-only macOS/other Bleak probe; never writes to the scale."""
import argparse
import asyncio
from bleak import BleakClient, BleakScanner

UUID = "0000ffe1-0000-1000-8000-00805f9b34fb"

def decode(data):
    if (len(data) != 20 or data[:3] != bytes.fromhex("AA1001")
            or sum(data[1:-1]) & 255 != data[-1]):
        return None
    tare = int.from_bytes(data[11:15], "little")
    full = int.from_bytes(data[15:19], "little")
    if tare > 1000000 or full <= tare or full - tare > 1000000:
        return None
    return tare, full, full - tare

async def main(name, count, interval):
    device = await BleakScanner.find_device_by_filter(
        lambda d, a: (a.local_name or d.name or "") == name, timeout=30
    )
    if device is None:
        raise RuntimeError("Scale not found; close the vendor app and check range")
    for i in range(count):
        try:
            async with BleakClient(device, timeout=20) as client:
                print("Connection", i + 1, "of", count)
                raw = bytes(await asyncio.wait_for(client.read_gatt_char(UUID), timeout=5))
                print("FFE1 READ:", raw.hex(" ").upper())
                value = decode(raw)
                if value is None:
                    print("No valid configuration frame")
                else:
                    print("Candidate tare/full/capacity (g):", value)
                    print("Readback is not proof of persistent configuration.")
        except Exception as exc:
            print("Read failed:", type(exc).__name__, str(exc))
        if i + 1 < count:
            await asyncio.sleep(interval)

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--name", required=True, help="Exact advertised device name")
    parser.add_argument("--count", type=int, default=3)
    parser.add_argument("--interval", type=float, default=20)
    args = parser.parse_args()
    if args.count < 1 or args.interval < 0:
        parser.error("count must be positive and interval nonnegative")
    asyncio.run(main(args.name, args.count, args.interval))

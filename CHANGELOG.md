# Changelog

## 0.2.0

Gate 0 on-chip checks. A compiled image is still not a hardware result.

- `SYSTEM.INFO` carries the IDF version, heap, reset reason, and flash/PSRAM identity fields.
- `SYSTEM.CLOCK` and `SYSTEM.TIMER` classify clock-tree and GPTimer samples. They do not claim an external frequency or a sample rate.
- Evidence schema `esp-capability.evidence.v2` adds classification, measurement, device, and capability-firmware identity. `original_firmware` stays null in the device record; the campaign file supplies it.

## 0.1.0

Phase 0 inventory and a hub-base scaffold.

- Vendored esp-hub-base 1.12.0 at `8201975`, no core fork.
- Capability engine with `SYSTEM.INFO`, JSON evidence, and host-side negative classification tests.
- No RX, TX, loopback, PLL, BLE, or 802.15.4 test.
- No hardware boot and no technology-audit write.

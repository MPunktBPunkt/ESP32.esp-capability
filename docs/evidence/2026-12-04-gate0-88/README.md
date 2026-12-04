# Gate 0 on `.88` — 2026-12-04

Temporary capability image, then the original app restored. `.89` was not opened.

| | |
|--|--|
| Board | `.88`, USB serial `54CE026242`, `/dev/ttyACM0` |
| MAC | `68:b6:b3:29:33:9c` |
| Original app | ESP32.esp-iq `0.3.4`, file `iq.0.3.4.esp32s3.bin`, size 1286064, SHA-256 `d263855a2a7bd4057eb3d6650740dc8eeeff99623f818be3f65331d772221a5a` |
| Capability app | `0.2.0`, git `7e563344876d`, build `2026-12-04T14:13:58Z`, size 1265648, SHA-256 `f98258d4af8a545bd16d36c51191175e16069003df671256e397880665fa3d4a` |
| Flash | esptool 5.3.1, chip ESP32-S3, app only at `0x10000`, `--flash-mode keep --flash-freq keep --flash-size keep`. NVS, otadata, and the partition table were not rewritten. |
| Core | Arduino-ESP32 3.3.11. The running image reported ESP-IDF `v5.5.5`. |

`original_firmware` inside each device JSON is null on purpose. This file is the campaign record that supplies it.

## Before

`pre-status.json`: name `Esp-iq`, version `0.3.4`, MAC `68B6B329339C`, `sketchUsed` 1286064, module `iq`, `sysState` ready.

## Capability image

`post-status.json`: version `0.2.0`, same MAC, address `192.168.178.88`, Wi-Fi connected, module `capability`, git `7e563344876d`. The stored device name stayed `Esp-iq` because NVS was not erased.

HTTP `GET /api/capability/run`:

| Test | Result | Classification | Measurement |
|------|--------|----------------|-------------|
| `SYSTEM.INFO` | PASS | MEASURED | ESP32-S3, 2 cores, module N8R2, flash 8388608 XMC/Micron, PSRAM 2097152 quad AP_3v3, `chip_revision_raw` 1 |
| `SYSTEM.CLOCK` | PASS | MEASURED | API XTAL 40000000, APB 80000000, CPU 240000000 Hz |
| `SYSTEM.TIMER` | PASS | MEASURED | 1 MHz GPTimer, 100001 µs, count 100010, error 9 |
| `NO.SUCH` | UNKNOWN | UNKNOWN | `test_not_registered`, not REJECTED |

Clock and timer values are on-chip API results. They are not an external frequency count and not a sample-rate claim. esptool reported the same 40 MHz crystal while connecting. `chip_revision_raw` 1 is the Arduino `chipRev` encoding; esptool called the chip revision v0.1. That distinction is already A-2026-137 `C-INV-007`.

The `SYSTEM.INFO` note in `SYSTEM.INFO.json` ends at `package is`. Image `7e563344876d` stored the note in a 220-byte field and cut the rest. The measurement object is complete. A later source edit shortens that sentence; that edit was not flashed.

The reset into the capability image was esptool's RTS hard reset. The firmware reported `reset_reason` `power_on`. Those are different statements.

A serial `RUN NO.SUCH` on `/dev/ttyACM0` returned the same JSON schema. The capture closed before the line finished, so the HTTP bodies are the records.

## After

`restored-status.json`: version `0.3.4`, same MAC, `sketchUsed` 1286064, module `iq`, `iqEnabled` true, Wi-Fi connected, `sysState` ready. esptool verified the written app hash before the hard reset.

`.89` stayed on `/dev/ttyACM1` and was not flashed. Its HTTP status during the restore was HuProbe `0.3.8`, MAC `68:b6:b3:2b:c5:68`.

No technology-audit entry. The identity and the 40 MHz crystal were already on record. This run shows that the capability image boots, measures, and gives the board back.

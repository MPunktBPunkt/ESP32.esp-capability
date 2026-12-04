# Status — 0.1.0 scaffold

Checked 2026-12-04. A compiled binary is a software path. No capability below is a hardware PASS.

| Item | State |
|------|--------|
| Repository `MPunktBPunkt/ESP32.esp-capability` | created with this commit |
| Family layout, GPL-3, hub pin, README shape | applied |
| technology-audit read before implementation | yes, local `86bf8eb`, in sync with origin |
| Auftrag id `A-2026-139` | already the tune-trace audit; not reused |
| Capability matrix | `docs/CAPABILITY-MATRIX.md` |
| esp-hub-base 1.12.0 @ `8201975` | vendored, `check` CLEAN, no core fork |
| Standalone sketch | software only; not flashed |
| `ESPHUB_ENABLE_CAPABILITY` | compile gate, default 1 |
| USB flash on a lab board | not done; `.88` and `.89` stay on ESP32.esp-iq |
| OTA | base `OtaService` linked; not run |
| Engine `RUN` / classification / JSON | host test only |
| `SYSTEM.INFO` on hardware | NOT_TESTED |
| RX, TX, loopback, PLL, BLE, Zigbee tests | not implemented |
| Negative tests | unregistered id, missing version, unread chip, incomplete identity; host only |
| New audit in technology-audit | none; no new measurement |
| Hardware boot | NOT_TESTED |

## Gate 0

| Check | State |
|-------|--------|
| Source tree matches the hub consumer pattern | done |
| Host engine tests | passed, 2026-12-04 (`scripts/test-engine.sh`) |
| `arduino-cli` esp32s3 build | passed, capability gate 1 and 0; binaries not committed |
| Boot, USB session, web, network, serial `RUN SYSTEM.INFO` | NOT_TESTED |

Gate 1 (RX) has not started.

# Status — 0.3.0 gate 1

Checked 2026-12-04. A compiled binary is a software path. Hardware rows below cite the captured run, not the build.

| Item | State |
|------|--------|
| Repository `MPunktBPunkt/ESP32.esp-capability` | created with this commit |
| Family layout, GPL-3, hub pin, README shape | applied |
| technology-audit read before implementation | yes, local `86bf8eb`, in sync with origin |
| Auftrag id `A-2026-139` | already the tune-trace audit; not reused |
| Capability matrix | `docs/CAPABILITY-MATRIX.md` |
| esp-hub-base 1.12.0 @ `8201975` | vendored, `check` CLEAN, no core fork |
| Standalone sketch | booted on `.88`, then original app restored |
| `ESPHUB_ENABLE_CAPABILITY` | compile gate, default 1 |
| USB flash on a lab board | app-only on `.88`; `.89` not opened |
| OTA | base `OtaService` linked; not run |
| Engine `RUN` / classification / JSON | host tests, plus HTTP on `.88` |
| `SYSTEM.INFO` / `SYSTEM.CLOCK` / `SYSTEM.TIMER` | PASS / MEASURED on `.88`, evidence `docs/evidence/2026-12-04-gate0-88` |
| `PERIPHERAL.I2S` | PASS / MEASURED on `.88`, two runs, evidence `docs/evidence/2026-12-04-gate1-i2s-88`. Pins unused. Integrity and loopback NOT_TESTED |
| RX, TX, loopback, PLL, BLE, Zigbee tests | not implemented |
| Negative tests | host cases, plus device `NO.SUCH` → UNKNOWN |
| New audit in technology-audit | none from Gate 0 or Gate 1 |
| `.88` after Gate 1 | iq `0.3.4`, `sketchUsed` 1286064, module `iq`, Wi-Fi connected |

## Gate 0

| Check | State |
|-------|--------|
| Source tree matches the hub consumer pattern | done |
| Host engine tests | passed, 2026-12-04 (`scripts/test-engine.sh`) |
| `arduino-cli` esp32s3 build | passed, capability gate 1 and 0; binaries not committed |
| Boot, web, network, HTTP `RUN` on `.88` | done, then iq `0.3.4` restored |
| Serial `RUN` | JSON seen for `NO.SUCH`; the saved capture is incomplete. HTTP records are complete |

## Gate 1

| Check | State |
|-------|--------|
| I2S API taken from core 3.3.11, no IDF upgrade | `i2s_channel` in `driver/i2s_std.h`. No prior I2S or GDMA caller in this tree or hub-base |
| Host engine tests | passed, 2026-12-04 (`scripts/test-engine.sh`) |
| `arduino-cli` esp32s3 build | passed. Binary not committed. SHA-256 `e346b41a552ecd5a4dba13488e0021c81e4ea2a22e6963a1b3d426b4cb219cf3` |
| HTTP `SYSTEM.INFO` and `PERIPHERAL.I2S` on `.88` | done, image `79a400f053ad`, then iq `0.3.4` restored |
| Rates actually run | 8, 16, and 48 kHz, both runs. Measured byte rate within 0.1% of configured. Not a hardware maximum |
| DMA | pool 5760 bytes reported by the driver. ISR not hooked |
| Data integrity / external loopback | NOT_TESTED |
| CAP16, IQ, RF, PLL, BLE, Wi-Fi capability | not tested and not claimed from this run |

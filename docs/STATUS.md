# Status — 0.2.0 gate 0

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
| RX, TX, loopback, PLL, BLE, Zigbee tests | not implemented |
| Negative tests | host cases, plus device `NO.SUCH` → UNKNOWN |
| New audit in technology-audit | none; identity and 40 MHz crystal were already recorded |
| `.88` after the run | iq `0.3.4`, `sketchUsed` 1286064, module `iq` |

## Gate 0

| Check | State |
|-------|--------|
| Source tree matches the hub consumer pattern | done |
| Host engine tests | passed, 2026-12-04 (`scripts/test-engine.sh`) |
| `arduino-cli` esp32s3 build | passed, capability gate 1 and 0; binaries not committed |
| Boot, web, network, HTTP `RUN` on `.88` | done, then iq `0.3.4` restored |
| Serial `RUN` | JSON seen for `NO.SUCH`; the saved capture is incomplete. HTTP records are complete |

Gate 1 (RX) has not started.

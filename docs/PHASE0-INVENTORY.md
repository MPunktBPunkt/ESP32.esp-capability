# Phase 0 — Inventory

Date: 2026-12-04. Sources read locally, not from memory.

| Tree | Commit | Remote |
|------|--------|--------|
| technology-audit | `86bf8eb` | `main` matches origin |
| ESP32.esp-hub | `f8c9f93` | `main` matches origin |
| ESP32.esp-iq | `dddd7aa` | `main` matches origin |

`MPunktBPunkt/ESP32.esp-capability` did not exist. No other org repository is a capability engine. Neighbours are products: `ESP32.esp-iq`, `esp32.rfmonitor`, `esp32.toolnode`.

## Audit id collision

The work order is numbered **A-2026-139**. That id is already the audit `esp32-s3-tune-trace-2026-12` (“Zeitaufgelöster Tune-Trace eines Offset-Aufrufs”), status `evidence`, five claims. Audit ids are immutable. This repository does not open a second A-2026-139 and does not edit `audits/INDEX.yaml`. The next campaign id is assigned by `ta-assist index` when there is a new measurement. There is no new measurement in 0.1.0.

technology-audit standard in current campaign headers: **0.7.2**. Index count: **138** audits, `A-2026-001` through `A-2026-139`.

## esp-hub-base

Expected pin **1.12.0** is still current.

- Pinned consumer revision used by ESP32.esp-iq: `82019757887ecc982de0af0debc51fc22c78f8c9`
- Hub HEAD `f8c9f93` is later (docs and sync tooling) and still has `FW_VERSION "1.12.0"`
- This repo vendors that same pin. `hub_base_sync.py check` is the drift gate. No intentional fork.
- Module gate that already exists: `ESPHUB_ENABLE_EXAMPLE_MODULE`, `ESPHUB_ENABLE_TEST_MODULE`. ESP32.esp-iq added `ESPHUB_ENABLE_IQ_MODULE`. This repo adds `ESPHUB_ENABLE_CAPABILITY` the same way.
- OTA, web, heartbeat, logging, recovery, and WiFiManager live in `src/core` (`OtaService`, `WebUi`, `HubClient`, `DiagLog`, `NetworkWifi`). They are deployment and runtime, not capabilities.
- `BaseModule::handleCommand` is unused by the core. Serial `RUN` therefore sits in the capability adapter, not in a new hub command system.

Lab boards seen by A-2026-137, and still the reason this scaffold was not flashed:

| Port | Identity in A-2026-137 | Role |
|------|------------------------|------|
| `/dev/ttyACM0` | ESP32-S3 MAC `68:b6:b3:29:33:9c`, then image `iq.0.3.4` | RX `.88` |
| `/dev/ttyACM1` | ESP32-S3 MAC `68:b6:b3:2b:c5:68` | TX `.89`; later audits moved it to esp-iq 0.3.7 / 0.3.8 |
| `/dev/ttyUSB0` | ESP32-D0WDQ6, app image not an ESP image at offset 0 | not the S3 lab target |
| HTTP `.87` | `bt-analyzer` 0.4.8, different MAC, no serial match | not this firmware |

A-2026-139 itself was measured on `.89` at firmware 0.3.8. Replacing that image was not part of Phase 0.

## What already exists

**FACT, lab, do not re-implement as if unknown**

- S3 CAP16 dump path and packing. A-2026-121 `C-IQ-002` `C-IQ-003` `C-IQ-008`.
- esp-iq module on the hub pin, CAP16 through the module, IQTX, host IQCAP. A-2026-125.
- Sample rates 80/40/16 MS/s and trusted relative span ±5 MHz on clean frames (RMS &lt; 170). A-2026-127 `C-RX-001` `C-RX-005` `C-RX-007`.
- Relative baseband mapping for Wi-Fi tone offsets and for NCO-clear IQ tones inside that span. A-2026-127 `C-RX-003` `C-RX-004`.
- Narrowband IQ burst transmitter, not continuous 80 MS/s TX. A-2026-128 `C-WFM-008` `C-WFM-009`.
- Controlled BLE 1M GFSK IQ → CAP16 → CRC-valid PDU on the two-board path. A-2026-128 `C-WFM-005`.
- Two-board TX checked by an independent CAP16. A-2026-123 `C-TX-003`.

**PARTIAL / INFERENCE, not a new FACT**

- Arbitrary IQ fidelity and simple 2-FSK beyond the gated tone/BLE cases. A-2026-128 `C-WFM-006` `C-WFM-007`.
- Analog RX bandwidth while the product leaves the LPF in PHY auto. A-2026-127 `C-RX-013`.

**UNKNOWN**

- Absolute LO hertz and dBm. A-2026-127 `C-RX-010`, A-2026-135 `C-S3PLL-014`, A-2026-136 `C-RFPLL-008` `C-RFPLL-009`.
- NCO word, playback, and AGC during the A-2026-139 offset trace. `C-139-005`.
- Same-chip TX+RX as a calibrated loopback. The evidenced loopback uses two S3 boards. `C-S3PLL-013` says both paths can call `set_chanfreq`, so one board’s tone is not an absolute calibrator of its own RX LO.

**REJECTED, do not rebuild**

- Tune-command acceptance as proof of RF span. A-2026-121 `C-IQ-009`.
- Continuous lossless ~80 MS/s host streaming. A-2026-127 `C-RX-009`, A-2026-128 `C-WFM-009`.
- Full ±40 MHz as the trusted analysis span. A-2026-127 `C-RX-011`.
- Polar PHY TX as a measured RF fact of this lab. A-2026-128 `C-WFM-010`.
- “BLE/Zigbee is FACT because narrowband IQ TX is FACT.” A-2026-129 `C-ZB-006`, A-2026-130 `C-AMB-006`.
- ESP32-S3 as an IEEE 802.15.4 radio. A-2026-132 `C-ZBF-001` `C-ZBF-005`. C6/H2 were not attached.

## What is reused

| Piece | Where it stays |
|-------|----------------|
| Build, board FQBN, logging, Wi-Fi, web shell, modules, OTA, recovery | vendored `esp-hub-base` 1.12.0 |
| Define gate and vendor manifest | same mechanism as ESP32.esp-iq |
| CAP16 / IQTX / host FFT | ESP32.esp-iq and technology-audit; not copied |
| TX NCO path | `esp-iq/lab/nco_iq_tx_idf`, an ESP-IDF lab app, not a hub library |
| Evidence model | technology-audit `claims.yaml` + `EVID-…`; firmware JSON is only a transport |

## What is new in this repository

The engine boundary: registry, result names, and one JSON object per run, with no hub include and no register write. Registered tests are `SYSTEM.INFO`, `SYSTEM.CLOCK`, and `SYSTEM.TIMER`. RF tests from the matrix stay named and NOT_TESTED.

## Engine versus adapter

| Engine | Adapter only |
|--------|----------------|
| `RUN` dispatch, result enum, JSON schema `esp-capability.evidence.v2` | `CapabilityModule`, serial, HTTP, UiTab, `src/hw` |
| Classification of an already filled identity | Chip, MAC, flash, PSRAM, uptime |
| `audit_refs` as a pointer | `ESPHUB_ENABLE_CAPABILITY` |

OTA and the web shell stay in `src/core`. A test must not require OTA.

## First vertical slice, not built

`RUN LOOP.TONE` is still the right end-to-end proof, on the evidenced two-board path (`.89` TX, `.88` CAP16), with FFT, peak, SNR, frequency error, saturation, and JSONL. It is not a single-chip fact, and it is not in 0.2.0. Gate 0 boot on `.88` is recorded in `docs/evidence/2026-12-04-gate0-88`. The pin-free I2S TX run is `docs/evidence/2026-12-04-gate1-i2s-88`. The pin-free I2S RX run is `docs/evidence/2026-12-04-gate2-i2s-88`. The GPIO4 I2S pad loopback is `docs/evidence/2026-12-04-gate3-i2s-loopback-88`. Its width and rate characterization is `docs/evidence/2026-12-04-gate4-i2s-characterization-88`. None of these is `LOOP.TONE`. The board was returned to iq `0.3.4`.

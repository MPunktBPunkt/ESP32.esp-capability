# Architecture

Capability engine and ESP-Hub are different things. The engine classifies a test and writes evidence. The hub is the runtime that boots, serves the web UI, and registers one module.

```text
ESP32.esp-capability
│
├── src/capability          Capability engine (no hub headers, no MMIO)
│   ├── registry            RUN <TEST>
│   ├── classification      PASS FAIL PARTIAL UNKNOWN NOT_TESTED REJECTED
│   └── evidence            one JSON object, esp-capability.evidence.v2
│
├── src/adapter             ESP-Hub BaseModule
│   ├── serial              RUN <TEST> → one JSONL line
│   ├── HTTP                /api/capability/tests  /api/capability/run
│   └── UiTab               existing hub tab registry
│
├── src/core                vendored esp-hub-base 1.12.0 (BASE_SYNC)
│
└── deployment              USB flash and OTA come from the base, not from a test
```

## What is in the engine

- Test registry and the result names.
- `SYSTEM.INFO`, which classifies an identity struct the adapter already filled.
- `SYSTEM.CLOCK` and `SYSTEM.TIMER`, which classify samples the adapter collected. The engine does not touch the clock tree or a timer itself.
- `PERIPHERAL.I2S` and `PERIPHERAL.I2S.RX`, which classify samples the adapter already filled. The engine does not call I2S.
- `PERIPHERAL.MEM.BURST`, `PERIPHERAL.MEM.HOLD`, and `PERIPHERAL.MEM.DMA`, which classify copy samples the adapter already filled. The engine does not copy memory.
- JSON evidence. `audit_refs` points at an existing audit. It does not copy the claim.

## What is only in the adapter

- `ESPHUB_ENABLE_CAPABILITY` registration in the sketch.
- Serial line reader, HTTP routes, and the Capability tab.
- Reading chip model, Wi-Fi MAC, flash size, and PSRAM through the ESP Arduino API and copying them into `cap::Identity`.
- `src/hw/OnChip.cpp`: `esp_clk_tree_src_get_freq_hz` and one GPTimer window. Those calls stay out of the engine.
- `src/hw/I2sDma.cpp`: pin-free I2S0 TX and RX channels through `i2s_channel`. Those calls stay out of the engine. RX counts `on_recv` from an IRAM callback. No GPIO is routed.
- `src/hw/MemCopy.cpp`: `memcpy` and AHB-GDMA `esp_async_memcpy` of a synthetic int8 IQ buffer. Those calls stay out of the engine.

## What is still not implemented

`RF.CSI.5` and `RF.CSI.10` copy Wi-Fi CSI into PSRAM. `RF.MATRIX` reads the public Wi-Fi configuration and a fixed list of registers. `RF.SNAP` repeats that read on the current association and does not change the channel. A second board can move its SoftAP with `APCH`; the station follows and `RF.SNAP` reads there. `RF.ROUTE` connects named GPIO-matrix indices to GPIO4, samples the pad, and releases the pin. Those commands do not write a register and are not CAP16. `RF.SNAP` does send ordinary TCP attempts to the associated gateway during the CSI window. The CSI run is `docs/evidence/2026-12-04-gate-rf-wifi-csi-88`. The routing run is `docs/evidence/2026-12-04-gate-rf-observability-88`. The channel sweep is `docs/evidence/2026-12-04-gate-rf-channel-sweep-88`. RF TX, PLL writes, BLE, and 802.15.4 are not implemented. The I2S tests do not stand in for those paths. The MEM commands move a synthetic buffer. They do not stand in for CAP16 either.

## Two runtimes, one engine

Standalone is this sketch: USB, serial, the base web UI, and the capability module. The hub-module mode is the same module, left unregistered when `ESPHUB_ENABLE_CAPABILITY` is 0. There is no second module framework.

## Evidence

Firmware writes `esp-capability.evidence.v2`. `original_firmware` in that object stays null; the campaign note names the image that was replaced. technology-audit remains the knowledge base (`claims.yaml`, `evidence.md`, evidence ids `EVID-…`). A firmware record becomes audit evidence only when a later audit cites the captured file. This repository does not store claims. The `.88` gate-0 capture is `docs/evidence/2026-12-04-gate0-88`. The pin-free I2S TX capture is `docs/evidence/2026-12-04-gate1-i2s-88`. The pin-free I2S RX capture is `docs/evidence/2026-12-04-gate2-i2s-88`. The GPIO4 pad loopback is `docs/evidence/2026-12-04-gate3-i2s-loopback-88`. The width and rate characterization of that pad is `docs/evidence/2026-12-04-gate4-i2s-characterization-88`. The synthetic memory and AHB-GDMA copies are `docs/evidence/2026-12-04-gate5-memory-dma-88`. The sustained RAM-to-PSRAM DMA stream is `docs/evidence/2026-12-04-gate6-psram-stream-88`.

## Loopback shape already in the audit

The evidenced TX→RX path is two boards: `.89` transmits, `.88` captures CAP16. A single-chip loopback is not that result. `RUN LOOP.TONE` is specified, not built.

# PROJECT-DECISION — ESP32.esp-capability

**Datum:** 2026-12-04  
**Status:** Phase 0 inventory, Phase 1 scaffold 0.1.0. No RF test has run in this firmware.  
**SoT:** [technology-audit](https://github.com/MPunktBPunkt/technology-audit)

## Why a separate repository

ESP32.esp-iq is the IQ instrument. This repository is the reusable capability lab: a test runs, a measurement is classified, evidence points back at an audit. It does not absorb IQCAP, the host analyzer, or product logic from esp-iq, hu-probe, or wireguard.

## Why esp-hub-base

`esp-hub-base` 1.12.0 already has the module host, web shell, heartbeat, and OTA. The pin is `8201975`, the same pin ESP32.esp-iq vendors. Hub HEAD `f8c9f93` has not bumped `FW_VERSION` past 1.12.0. No parallel hub is introduced.

## Why the engine is not the hub

A later project must be able to call the engine without booting this sketch. `src/capability` takes an identity struct and returns a result. `src/adapter` is the only file that sees `BaseModule`.

## What 0.1.0 is

A bootable family sketch, once flashed, plus `RUN SYSTEM.INFO`. Flash and boot were not executed. The attached S3 boards are the esp-iq lab instruments from A-2026-137 through A-2026-139.

## Audit id

The work order uses the number A-2026-139. That audit id already belongs to the offset tune trace. This decision does not allocate a new id. A campaign is opened when a run produces evidence worth citing.

## Define

```c
#ifndef ESPHUB_ENABLE_CAPABILITY
#define ESPHUB_ENABLE_CAPABILITY 1
#endif
```

The product sketch registers the module. Another sketch passes `-DESPHUB_ENABLE_CAPABILITY=0` and does not register it.

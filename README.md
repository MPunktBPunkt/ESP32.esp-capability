# ESP32.esp-capability

**ESP32-S3 Capability Firmware / Capability Lab auf esp-hub-base.**

![Version](https://img.shields.io/badge/version-0.2.0-blue)
[![License: GPL v3](https://img.shields.io/badge/License-GPLv3-blue.svg)](https://www.gnu.org/licenses/gpl-3.0)

> Wiederverwendbare Test-, Mess- und Evidence-Firmware. Kein weiteres IQ-Produkt und keine Kopie von ESP32.esp-iq.

`MPunktBPunkt ESP32 · PLATFORM`

Technische Source of Truth: [technology-audit](https://github.com/MPunktBPunkt/technology-audit). Inventory: [`docs/PHASE0-INVENTORY.md`](docs/PHASE0-INVENTORY.md). Architektur: [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md). Traceability: [`docs/CAPABILITY-MATRIX.md`](docs/CAPABILITY-MATRIX.md).

## Stand 0.2.0

| Bereich | Status |
|---------|--------|
| esp-hub-base **1.12.0** @ `8201975`, Define-Gate | im Scaffold |
| Capability Engine, unabhängig vom Hub | `SYSTEM.INFO`, `SYSTEM.CLOCK`, `SYSTEM.TIMER` |
| RX / TX / Loopback / PLL / BLE / 802.15.4 | nicht implementiert, nicht gemessen |
| Boot auf `.88` | einmal `0.2.0`, danach iq `0.3.4` zurück. Evidence: `docs/evidence/2026-12-04-gate0-88` |
| Neuer Audit-Eintrag | keiner; die gelesene Identität war schon erfasst |

Ein grüner Build zeigt nur, dass der Softwarepfad übersetzt. Er zeigt nicht, dass eine Hardware-Capability funktioniert.

## Architektur

```text
src/capability     Engine: RUN, Result, JSON
src/hw             On-chip reads behind the adapter
src/adapter        Hub-Modul, Serial, HTTP, UiTab
src/core           esp-hub-base, nicht forken
```

Standalone ist dieses Sketch. In einem anderen Sketch bleibt das Modul aus, wenn `ESPHUB_ENABLE_CAPABILITY` 0 ist. OTA kommt von `OtaService` der Basis und ist keine Capability.

## Build

```bash
python3 esp-capability/tools/hub_base_sync.py check
./scripts/test-engine.sh
./scripts/build.sh esp32s3
CAPABILITY=0 ./scripts/build.sh esp32s3
```

FQBN wie bei ESP32.esp-iq: `esp32:esp32:esp32s3:PSRAM=enabled,FlashSize=8M,PartitionScheme=min_spiffs`.

Seriell oder `GET /api/capability/run?test=SYSTEM.INFO`. Dieselben Pfade gelten für `SYSTEM.CLOCK` und `SYSTEM.TIMER`. Unbekannte Test-IDs sind `UNKNOWN` mit `test_not_registered`, nicht `REJECTED`.

## License & Support

GNU GPL v3 — siehe [LICENSE](LICENSE). Basis: [ESP32.esp-hub](https://github.com/MPunktBPunkt/ESP32.esp-hub).

If this project is useful, you can support development:

[![Donate](https://img.shields.io/badge/Donate-PayPal-00457C.svg?logo=paypal)](https://www.paypal.com/donate/?business=martin%40bchmnn.de&currency_code=EUR)

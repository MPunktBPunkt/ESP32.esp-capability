# Source matrix

The esp-sdr, eSpDR, ESP32SDR, and esp32-iq-tx trees are not checked out in this workspace. The local primary source is `esp-iq/esp-iq/src/iq/EspSdrCaptureAdapter.cpp`, which names esp-sdr `receiver.c` at `3ab3b65`. A-2026-135 already compared that file, `burst_capture.h`, and eSpDR. This gate does not promote those writings to an Espressif specification, and it does not re-run them.

| Claim | Source opened here | Board | IDF / PHY | Status |
|-------|--------------------|-------|-----------|--------|
| Capture control `0x60033d5c` | product `DUMP_CTRL_REG`; A-2026-135 `REGISTERS.md` | S3, product on `.88` in earlier CAP16 audits | Arduino-ESP32 3.3.11, not a public header | FACT of that source. This gate only read 0 while associated |
| Lane word `0x60033d90` | product `DUMP_LANE_REG` | same | same | FACT of the value the product writes. Idle read here was 0 |
| SRAM owner `0x600c101c` low nibble, value 4 | product `dump_once` ORs 4; A-2026-135 cites the same nibble in esp-sdr | same | same | FACT of the write in those two sources. No transition was observed here |
| Aperture `0x3fcd0000` | product `IQ_BUFFER`; `SOC_RESERVE_MEMORY_REGION(0x3fcb0000, 0x3fce0000)` | S3 | same | FACT of the pointer and the reserve in esp-iq. This image does not reserve it |
| 64 KiB bank, 16384 words, software max 16380 | A-2026-135 `CAPTURE.md` | S3 | same | FACT of those constants. This gate did not walk the bank |
| 10-bit I in bits 9:0, Q in bits 19:10 | product `pack_iq8` keeps bits 9:2 and 19:12 | S3 | same | FACT of the shifts. The discarded low bits make a 10-bit field an inference, not a new silicon measurement |
| 80 / 40 / 16 MS/s | A-2026-127 `C-RX-001`, rate codes 0 / 1 / 6 | S3, esp-iq 0.3.0 and later CAP16 | dump-clock selectors, no software resample | FACT as nominal selectors. Limitation in that claim: board timing was assumed from code and prior lab timing. Not re-measured here |
| Owner value 4 means the capture engine owns the SRAM | the product comment and the OR of 4 | — | — | INFERENCE of the name. The write is FACT. This gate saw 0 and no change |
| Capture during ordinary STA, no extra prep | not claimed by `prepare_rx` | — | — | NOT_PROVEN. The product calls `set_chanfreq`, the PBUS helpers, and `rom_set_rxclk_en` before `dump_once` |
| `0x60033d64` playback | A-2026-135 `TX-NCO.md`, esp32-iq-tx `PLAY` | — | — | Not read and not used. TX replay was not a target |

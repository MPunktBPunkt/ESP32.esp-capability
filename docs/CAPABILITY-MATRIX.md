# Capability matrix

Traceability only: audit claim → evidence → firmware test → this repository's measurement state.

This file is not a second knowledge base. Statements live in [technology-audit](https://github.com/MPunktBPunkt/technology-audit). A row here does not promote a claim.

Audit campaigns do not carry a separate HIGH/MEDIUM confidence field. The status column is the claim status. A row is MEASURED here only when `docs/evidence/` has the captured JSON. Gate 0 (`0.2.0` / `7e563344876d`), Gate 1 (`0.3.0` / `79a400f053ad`), Gate 2 (`0.4.0` / `2a7addaa3ff2`), Gate 3 (`0.5.0` / `bbc4849a7233`), Gate 4 (`0.6.0` / `b81156ea1fa8`), Gate 5 (`0.7.0` / `78555a291280`), Gate 6 (`0.8.0` / `30cdfa6e08fc`), the RF CSI gate (`0.9.0` / `965595c5db48`), the RF observability gate (`0.10.0` / `8314f937b880`), the channel-11 hold (`0.11.0` / `59bf7b7e9bfa`), the SoftAP channel sweep (`0.12.0` / `8865666ebba0`), the CSI path gate (`0.13.0` / `fbb3afaddb96`), the dump-address peek (`0.14.0` / `b67f93c20cf3`), and the 256-word dump (`0.15.1` / `4af062ae0a0e`) each ran on `.88` and that board was restored to ESP32.esp-iq `0.3.4` afterwards. The 0.12.0 sweep and the 0.13.0 path gate also restored `.89` to `0.3.8`. The 0.14.0 peek and the 0.15.1 dump did not open `.89`. An I2S row is not a CAP16, IQ, or RF row. A memory-throughput row is not one either.

| Capability | Audit status | Evidence | Firmware test | Target | This repo |
|------------|--------------|----------|---------------|--------|-----------|
| CAP16 snapshot, CRC-valid, lab `.88` | FACT | A-2026-121 `C-IQ-008`; A-2026-125 `C-IQMOD-012` `C-IQMOD-013` | `RX.CAP16` | S3 | NOT_TESTED, not implemented |
| Rates 80 / 40 / 16 MS/s | FACT | A-2026-127 `C-RX-001` | `RX.CAP16` | S3 | NOT_TESTED |
| Trusted relative span ±5 MHz, clean frames | FACT | A-2026-127 `C-RX-005` | `RX.FFT` | S3 | NOT_TESTED |
| Full ±40 MHz as trusted span | REJECTED | A-2026-127 `C-RX-011` | — | S3 | do not implement |
| Absolute RF Hz or dBm | UNKNOWN | A-2026-127 `C-RX-010`; A-2026-125 `C-IQMOD-039` | — | S3 | do not claim |
| IQCAP host contract `(I,-Q)` int8 | FACT | A-2026-125 `C-IQMOD-004` `C-IQMOD-015` | host, not this firmware | host | stays in ESP32.esp-iq |
| Wi-Fi tone TX, relative baseband | FACT | A-2026-123 `C-TX-002`; A-2026-128 `C-WFM-001` | `TX.TONE` | S3 | NOT_TESTED |
| Narrowband IQ burst TX after NCO clear | FACT | A-2026-123 `C-TX-014` `C-TX-016`; A-2026-128 `C-WFM-008` | `TX.IQ` | S3 | NOT_TESTED |
| Polar PHY TX as measured RF | REJECTED | A-2026-128 `C-WFM-010` | — | S3 | not a capability |
| Continuous ~80 MS/s host IQ stream, RX or TX | REJECTED | A-2026-127 `C-RX-009`; A-2026-128 `C-WFM-009` | — | — | do not build |
| Two-board TX → independent CAP16, relative BB | FACT | A-2026-123 `C-TX-003`; A-2026-128 `C-WFM-001` | `LOOP.TONE` | `.89` TX, `.88` RX | NOT_TESTED |
| Same-chip TX and RX loopback | not established | A-2026-135 `C-S3PLL-013` (shared `set_chanfreq`, not an absolute calibrator) | `LOOP.TONE` | one S3 | UNKNOWN, do not treat as the evidenced path |
| PLL/regi2c bytes after existing tune commands | FACT as bytes read | A-2026-136 `C-RFPLL-004`; A-2026-138 `C-138-006`; A-2026-139 `C-139-001` | `PLL.READ` | S3 | `CAP1` calls `set_chanfreq` only as path 0 of the existing `prepare_rx`. No new tune sequence |
| Associated CSI copied into PSRAM | FACT | A-2026-144 `C-144-001` `C-144-002` | `RF.CSI.5` `RF.CSI.10` | `.88` | PASS. Channel 11, no drop, no checksum miss. Not CAP16 and not IQ |
| Register bytes on that station | FACT as bytes | A-2026-144 `C-144-003`; A-2026-145 `C-145-001` | `RF.MATRIX` `RF.CSI.5` | `.88` | read-only. The associated image matched again on two later boots. Meaning UNKNOWN |
| Named GPIO-matrix index on GPIO4 | FACT as a pad level | A-2026-145 `C-145-002` | `RF.ROUTE` | `.88` | sampled. Not a PHY ADC stream and not IQ |
| Associated register bytes, including nine further addresses | FACT as bytes | A-2026-146 `C-146-001` | `RF.SNAP` | `.88` | two holds on channel 11, all 28 bytes matched. Meaning UNKNOWN |
| Register bytes across channels 1–11 at constant association | FACT as bytes | A-2026-147 `C-147-001` | `RF.SNAP` | `.88` STA, `.89` SoftAP | PASS. Five bytes followed the channel. Twenty-three, including digital BBPLL `0x66`, stayed put. Field function UNKNOWN. Channel 12 rejected |
| Those five bytes against the nominal channel plan | arithmetic match on `0x63`; ramp on `0x62` | A-2026-148 `C-148-001`; A-2026-149 `C-149-001` `C-149-002` | desk check of the A-2026-147 JSON and the A-2026-139 snapshots | `.88` bytes, `.89` not opened | 11/11 on the 24-bit word, role INFERENCE. `0x62` ramp is FACT. At nominal 2412 the codes are 227 and 220. Cap/VCO name UNKNOWN |
| CSI callback versus a Wi-Fi RX ADC buffer | FACT for the callback boundary; ADC buffer NOT_AVAILABLE | A-2026-150 `C-150-001` `C-150-002` | `CSIH`, SoftAP `BCAST` | `.88` STA, `.89` SoftAP | Beacon-only callbacks 0. Unicast callbacks present. Signed sums not repeatable. Not ADC samples and not raw I/Q |
| Dump-control addresses while associated, no capture armed | FACT as the idle reads | A-2026-151 `C-151-001` | `PEEK` | `.88` only | Three control words read 0. Four SRAM words were not a dump. Capture writes NOT_EXECUTED |
| Existing 256-word dump, rate code 0 | FACT for completion; ADC stream NOT_PROVEN | A-2026-152 `C-152-001` `C-152-002` | `CAP1` | `.88` only | Gate 12. Three runs, done bit set, marker replaced, control words restored. A and C are one repeated word. B has 230 distinct words. Not a sample rate and not 10-bit I/Q |
| Sample format, rate, and RF sensitivity of that dump | NOT_RUN | Gate 12 did not produce one repeated texture | — | `.88` | Gate 13 stopped. Packing, FFT, CAP16 cross-check, and a quiet-versus-traffic pair were not measured |
| A named VCO field behind the five channel bytes | UNKNOWN | A-2026-148 `C-148-002` `C-148-004`; A-2026-149 | `RF.SNAP` read only | `.88` | Gate 14. Channel API is the existing path. Direct register write NOT_EXECUTED. Absolute hertz UNKNOWN |
| An observable AGC or RX-gain code | NEIN on this run | symbol names in `libphy.a`; header `wifi_pkt_rx_ctrl_t` | `RF.SNAP`, `CSIH` | `.88` | Gate 14 AGC. Channel held. 28 bytes stable. RSSI −40. No power step. Register write NOT_EXECUTED. Gain number UNKNOWN |
| Absolute LO, VCO, PFD, capacitor meaning | UNKNOWN | A-2026-135 `C-S3PLL-014`; A-2026-136 `C-RFPLL-008` `C-RFPLL-009`; A-2026-139 `C-139-005` | — | S3 | do not promote by code |
| Controlled BLE 1M GFSK to CRC-valid PDU | FACT | A-2026-128 `C-WFM-005`; A-2026-130 `C-AMB-001` | `BLE.TEST` | two-board lab | NOT_TESTED; demod is not this firmware |
| Ambient BLE as reliable as controlled BLE | REJECTED | A-2026-130 `C-AMB-006` | — | S3 | do not present as proven |
| IEEE 802.15.4 radio on ESP32-S3 | REJECTED | A-2026-132 `C-ZBF-001` `C-ZBF-005`; A-2026-129 `C-ZB-004` | `ZB.TEST` | S3 | not an S3 PHY |
| Tune command covers 802.15.4 channel MHz | FACT | A-2026-129 `C-ZB-001` | — | S3 | tune is not demod |
| esp-hub-base 1.12.0 vendor, no core fork | FACT for ESP32.esp-iq | A-2026-125 `C-IQMOD-007` `C-IQMOD-008` | `SYSTEM.INFO` | family | same pin; `0.2.0` booted on `.88` and was removed |
| Identity of lab `.88` on this image | MEASURED | `docs/evidence/2026-12-04-gate0-88` | `SYSTEM.INFO` | `.88` | PASS; matches the known N8R2 board. `chip_revision_raw` stays the Arduino encoding |
| XTAL, APB, and CPU from `esp_clk_tree` | MEASURED API values | same directory | `SYSTEM.CLOCK` | `.88` | 40 / 80 / 240 MHz reported. Not an external count |
| GPTimer against `esp_timer` for ~100 ms | MEASURED on-chip | same directory | `SYSTEM.TIMER` | `.88` | error 9 counts at 1 MHz. Not a sample rate |
| OTA via base `OtaService` | infrastructure present | hub base, not remeasured here | — | family | not a capability |
| I2S `i2s_channel` API in core 3.3.11 / IDF v5.5.5 | FACT | `docs/I2S-DMA.md` | `PERIPHERAL.I2S` | this tree | present. Legacy `driver/i2s.h` is unused |
| I2S0 standard init, pins unused | MEASURED | `docs/evidence/2026-12-04-gate1-i2s-88` | `PERIPHERAL.I2S` | `.88` | init, write, and return. Two runs PASS. No pad routed |
| Driver DMA buffer pool | MEASURED | same directory | `PERIPHERAL.I2S` | `.88` | 6 descriptors, 240 frames, 5760 bytes from `i2s_channel_get_info` |
| DMA ISR completions counted | NOT_TESTED | same directory | `PERIPHERAL.I2S` | `.88` | callback not registered. `dma_sent` stays 0 |
| TX write paced at 8 / 16 / 48 kHz | MEASURED | same directory | `PERIPHERAL.I2S` | `.88` | write duration within 0.1% of the configured byte rate. Not a pin measurement |
| I2S data integrity | NOT_TESTED | same directory | `PERIPHERAL.I2S` | `.88` | no readback |
| External I2S loopback | NOT_TESTED | same directory | `PERIPHERAL.I2S` | — | no wiring |
| Highest rate this ladder ran | MEASURED | same directory | `PERIPHERAL.I2S` | `.88` | 48000 Hz configured. measured 192045 and 192047 B/s |
| IQ or RF sampling from the Gate 1 I2S run | UNKNOWN | — | — | — | does not prove CAP16 or 80 MS/s |
| I2S0 RX init, pins unused | MEASURED | `docs/evidence/2026-12-04-gate2-i2s-88` | `PERIPHERAL.I2S.RX` | `.88` | init, read, and return. Two runs PASS. No pad routed |
| `on_recv` completions counted | MEASURED | same directory | `PERIPHERAL.I2S.RX` | `.88` | IRAM callback. `dma_recv` equals `bytes` on every step. `ovf` 0 |
| RX read paced, 16-bit stereo 48 / 96 / 192 kHz | MEASURED | same directory | `PERIPHERAL.I2S.RX` | `.88` | byte rate within 0.03% of configured. Not a pin measurement |
| 24-bit stereo at 48 kHz | MEASURED | same directory | `PERIPHERAL.I2S.RX` | `.88` | DMA frame 6 bytes. `bclk_hz` 2304000. Not widened to 32-bit slots |
| 32-bit stereo at 48 kHz | MEASURED | same directory | `PERIPHERAL.I2S.RX` | `.88` | DMA frame 8 bytes. `bclk_hz` 3072000 |
| 16-bit mono at 48 kHz | MEASURED | same directory | `PERIPHERAL.I2S.RX` | `.88` | DMA frame 2 bytes. Reported `bclk_hz` stayed 1536000, same as stereo |
| I2S RX data integrity | NOT_TESTED | same directory | `PERIPHERAL.I2S.RX` | `.88` | every buffer was zero. No known pattern |
| External I2S loopback | NOT_TESTED | same directory | `PERIPHERAL.I2S.RX` | — | no wiring, no pin driven |
| Highest RX rate this ladder ran | MEASURED | same directory | `PERIPHERAL.I2S.RX` | `.88` | 192000 Hz configured. measured 767811 and 767831 B/s |
| Maximum hardware I2S rate | UNKNOWN | — | — | S3 | Gate 4 matched 288 kHz on the pad and the driver rejected 336 kHz. That is the highest tested match, not a silicon maximum |
| IQ or RF sampling from this RX run | UNKNOWN | — | — | — | does not prove CAP16 or 80 MS/s |
| I2S0 pad loopback, GPIO4 dout and din | MEASURED | `docs/evidence/2026-12-04-gate3-i2s-loopback-88` | `PERIPHERAL.I2S.LOOPBACK` | `.88` | Philips 16-bit stereo. BCLK and WS not pinned. No external wire. Two runs PASS |
| Known pattern compared on that pad | MEASURED | same directory | `PERIPHERAL.I2S.LOOPBACK` | `.88` | 1440 sent, 1440 received, 1438 compared, mismatch 0, at 8, 16, and 48 kHz |
| Slot order on that pad | MEASURED | same directory | `PERIPHERAL.I2S.LOOPBACK` | `.88` | transmitted order matched. `swap` 0. Not a separate one-slot test |
| External two-pin I2S wire | NOT_TESTED | same directory | `PERIPHERAL.I2S.LOOPBACK` | — | no jumper was installed |
| Highest loopback rate this ladder ran | MEASURED | same directory | `PERIPHERAL.I2S.LOOPBACK` | `.88` | 48000 Hz configured. measured 191795 and 191808 B/s. Not a hardware maximum |
| IQ or RF sampling from this loopback | UNKNOWN | — | — | — | does not prove CAP16 or 80 MS/s |
| 24-bit stereo pad compare at 48 kHz | MEASURED | `docs/evidence/2026-12-04-gate4-i2s-characterization-88` | `PERIPHERAL.I2S.WIDTH` | `.88` | mismatch 0, both runs. `bclk_hz` 2304000. mclk multiple 384 |
| 32-bit stereo pad compare at 48 kHz | MEASURED | same directory | `PERIPHERAL.I2S.WIDTH` | `.88` | mismatch 0, both runs. `bclk_hz` 3072000. mclk multiple stayed 256 |
| 16-bit mono left pad compare at 48 kHz | MEASURED | same directory | `PERIPHERAL.I2S.WIDTH` | `.88` | stored samples matched. `bclk_hz` stayed 1536000. Not a second-slot measurement |
| 16-bit stereo pad compare at 96, 192, and 288 kHz | MEASURED | same directory | `PERIPHERAL.I2S.RATE` | `.88` | mismatch 0, both runs. 288 kHz is the highest tested match |
| 336 kHz and 384 kHz on that pad | NOT_SUPPORTED | same directory | `PERIPHERAL.I2S.RATE` | `.88` | `ESP_ERR_INVALID_ARG` before any sample. Not an integrity failure |
| Rates above 384 kHz and the gap 289–335 kHz | NOT_TESTED | same directory | `PERIPHERAL.I2S.RATE` | — | the ladder stopped after the first rejection |
| IQ or RF sampling from this characterization | UNKNOWN | — | — | — | does not prove CAP16 or 80 MS/s |
| Synthetic int8 IQ, internal memcpy 64 KiB for 3 s | MEASURED | `docs/evidence/2026-12-04-gate5-memory-dma-88` | `PERIPHERAL.MEM.HOLD` | `.88` | 374.10 and 374.06 MB/s, mismatch 0. Not a CAP16 rate |
| Synthetic int8 IQ, PSRAM memcpy 64 KiB and 256 KiB for 3 s | MEASURED | same directory | `PERIPHERAL.MEM.HOLD` | `.88` | about 9.4 MB/s, mismatch 0. Below the 32 MB/s byte quantity |
| Synthetic int8 IQ, RAM to PSRAM and PSRAM to RAM, 64 KiB for 3 s | MEASURED | same directory | `PERIPHERAL.MEM.HOLD` | `.88` | about 14.4 and 26.9 MB/s, mismatch 0 |
| 16 KiB memcpy on all four paths for 3 s | MEASURED | same directory | `PERIPHERAL.MEM.HOLD` | `.88` | about 98 MB/s on internal RAM and on PSRAM. Not the 64 KiB PSRAM rate |
| AHB-GDMA internal 16 KiB for 3 s | MEASURED | same directory | `PERIPHERAL.MEM.DMA` | `.88` | 47.87 and 47.83 MB/s, mismatch 0. 64 KiB DMA was a 50 ms burst near 58 MB/s |
| AHB-GDMA directly on PSRAM | MEASURED | same directory | `PERIPHERAL.MEM.DMA` | `.88` | PSRAM to PSRAM held 9.23 and 9.22 MB/s for 3 s. No internal bounce copy |
| 256 KiB internal double buffer | NOT_TESTED | same directory | `PERIPHERAL.MEM.BURST` | `.88` | not allocated. `z=s` |
| TCP of the synthetic stream | NOT_TESTED | same directory | — | — | no socket was opened |
| CPU percent during the copy | NOT_TESTED | same directory | — | `.88` | core 1 recorded. Idle percent not sampled |
| CAP16 or RF from these byte rates | UNKNOWN | — | — | — | a memory copy is not an MS/s sample rate |
| Sustained RAM to PSRAM AHB-GDMA, full block check, 5 s | MEASURED | `docs/evidence/2026-12-04-gate6-psram-stream-88` | `PERIPHERAL.MEM.STREAM` | `.88` | 11.77 MB/s at 64 KiB, mismatch 0. Below 32 MB/s |
| Same DMA path with an end check every block | MEASURED | same directory | `PERIPHERAL.MEM.STREAM` | `.88` | 18.10 MB/s at 64 KiB, mismatch 0. Below 32 MB/s |
| 32, 80, and 160 MB/s on that stream | MEASURED | same directory | `PERIPHERAL.MEM.STREAM` | `.88` | the 5 s stream is below each of those byte rates. Full-check ladder passes 8 MB/s and fails 12 MB/s. Not a PSRAM maximum |
| CAP16 or RF from this stream | UNKNOWN | — | — | — | a RAM-to-PSRAM copy is not an MS/s sample rate |

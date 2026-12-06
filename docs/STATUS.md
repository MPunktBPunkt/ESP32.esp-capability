# Status — 0.17.1 RX-gain force bit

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
| USB flash on a lab board | app-only. Gates through 0.11.0 used `.88` only. The 0.12.0 sweep also flashed `.89` and restored it to iq `0.3.8` |
| OTA | base `OtaService` linked; not run |
| Engine `RUN` / classification / JSON | host tests, plus HTTP on `.88` |
| `SYSTEM.INFO` / `SYSTEM.CLOCK` / `SYSTEM.TIMER` | PASS / MEASURED on `.88`, evidence `docs/evidence/2026-12-04-gate0-88` |
| `PERIPHERAL.I2S` | PASS / MEASURED on `.88`, two runs, evidence `docs/evidence/2026-12-04-gate1-i2s-88`. Pins unused. Integrity and loopback NOT_TESTED |
| `PERIPHERAL.I2S.RX` | PASS / MEASURED on `.88`, two runs, evidence `docs/evidence/2026-12-04-gate2-i2s-88`. Pins unused. `on_recv` matched the read. Integrity and loopback NOT_TESTED on that run |
| `PERIPHERAL.I2S.LOOPBACK` | PASS / MEASURED on `.88`, two runs, evidence `docs/evidence/2026-12-04-gate3-i2s-loopback-88`. GPIO4 dout and din. Pattern matched. Not an external wire |
| `PERIPHERAL.I2S.WIDTH` / `PERIPHERAL.I2S.RATE` | PASS / MEASURED on `.88`, two runs each, evidence `docs/evidence/2026-12-04-gate4-i2s-characterization-88`. 16/24/32-bit and mono matched at 48 kHz. 16-bit stereo matched through 288 kHz. 336 and 384 kHz were rejected by the driver |
| `PERIPHERAL.MEM.BURST` / `HOLD` / `DMA` | PASS / MEASURED on `.88`, two runs each, same boot, evidence `docs/evidence/2026-12-04-gate5-memory-dma-88`. Synthetic int8 IQ. Internal 64 KiB memcpy held about 374 MB/s for 3 s. Large PSRAM copies held about 9.4 MB/s. AHB-GDMA internal 16 KiB held about 47.8 MB/s. Not CAP16 and not RF |
| `PERIPHERAL.MEM.STREAM` | FAIL / MEASURED for 32 MB/s on `.88`, two runs, same boot, evidence `docs/evidence/2026-12-04-gate6-psram-stream-88`. Direct AHB-GDMA RAM to PSRAM. Full check held 11.77 MB/s. Transport check held 18.10 MB/s. Mismatch 0. Not CAP16 and not RF |
| `RF.CSI.5` / `RF.CSI.10` | PASS / MEASURED on `.88`, two runs each, same boot, evidence `docs/evidence/2026-12-04-gate-rf-wifi-csi-88`. Associated channel 11. CSI copied to PSRAM with no drop and no checksum miss. 128-byte callbacks. Not CAP16 and not IQ |
| `RF.MATRIX` | PARTIAL. Four states were read back (channel 11/HT40, 11/HT20, 1, 6). Off the association, CSI callbacks were 0. Nineteen register bytes were read and not written. Eight stayed put. Eleven changed with the loss of association, not with channel number alone. The matrix HTTP body did not arrive; the snapshot was read afterwards |
| `RF.ROUTE` | PASS / MEASURED on `.88`, two windows, evidence `docs/evidence/2026-12-04-gate-rf-observability-88`. GPIO4 read a driven low and a driven high. Six matrix indices were sampled and the pin was released. A pad level is not a PHY sample |
| `RF.SNAP` | PASS / MEASURED on `.88`, evidence `docs/evidence/2026-12-04-gate-rf-channel-sweep-88`. Image `0.11.0` read channel 11 twice. Image `0.12.0` then swept channels 1–11 while associated to a SoftAP on `.89`, HT20, with traffic. Five of 28 register bytes followed the channel. The digital BBPLL bytes stayed put. Channel 12 was rejected |
| RF register decode | PARTIAL. Evidence `docs/evidence/2026-12-04-gate-rf-register-decode-88`. The 24-bit packing of `0x63:03/04/05` matches the truncating expression 11/11. That role is INFERENCE. `0x62:01` and `0x62:05` are a monotonic ramp and are not that word. At nominal 2412 MHz `.88` read 227 and the A-2026-139 `.89` snapshot read 220. No register write. `.89` not opened for this decode |
| `CSIH` / path | MEASURED on `.88`, evidence `docs/evidence/2026-12-04-gate-rf-adc-phy-path-88`. Image `0.13.0` / `fbb3afaddb96`. Beacon-only CSI callbacks were 0. Unicast UDP from `.89` produced the callbacks. Signed CSI sums were not repeatable. Raw PHY ADC and raw I/Q are NOT_AVAILABLE. ADC parameters UNKNOWN. No register write |
| `PEEK` / dump addresses | MEASURED idle reads on `.88`, evidence `docs/evidence/2026-12-04-gate-rf-adc-capture-88`. Image `0.14.0` / `b67f93c20cf3`. While associated on channel 11, `0x60033d5c`, `0x60033d90`, and `0x600c101c` read 0. Four words at `0x3fcd0000` were not a dump. Capture writes were NOT_EXECUTED. `.89` was not opened |
| Gate 12 `CAP1` / 256-word dump | EXECUTED on `.88`, three runs, Bericht `docs/evidence/2026-12-05-gate12-rf-adc-capture-88`, raw record `docs/evidence/2026-12-04-gate-rf-adc-capture-run-88`. Image `0.15.1` / `4af062ae0a0e`. Done word `80040100`, marker left 0, rollback of the three control words. Captures A and C are one repeated word. Capture B has 230 distinct words. ADC sample stream NOT_PROVEN. Rates, channels 1 and 6, and RF on/off NOT_TESTED. `.89` was not opened |
| Gate 13 sample format | NOT_RUN. Bericht `docs/evidence/2026-12-05-gate13-rf-adc-validation-88`. Gate 12 did not deliver a reproducible sample buffer, so packing, rate, FFT, and RF sensitivity were not measured. No new image. No new audit |
| Gate 14 VCO control | Read-only on `.88`, evidence `docs/evidence/2026-12-05-gate14-vco-control-88`. Two `RF.SNAP` reads on associated channel 11, HT40, image `0.14.0` / `b67f93c20cf3`. The five bytes match the channel-11 image. No register write. Channels 1 and 6 were not switched. `.89` was not opened. No new audit |
| Gate 14 AGC forensics | Read-only on `.88`, evidence `docs/evidence/2026-12-05-gate14-agc-forensics-88`. Six `RF.SNAP` and three `CSIH` windows, channel 11 held, image `0.14.0` / `b67f93c20cf3`. The 28 register bytes matched. RSSI stayed −40. Signed CSI sums did not. No transmit-power step. No register write. `.89` was not opened. No new audit |
| Gate 15 RX-gain force | MEASURED on `.88`, evidence `docs/evidence/2026-12-05-gate15-rx-gain-control-88`. Image `0.16.0` / `9513a0252f9f`, channel 11 held. `phy_force_rx_gain(0, 0)` changed bits 31:24 of `0x6001c02c` from `0x36` to `0x00` and the byte held. RSSI stayed near −40. `phy_get_rx_gain(0)` stayed 82. CSI sums did not form a step. `phy_force_rx_gain(1, 0)` returned no sample. AGC disable and CAP16 were not run. Blocks `0x62`, `0x63`, `0x65`, and `0x67` were only read. `.89` was not opened |
| Gate 15A force bit | PARTIAL on `.88`, evidence `docs/evidence/2026-12-05-gate15a-rx-gain-force-88`. Images `0.17.0` / `64d0df3c0c65` and `0.17.1` / `1a6da86b02ac`, channel 11 held, serial only. `phy_force_rx_gain(1, 0)` set bit 23 (`0x00c052ed`) on the immediate read, four times. The 1 did not remain. One `(0, 0)` issued while the bit was still 1 cleared it. `phy_force_rx_gain(0, 54)` held `0x364052ed` on `0.17.1` and did not on `0.17.0`. Settled regi2c bytes matched the baseline. AGC off, CAP16, and gates 15B–15D were not run. `.89` was not opened |
| Gate 16A RX filter | Code reading only, evidence `docs/evidence/2026-12-05-gate16-rx-filter-88`. `phy_rx_band_set` writes `0x67` host 0 addresses 4 and 5. A nonzero first argument still does that, after another call. No archive in this package calls the function. Addresses 6 and 7 are not in it. `phy_chan_filt_set` is a different MMIO path, called from CSI config. No board write. Gates 16B, 16C, and 17 were not run |
| RX-gain word writers | Desk only, evidence `docs/evidence/2026-12-05-rx-gain-word-writers`. No board. `rom_rx_gain_force` writes bits 31:24 and bit 23. The full-word restore is `rom_phy_dig_reg_backup` from `esp_phy_enable`. The other ROM stores end at high byte `0x3e`, `0x32`, or `0x46`. The 40 ms call was not traced. Gates 15B and 15C were not started |
| Gate 15A-2 power save | MEASURED on `.88`, evidence `docs/evidence/2026-12-05-rx-gain-power-save`. Image `0.17.2` / `d2de20f01c71`, channel 11 held, serial only. Under `WIFI_PS_MIN_MODEM` the full word `0x364052ed` returned by 20 ms and by 10 ms. Under `WIFI_PS_NONE` `0x00c052ed` was still present at 200 ms, twice. The correlation is strong. `esp_phy_enable` was not traced. AGC and CAP16 were not run. `.89` was not opened |
| Gate 15A-3 long hold | MEASURED on `.88`, evidence `docs/evidence/2026-12-05-rx-gain-power-save-long`. Image `0.17.3` / `3c5fc48ab58f`, channel 11 held, serial only. Under `WIFI_PS_NONE` one `phy_force_rx_gain(1, 0)` left `0x00c052ed` at every read through 2.000001 s. The 5 ms peek stored no change. The commanded restore wrote `0x364052ed` and the driver mode returned to minimum modem. Field meanings stay unknown. `esp_phy_enable` was not traced. AGC and CAP16 were not run. `.89` was not opened |
| Gate 15B AGC read-only | MEASURED on `.88`, two runs, evidence `docs/evidence/2026-12-05-gate15b-agc-readonly-88`. Image `0.17.4` / `67a8aa4d14b4`, channel 11 held. Under `WIFI_PS_NONE`, `0x00c052ed` and then `0x364052ed` each held for 2 s. `0x6001c01c`, `0x6001c034`, `0x6001c080`, and `phy_get_rx_gain(0)` stayed `0xce200ebf`, `0x900187a4`, `0x4019d408`, and 82. One later sample under restored minimum modem sleep read `0x324052ed` and the next sample was `0x364052ed`. The AGC functions were not called. CSI and CAP16 were not run. `.89` was not opened |
| Zigbee event capture | MEASURED on `.88` with esp-iq `0.3.4`, evidence `docs/evidence/2026-12-05-zigbee-event-capture-88`. SLZB-06 NIB channel 11, PAN 5706. CAP16 at the 2405 label, 16 MS/s, 1023.75 µs. Two of 20 flood snapshots had a lobe near −7.3 MHz. Eleven idle snapshots did not. Stock POWER and the ±2 MHz BAND window did not select it. No sensor report and no frame decode. `.89` was not opened |
| Zigbee PEAK characterization | PARTIAL on `.88` with esp-iq `0.3.4`, evidence `docs/evidence/2026-12-05-zigbee-peak-characterization-88`. Same path, 100 flood and 20 idle windows. The −8…−6 MHz lobe is 3/100 versus 0/20. Half-power width stays near 1.1 MHz. The peak is not a stable −7.3 MHz. PEAK `min_rms` 15 is TPR 0.15 and FPR 0.05. Symbol-0 chip correlation does not beat a wrong code. No 802.15.4 PHY feature. `.89` was not opened |
| BLE CAP16 reference | NOT_EXECUTED. Evidence `docs/evidence/2026-12-05-ble-event-capture-88`. CSR8510 A10 is on USB `0a12:0001` as `hci1`. This host cannot open an HCI socket (`EAFNOSUPPORT`), and the usbfs node is absent. No advertising and no CAP16. `.89` was not opened |
| RX frequency chain | PARTIAL on `.88` with esp-iq `0.3.4`, evidence `docs/evidence/2026-12-05-rx-frequency-calibration-88`. No external hertz reference. `PLLPROBE product` read `306666` for labels 2405, 2410, and 2412, `301111` for 2400, and the old formula words for 2417 and 2422. CAP16 argmax is not a fixed −7.3 MHz. Two repeated bins move by 5 MHz when those labels do. The earlier lobe did not recur in 19 windows at label 2405. Absolute LO remains unknown. `.89` was not opened |
| FritzBox RF correlation | PARTIAL on `.88` with esp-iq `0.3.4`, evidence `docs/evidence/2026-12-05-wlan-rf-frequency-correlation-88`. FritzBox left on channel 11, BSSID `5C:49:79:D1:8E:A6`, auto-selection left on. Eighty CAP16 windows. Grid labels that returned a word match the old formula, including 2467 and 2472. The CAP16 peak does not follow 2462 MHz minus the label. −7.3 MHz is not a constant offset. Absolute LO remains unknown. `.89` was not opened |
| Off-grid RX offset | PARTIAL on `.88` with esp-iq `0.3.4`, evidence `docs/evidence/2026-12-05-rf-offset-rx-88`. `PLLPROBE offset` writes `303bbb`, `302aaa`, and `301111` for labels 2407, 2405, and 2402, from the 2412 word `306666`. A narrow CAP16 line stays within one bin of −5 MHz at 16, 40, and 80 MS/s, and sits within one bin of −2 MHz at label 2402. The line is not ±Fs/4 or ±Fs/2. Absolute LO remains unknown. `.89` was not opened. The boards are a few centimetres apart, which is not a conducted attenuator, so no transmit was run |
| OTA NCO to CAP16 | PASS on `.89` TX and `.88` RX, evidence `docs/evidence/2026-12-05-ota-tx-rx-88-89`. Short IQ tones at 1, 2, and 3 MHz, channel-1 label, WLAN left on channel 11 and Zigbee left on channel 11. The CAP16 peak steps by about +1 MHz with the tone and is absent in the OFF windows. Absolute TX frequency and power remain unknown. `.89` was restored to esp-iq `0.3.8` |
| OTA IQ constellations | PASS on `.89` TX and `.88` RX, evidence `docs/evidence/2026-12-05-ota-iq-mod-88-89`. Rectangular BPSK, QPSK, 8-PSK, and 16-QAM at 100 kSym/s on the 1 MHz IQ tone. Two, four, eight, and sixteen clusters in the CAP16 windows. Absolute TX frequency and power remain unknown. `.89` was restored to esp-iq `0.3.8` |
| OTA IQ PHY limits | Characterized on `.89` TX and `.88` RX, evidence `docs/evidence/2026-12-05-ota-iq-phy-88-89`. QPSK decides from 50 kSym/s through 1 MSym/s. The full OFF/ON rule holds through 500 kSym/s. 16-QAM does not repeat the A-2026-166 error rate. Absolute TX frequency and power remain unknown. `.89` was restored to esp-iq `0.3.8` |
| RX detection threshold | Measured on `.89` TX and `.88` RX, evidence `docs/evidence/2026-12-05-rx-detection-threshold-88-89`. Stock POWER detects every ON window and 62 of 400 OFF windows. The CAP16 level is not monotone in TX IQ amplitude. No single relative threshold. Absolute power remains unknown. `.89` was restored to esp-iq `0.3.8` |
| Real-RF PHY fingerprint | Measured on `.88` only, evidence `docs/evidence/2026-12-05-real-rf-phy-fingerprint-88`. Two narrow lines repeat: a loud two-sided line near ±450 kHz at labels 2400–2410, and a quiet one-sided line at +1.257 MHz on label 2462. No window has a wide 10 dB lobe. Neither line is a proved WLAN, Zigbee, or Bluetooth PHY. `.89` was not opened |
| 802.15.4 PHY TX | PARTIAL on `.89` TX and `.88` RX, evidence `docs/evidence/2026-12-06-802154-phy-tx-slzb06`. The digital ACK sequence is deterministic and unclipped. CAP16 shows a repeatable line a few kilohertz wide near +436 kHz, not a 2 Mchip/s lobe. The SLZB-06 returned no MAC frame. Absolute frequency and power remain unknown. `.89` was restored to esp-iq `0.3.8` |
| 802.15.4 PHY debug | PARTIAL, evidence `docs/evidence/2026-12-06-802154-phy-debug`. The ACK matches an independent chip table and the published FCS example. The IQ path keeps the complex sequence. At RX label 2425 the same transmission sits at +5 MHz, not at baseband. The SLZB-06 was not asked to listen. `.89` was restored to esp-iq `0.3.8` |
| Trigger / pretrigger desk | Desk only, evidence `docs/evidence/2026-12-05-trigger-pretrigger-forensics`. Host POWER, IQ, BAND, PEAK, and the Phase 2f Sentinel run on captured CAP16 windows or on a loop of snapshots. Pre/post marks are indices inside that window. No continuous IQ ring and no freeze-on-trigger were found in the product adapter. No new audit |
| RF TX, PLL writes, BLE on-air, Zigbee tests | not implemented |
| Negative tests | host cases, plus device `NO.SUCH` → UNKNOWN |
| New audit in technology-audit | A-2026-171 from the 802.15.4 PHY differential debug. A-2026-170 from the 802.15.4 PHY TX ground truth. A-2026-169 from the real-RF fingerprint. A-2026-168 from the relative RX detection sweep. A-2026-167 from the OTA IQ PHY limits. A-2026-166 from the OTA IQ constellations. A-2026-165 from the OTA NCO tone into CAP16. A-2026-164 from the off-grid offset CAP16 run. A-2026-163 from the FritzBox channel-11 CAP16 sweep. A-2026-162 from the relative RX-label sweep. A-2026-161 from the 100-window lobe count. A-2026-157 from the power-save comparison of the RX-gain word. A-2026-156 from the desk reading of the stores of `0x6001c02c`. A-2026-155 from the force-bit run and the filter-code reading. A-2026-154 from the RX-gain force run. A-2026-153 from the closed PHY call arguments. A-2026-152 from the 256-word dump run. A-2026-151 from the idle dump-address reads. A-2026-150 from the CSI-versus-ADC path. A-2026-149 from the 11/11 word check and the cap comparison. A-2026-148 from the register decode. A-2026-147 from the SoftAP channel sweep. A-2026-146 from the channel-11 hold. A-2026-145 from the RF observability gate. A-2026-144 from the RF CSI gate. A-2026-143 from Gate 6. A-2026-142 from Gate 5. A-2026-141 from Gate 4. A-2026-140 from Gate 3. None from Gate 0, Gate 1, or Gate 2 |
| `.88` after the channel sweep | iq `0.3.4`, `sketchUsed` 1286064, `iqEnabled` true, `sysState` ready, iq phase `5-remote-iqtx`, Wi-Fi connected |
| `.89` after the channel sweep | iq `0.3.8`, `sketchUsed` 1294304, name `HuProbe`, `iqEnabled` true, `sysState` ready, iq phase `5-remote-iqtx`, Wi-Fi connected |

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

## Gate 2

| Check | State |
|-------|--------|
| Same IDF v5.5.5, no upgrade | `i2s_channel` RX, IRAM `on_recv`. No new peripheral driver called |
| Host engine tests | passed, 2026-12-04 (`scripts/test-engine.sh`) |
| `arduino-cli` esp32s3 build | passed. Binary not committed. SHA-256 `854d65beb29e26f308872463ca1889d6b416bd67424b1ce226bf50fd88aa4a64` |
| HTTP `SYSTEM.INFO` and `PERIPHERAL.I2S.RX` on `.88` | done, image `2a7addaa3ff2`, then iq `0.3.4` restored |
| DMA | `on_recv` count equals bytes read on every step. Gate 1 did not show this |
| Rates actually run | 16-bit stereo at 48, 96, and 192 kHz, then 24-bit, 32-bit, and 16-bit mono at 48 kHz. Both runs. Not a hardware maximum |
| Data integrity / external loopback | NOT_TESTED. Buffers were zero. No pin was driven |
| GPTimer, RMT, PCNT, async memcpy, GPIO matrix | GPTimer already ran in Gate 0. The others are headers only. No pin was connected |
| CAP16, IQ, RF, PLL, BLE, Wi-Fi capability | not tested and not claimed from this run |

## Gate 3

| Check | State |
|-------|--------|
| Same IDF v5.5.5, no upgrade | `i2s_channel` full duplex. No GPTimer, RMT, PCNT, or CAP16 call |
| Host engine tests | passed, 2026-12-04 (`scripts/test-engine.sh`) |
| `arduino-cli` esp32s3 build | passed. Binary not committed. SHA-256 `f2eceaf560f6120a09ad3ebb7d841cb3595867d4ce1ea673364ea92b0932cdd5` |
| HTTP `SYSTEM.INFO` and `PERIPHERAL.I2S.LOOPBACK` on `.88` | done, image `bbc4849a7233`, then iq `0.3.4` restored |
| Path | dout and din both GPIO4. BCLK and WS not pinned. No external wire |
| Pattern | slot 0 is a frame counter, slot 1 is `0000/FFFF/AAAA/5555`. Both runs, mismatch 0 |
| Rates actually run | 8, 16, and 48 kHz. Both runs. Not a hardware maximum |
| External two-pin wire | NOT_TESTED. No jumper was installed |
| CAP16, IQ, RF, PLL, BLE, Zigbee | not tested and not claimed from this run |

## Gate 4

| Check | State |
|-------|--------|
| Same IDF v5.5.5, no upgrade | same GPIO4 duplex path. No GPTimer, RMT, PCNT, or CAP16 call |
| Host engine tests | passed, 2026-12-04 (`scripts/test-engine.sh`) |
| `arduino-cli` esp32s3 build | passed. Binary not committed. SHA-256 `104a63596ee74ae74e3f9dd1b62aa2b58dbd3bff32aadb420012f6ab7f607087` |
| HTTP width and rate on `.88` | two runs each, image `b81156ea1fa8`, same boot, then iq `0.3.4` restored |
| Reference 16-bit stereo 48 kHz | matched at the start of each command and again after the width variants |
| Widths | 24-bit and 32-bit stereo matched. Mono left matched. `bclk_hz` for mono stayed 1536000 |
| Rate ladder | 96, 192, and 288 kHz matched. 336 and 384 kHz returned `ESP_ERR_INVALID_ARG` before any sample |
| Highest tested match | 288 kHz. Not a hardware maximum. 289–335 kHz and everything above 384 kHz were not run |
| CAP16, IQ, RF, PLL, BLE, Zigbee | not tested and not claimed from this run |

## Gate 5

| Check | State |
|-------|--------|
| Same IDF v5.5.5, no upgrade | AHB-GDMA `esp_async_memcpy` only. No CAP16, RF, PLL, BLE, Zigbee, or further I2S |
| Host engine tests | passed, 2026-12-04 (`scripts/test-engine.sh`) |
| `arduino-cli` esp32s3 build | passed. Binary not committed. SHA-256 `c56a8b3747e67c1cf59c58dbd768a755fc72e2b03e33c8231fc2316c200e3ab1` |
| HTTP burst, hold, and DMA on `.88` | two runs each, image `78555a291280`, same boot, then iq `0.3.4` restored |
| Pattern | int8 I and `~I`, 8-byte sequence header. Start, end, and the last buffer checked. Mismatch 0 where a copy ran |
| Internal RAM memcpy | 64 KiB held 374.10 and 374.06 MB/s for 3.000 s |
| PSRAM memcpy | 64 KiB and 256 KiB held about 9.4 MB/s for 3 s. 16 KiB stayed near 98 MB/s on every path, including PSRAM |
| AHB-GDMA | internal 16 KiB held 47.87 and 47.83 MB/s for 3 s. PSRAM-to-PSRAM 16 KiB held 9.23 and 9.22 MB/s. Direct PSRAM buffers, not a bounce copy |
| 256 KiB internal | NOT_TESTED. The two buffers were not allocated |
| TCP and CPU percent | NOT_TESTED. Core 1 was recorded. No socket was opened |
| CAP16, IQ, RF | not claimed from these byte rates |

## Gate 6

| Check | State |
|-------|--------|
| Same IDF v5.5.5, no upgrade | AHB-GDMA direct to PSRAM. No bounce buffer. No CAP16, RF, PLL, BLE, Zigbee, I2S, or TCP |
| HTTP stream on `.88` | two runs, image `30cdfa6e08fc`, same boot, then iq `0.3.4` restored |
| 32 MB/s for 5 s | FAIL. Full check 11.77 MB/s. Transport check 18.10 MB/s. Both clean |
| 80 MB/s and 160 MB/s | FAIL. The stream did not reach 12 MB/s on the full-check ladder |
| Block sizes | 4, 16, 32, and 64 KiB. Two PSRAM destinations, 8192 to 131072 bytes |
| Mismatches, drops, DMA errors, timeouts | 0 |
| 128 KiB pair | not run |
| CAP16, IQ, RF | not claimed from these byte rates |

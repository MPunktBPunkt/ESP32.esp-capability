# Changelog

## 0.17.4

Serial `RGAIN AGCR` sets `WIFI_PS_NONE`, requires the known baseline `0x364052ed` and the known BSSID on channel 11, then calls `phy_force_rx_gain(1, 0)` once and `phy_force_rx_gain(0, 54)` once. Between those calls it only reads `0x6001c02c`, `0x6001c01c`, `0x6001c034`, `0x6001c080`, `phy_get_rx_gain(0)`, and the station RSSI. It does not call the AGC enable or disable functions, does not arm CSI, and does not capture. When both windows hold, it restores the previous power-save mode and reads the same words again without another force. The measured image `67a8aa4d14b4` omitted one quote after the second state-B word. The values in that reply are intact. The quote is closed in the source after the measurement and was not flashed.

## 0.17.3

Serial `RGAIN PSL` sets `WIFI_PS_NONE`, calls `phy_force_rx_gain(1, 0)` once, and reads only `0x6001c02c` through 2 s. A word change between the scheduled reads is stored, then sampled for 30 ms. The saved baseline fields are written back with the same function, and the previous power-save mode is restored. No AGC call, no capture, and no regi2c store.

On `.88`, that window held `0x00c052ed` through 2.000001 s. No second writer was observed. The commanded restore returned `0x364052ed`. `.88` was then flashed back to esp-iq `0.3.4`.

## 0.17.2

Serial `RGAIN PSQ` reads the driver power-save mode, `WiFi.getSleep()`, `0x6001c02c`, and the 28 register bytes. `PSM` sets `WIFI_PS_MIN_MODEM` and `PSN` sets `WIFI_PS_NONE`. Each waits one second, then calls `phy_force_rx_gain(1, 0)` and reads the word at 0, 1, 2, 5, 10, 20, 40, 60, 100, 150, and 200 ms. The recorded times are the timer values, not the requested marks. `phy_force_rx_gain(0, 0)` runs only when bit 23 is still 1 after that window, and that second window is also timed. `PSW` repeats the window without setting the mode. `PSR` writes the mode saved before the first change. The command does not call the AGC functions, `set_channel`, or a regi2c store.

- Image `d2de20f01c71` ran on `.88`, associated on channel 11. Under `WIFI_PS_MIN_MODEM`, `phy_force_rx_gain(1, 0)` set `0x00c052ed` and the whole pre-test word `0x364052ed` was back by 20 ms and by 10 ms. Under `WIFI_PS_NONE` the same forced word was still present at 200 ms, twice. `phy_force_rx_gain(0, 0)` then left `0x004052ed`, and that word held for 200 ms. AGC and CAP16 were not run. `.89` was not opened. `.88` was restored to ESP32.esp-iq `0.3.4`. See `docs/evidence/2026-12-05-rx-gain-power-save`.

## 0.17.1

Serial `RGAIN EDGE` calls `phy_force_rx_gain(0, 0)`, then `(1, 0)`, then `(0, 0)` again, and reads `0x6001c02c` between those calls. It then writes the pair saved before the first change and reads that word immediately and again after 20 ms, 50 ms, and 200 ms. No other gain value is used.

- Desk reading of the same image, no board: `rom_rx_gain_force` is the field writer. `rom_phy_dig_reg_backup`, called from `esp_phy_enable` after a PHY power-down save, is the only linked full-word restore outside this firmware. The 20–60 ms call was not traced. AGC and CAP16 stay stopped. See `docs/evidence/2026-12-05-rx-gain-word-writers`.

- Image `1a6da86b02ac` ran on `.88`, associated on channel 11. `phy_force_rx_gain(1, 0)` set bit 23 of `0x6001c02c` on the immediate read (`0x00c052ed`). The bit did not stay 1. One delay read the pre-test word `0x364052ed` again while the command was only reading. `phy_force_rx_gain(0, 0)`, issued while the bit was still 1, cleared it on the next read. `phy_force_rx_gain(0, 54)` then held `0x364052ed` through 200 ms and a later window. The 28 regi2c bytes matched the baseline after that restore. AGC disable and CAP16 were not run. `.89` was not opened. `.88` was restored to ESP32.esp-iq `0.3.4`. See `docs/evidence/2026-12-05-gate15a-rx-gain-force-88`.

## 0.17.0

Serial `RGAIN STEP` accepts only `(0,0)` and `(1,0)`. It calls `phy_force_rx_gain` and reads `0x6001c02c` immediately and three more times before any restore. `RGAIN PEEK` reads that word four times and does not call the force function. `AGCOFF` records three snapshots of the AGC words before it restores them if the association drops. The command does not call `esp_wifi_set_channel` and does not write regi2c blocks `0x62`, `0x63`, `0x65`, or `0x67`. CAP16 is not started.

- Image `64d0df3c0c65` ran the same station. Two `phy_force_rx_gain(1, 0)` calls set bit 23 immediately. It read 0 again by 60 ms and by 40 ms, with the index left at 0. `RGAIN RESTORE` of the saved pair still read `0x004052ed` after 200 ms. The association stayed up. See the same Gate 15A record.

## 0.16.0

Serial `RGAIN` and `GET /api/capability/rgain` read `phy_get_rx_gain(0)`, the word at `0x6001c02c`, the three AGC words, a 2 s CSI window, and the 28 known register bytes. `FORCE` accepts only `(0,0)` and `(1,0)`. `RESTORE` writes those two fields back to the values saved before the first change and, if this command disabled it, calls `ram_enable_wifi_agc`. The command does not call `esp_wifi_set_channel` and does not write regi2c blocks `0x62`, `0x63`, `0x65`, or `0x67`. CAP16 is not started.

- Image `9513a0252f9f` ran on `.88`, associated on channel 11. Three windows read `0x6001c02c` as `0x364052ed`. `phy_force_rx_gain(0, 0)` left `0x004052ed` through three more windows. RSSI stayed near −40, `phy_get_rx_gain(0)` stayed 82, and the 28 register bytes did not move. `phy_force_rx_gain(1, 0)` did not return a sample; the host lost the route. Serial restore wrote the saved byte back and read `0x364052ed`. AGC disable and CAP16 were not run. `.89` was not opened. `.88` was restored to ESP32.esp-iq `0.3.4`. See `docs/evidence/2026-12-05-gate15-rx-gain-control-88`.

## 0.15.1

The 256-word dump command keeps the product pointer `0x3fcd0000`. The heap guard starts at `0x3fcc0000` and ends at `0x3fce0000`. The esp-iq guard start `0x3fcb0000` overlaps this image's static DRAM, which reaches `0x3fcb9d08`, and that overlap aborts at boot. Image `0.15.0` did not reach the command.

- Image `4af062ae0a0e` ran three dumps on `.88` while associated on channel 11. The done word was `80040100`. Every marker was replaced and the three control words read back as 0. Captures A and C are one repeated word. Capture B has 230 distinct words. That is not an RF ADC sample stream. `.89` was not opened. `.88` was restored to ESP32.esp-iq `0.3.4`. Raw record `docs/evidence/2026-12-04-gate-rf-adc-capture-run-88`. Bericht `docs/evidence/2026-12-05-gate12-rf-adc-capture-88`.
- Gate 13 was not run. The three buffers are not one texture, so packing, rate, FFT, and RF sensitivity were not measured. Bericht `docs/evidence/2026-12-05-gate13-rf-adc-validation-88`.

## 0.15.0

Serial `CAP1` runs the existing esp-iq capture once: `prepare_rx` path 0, then `dump_once` of 256 words at rate code 0. 256 is the smallest count that function accepts. The lane register is written back to the value read before the cycle. No other dump length, rate, or register sequence is implemented.

## 0.14.0

Serial `PEEK` reads `0x60033d5c`, `0x60033d90`, `0x600c101c`, four words at `0x3fcd0000`, and the five known channel bytes. It does not write those addresses.

- Image `b67f93c20cf3` read those addresses on `.88` while associated on channel 11. The three control words were 0. The four SRAM words were not a dump marker. The capture sequence was not run. `.89` was not opened. `.88` was restored to ESP32.esp-iq `0.3.4`. See `docs/evidence/2026-12-04-gate-rf-adc-capture-88`.

## 0.13.0

Serial `CSIH` prints one summary of a CSI window: callback counts, payload length, RSSI, signed-byte totals, and the nine known register bytes. It does not write a register and it does not transmit. Serial `BCAST` on the SoftAP sends ordinary UDP datagrams to the associated station so the station can compare idle and data reception.

- Image `fbb3afaddb96` ran that comparison. Beacon-only windows produced no CSI callbacks. Forty unicast datagrams produced the callbacks. The signed CSI sums were not repeatable. No public RX ADC buffer was found. Both boards were restored, `.88` to ESP32.esp-iq `0.3.4` and `.89` to `0.3.8`. See `docs/evidence/2026-12-04-gate-rf-adc-phy-path-88`.

## 0.12.0

Serial `AP`, `APCH`, `JOIN`, and `WIFI` run a private SoftAP sweep. The Wi-Fi configuration for that sweep is stored in RAM. The saved access-point credentials in NVS are not replaced. `APCH` uses the public channel call on the SoftAP.

- Image `8865666ebba0` ran that sweep with `.89` as the SoftAP and `.88` as the station. Channels 1, 6, and 11 were measured twice while the station stayed associated at HT20, and channels 2–5 and 7–10 once. Five register bytes followed the channel. The digital BBPLL bytes did not. Channel 12 was rejected. Both boards were restored, `.88` to ESP32.esp-iq `0.3.4` and `.89` to `0.3.8`. See `docs/evidence/2026-12-04-gate-rf-channel-sweep-88`.
- A desk decode of those five bytes is `docs/evidence/2026-12-04-gate-rf-register-decode-88`. No new image and no register write. `.89` was not opened for that decode.

## 0.11.0

`RF.SNAP` reads the associated station and the known register bytes. It does not call `esp_wifi_set_channel` or `esp_wifi_set_bandwidth`. During the CSI window it sends HTTP requests to the STA gateway so the capture is not only background beacons.

- Image `59bf7b7e9bfa` took two associated snapshots on channel 11. All 28 register bytes matched. Channels 1 and 6 were not measured: moving the station channel drops the association, and the access point's automatic channel setting was left as found. The board was restored to ESP32.esp-iq `0.3.4`. See `docs/evidence/2026-12-04-gate-rf-channel-sweep-88`.

## 0.10.0

Sample named GPIO-matrix indices on GPIO4 and release the pin. No RF register is written. A pad level is not an identified baseband sample.

- `RF.ROUTE` checks that GPIO4 can read a driven low and a driven high, then samples `GPIO_WLAN_ACTIVE`, `BB_DIAG0`, `CH_IDX`, `RX_WINDOW`, `RX_STATUS`, and `NBT_BLE`.
- The CSI commands from 0.9.0 stay available for a second-boot read of the same station.
- Image `8314f937b880` ran two associated CSI holds and two GPIO samples on `.88`. The nineteen register bytes matched the associated image from A-2026-144. The board was restored to ESP32.esp-iq `0.3.4`. See `docs/evidence/2026-12-04-gate-rf-observability-88`.

## 0.9.0

Read-only Wi-Fi CSI capture into PSRAM, plus a public-config and register snapshot. No transmit, no scan, and no register write.

- `RF.CSI.5` and `RF.CSI.10` copy CSI callbacks through a small internal ring into PSRAM on the associated AP.
- `RF.MATRIX` records the home channel, one bandwidth attempt, and two other 2.4 GHz channels, then restores the original channel and bandwidth.
- Register bytes are raw. A value that follows the channel is a correlation, not a claim about what the register does.
- Block `0x66` is the digital BBPLL named by the ESP-IDF header. It is not a 2.4 GHz LO measurement.
- The full snapshot is `GET /api/capability/rf`.
- Image `965595c5db48` ran `RF.CSI.5` and `RF.CSI.10` twice on `.88`, then `RF.MATRIX`. The timed holds stored every CSI callback. The board was restored to ESP32.esp-iq `0.3.4`. See `docs/evidence/2026-12-04-gate-rf-wifi-csi-88`.

## 0.8.0

Sustained synthetic int8 IQ stream from internal RAM to PSRAM by AHB-GDMA. Not a CAP16 capture and not an RF result.

- `PERIPHERAL.MEM.STREAM` uses two internal buffers and two PSRAM buffers. DMA writes one PSRAM buffer while the previous block is checked.
- A short back-to-back series is separate from the 5 s stream. The 5 s stream does not sleep between blocks.
- 32 MB/s is a pass only when the delivered bytes, the block interval, and the IQ check all hold for those 5 s.
- The DMA destination is the PSRAM buffer. There is no internal bounce buffer.
- Image `30cdfa6e08fc` ran `PERIPHERAL.MEM.STREAM` twice on `.88`. The board was restored to ESP32.esp-iq `0.3.4`. See `docs/evidence/2026-12-04-gate6-psram-stream-88`.

## 0.7.0

Synthetic int8 IQ copies through RAM and PSRAM. Not an IQ capture and not an RF result.

- `PERIPHERAL.MEM.BURST` copies about 50 ms per block size on internal RAM and PSRAM, both directions.
- `PERIPHERAL.MEM.HOLD` keeps a copy running for about 3 s. The loop yields so the network task can run.
- `PERIPHERAL.MEM.DMA` uses AHB-GDMA `esp_async_memcpy`. A call the driver rejects is not repeated through a CPU copy.
- Each block carries a sequence header. The check covers the start, the end, and the whole last buffer.
- TCP is not part of these commands.
- Image `78555a291280` ran burst, hold, and DMA twice on `.88`. The board was restored to ESP32.esp-iq `0.3.4`. See `docs/evidence/2026-12-04-gate5-memory-dma-88`.

## 0.6.0

Width, slot, and rate characterization of the GPIO4 I2S pad. Not an IQ or RF result.

- `PERIPHERAL.I2S.WIDTH` repeats the 16-bit stereo 48 kHz reference, then 24-bit, 32-bit, and 16-bit mono left, then the reference again. A failed reference stops the command.
- `PERIPHERAL.I2S.RATE` repeats that reference, then 96 kHz and up. The first rejected or mismatched rate stops the ladder. One probe is placed between the last match and that rate.
- A driver reject is `z=r`. It is not recorded as a mismatched pattern.
- Image `b81156ea1fa8` ran both commands twice on `.88`. The board was restored to ESP32.esp-iq `0.3.4`. See `docs/evidence/2026-12-04-gate4-i2s-characterization-88`.

## 0.5.0

I2S pad loopback with a known stereo pattern. Not an IQ or RF result.

- `PERIPHERAL.I2S.LOOPBACK` puts I2S0 dout and din on GPIO4. BCLK and WS stay off the header. There is no external wire.
- Slot 0 is a frame counter. Slot 1 cycles `0000`, `FFFF`, `AAAA`, `5555`. A step passes only when that pattern matches, `on_recv` counted events, and the slots are not swapped.
- The ladder is 8 kHz, then 16 kHz, then 48 kHz. It stops on the first failed compare. 48 kHz is not a hardware maximum.
- Image `bbc4849a7233` ran `SYSTEM.INFO` and `PERIPHERAL.I2S.LOOPBACK` twice on `.88`. The board was restored to ESP32.esp-iq `0.3.4`. See `docs/evidence/2026-12-04-gate3-i2s-loopback-88`.

## 0.4.0

Pin-free I2S RX with an IRAM `on_recv` count. Not an IQ or RF result.

- `PERIPHERAL.I2S.RX` uses the same `i2s_channel` driver on I2S0. GPIOs stay unused. There is no external wire, so loopback and integrity stay `NOT_TESTED`.
- The 16-bit stereo ladder is 48 kHz, then 96 kHz, then 192 kHz. It stops when a step is not paced or `on_recv` stays silent. 24-bit, 32-bit, and 16-bit mono run at 48 kHz only after the first step is stable.
- `meas_Bps` is `bytes_read` over the read duration. `dma_ev` is the `on_recv` count. A paced read with that count at 0 is not a DMA result.
- Gate 1 left `dma_sent` at 0 because this core builds with `CONFIG_I2S_ISR_IRAM_SAFE` and a callback in flash reboots the chip. The RX callback is in IRAM and only increments DRAM counters.
- Image `2a7addaa3ff2` ran `SYSTEM.INFO` and `PERIPHERAL.I2S.RX` twice on `.88`. The board was restored to ESP32.esp-iq `0.3.4`. See `docs/evidence/2026-12-04-gate2-i2s-88`.

## 0.3.0

Pin-free I2S DMA write. Not an IQ or RF result.

- `PERIPHERAL.I2S` uses the IDF `i2s_channel` driver on I2S0, Philips 16-bit stereo, GPIOs unused.
- The ladder is 8 kHz, then 16 kHz, then 48 kHz, and it stops when a step is not paced.
- `meas_Bps` is `bytes_written` over the write duration. `integrity` and `loopback` stay `NOT_TESTED`. The DMA pool size is reported separately.
- Image `79a400f053ad` ran `SYSTEM.INFO` and `PERIPHERAL.I2S` twice on `.88`. The board was restored to ESP32.esp-iq `0.3.4`. See `docs/evidence/2026-12-04-gate1-i2s-88`.
- Each `i2s_channel_write` is one DMA buffer with an 80 ms cap, so a buffer that is not returned cannot stall the step for the whole transfer.

## 0.2.0

Gate 0 on-chip checks. A compiled image is still not a hardware result.

- `SYSTEM.INFO` carries the IDF version, heap, reset reason, and flash/PSRAM identity fields.
- `SYSTEM.CLOCK` and `SYSTEM.TIMER` classify clock-tree and GPTimer samples. They do not claim an external frequency or a sample rate.
- Evidence schema `esp-capability.evidence.v2` adds classification, measurement, device, and capability-firmware identity. `original_firmware` stays null in the device record; the campaign file supplies it.
- Image `7e563344876d` ran those three tests on `.88`. The board was restored to ESP32.esp-iq `0.3.4`. See `docs/evidence/2026-12-04-gate0-88`.
- The `SYSTEM.INFO` note on that image was cut by a 220-byte field. The sentence now fits. That edit was not flashed again.

## 0.1.0

Phase 0 inventory and a hub-base scaffold.

- Vendored esp-hub-base 1.12.0 at `8201975`, no core fork.
- Capability engine with `SYSTEM.INFO`, JSON evidence, and host-side negative classification tests.
- No RX, TX, loopback, PLL, BLE, or 802.15.4 test.
- No hardware boot and no technology-audit write.

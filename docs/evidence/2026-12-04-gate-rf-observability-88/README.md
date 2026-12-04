# RF observability gate on `.88` — 2026-12-04

How far the ESP32-S3 public path goes from the associated Wi-Fi signal toward a digital sample, and which named GPIO-matrix indices actually drive a pin. No register write, no channel change, no transmit, and no PLL tune. This is not CAP16 and not an IQ capture.

| Item | Value |
|------|--------|
| Board | ESP32-S3 `.88`, MAC `68:b6:b3:29:33:9c`, module N8R2 |
| USB | QinHeng CH343 `1a86:55d3`, serial `54CE026242`, `/dev/ttyACM0` |
| Before flash | ESP32.esp-iq `0.3.4`, `sketchUsed` 1286064, `iqEnabled` true, `sysState` ready. `pre-status.json` |
| First app | `0.10.0`, git `fa153763e369`, build `2026-12-04T18:58:34Z`, size 1337600, SHA-256 `40185bbacf561251c6a38ad50ef1b2d4e8189bc8eefe68003a4d32cd135d9a88`. GPIO4 was an output without the input buffer, so a driven high read back as 0 |
| Second app | `0.10.0`, git `8314f937b880`, build `2026-12-04T19:01:25Z`, IDF v5.5.5, size 1337616, SHA-256 `999a2efda1015dd555c532d9f018564c75c47348a3bdd5a16f7cf52194f43c7b`. `post-status.json` |
| Flash | esptool 5.3.1, app only at `0x10000`, `--flash-mode keep --flash-freq keep --flash-size keep`. NVS, otadata, and the partition table were not rewritten |
| After | ESP32.esp-iq `0.3.4`, `sketchUsed` 1286064, `iqEnabled` true, `sysState` ready, iq `phase` `5-remote-iqtx`. `restored-status.json`, `restored-iq.json` |
| `.89` | not opened. It still answered as `0.3.8`, MAC `68B6B32BC568`, `sketchUsed` 1294304, name HuProbe. `board89-status.json` |

The station on both boots was the same access point as A-2026-144: SSID `FRITZ!Box 7490MA`, BSSID `5c:49:79:d1:8e:a6`, country `DE`, primary 11, secondary 0. `esp_wifi_get_bandwidth` returned HT40. CSI callbacks were non-HT (`sig_mode` 0) with `cwb` 0. RSSI was −39 dBm.

## Signal-path matrix

A cell is FACT only where this gate or A-2026-144 measured it. A missing header is `NOT_AVAILABLE` in this IDF tree (`NOT_FOUND_IN_IDF_5_5_5`). That is not a statement that the silicon cannot do it.

| Block | CONFIG | OBSERVE | ROUTE | CAPTURE | Evidence |
|-------|--------|---------|-------|---------|----------|
| Antenna / RF | NOT_TESTED | PARTIAL | NOT_AVAILABLE | PARTIAL | RSSI and CSI show that a frame was received. The antenna port itself was not measured |
| RF frontend | NOT_AVAILABLE | UNKNOWN | NOT_AVAILABLE | NOT_AVAILABLE | No frontend block in the public headers |
| LO / PLL | NOT_TESTED | PARTIAL | NOT_AVAILABLE | NOT_AVAILABLE | Nineteen bytes were read. Their meaning is UNKNOWN. No write |
| Mixer | NOT_AVAILABLE | NOT_AVAILABLE | NOT_AVAILABLE | NOT_AVAILABLE | No mixer block in the public headers |
| Analog baseband | NOT_AVAILABLE | NOT_AVAILABLE | NOT_AVAILABLE | NOT_AVAILABLE | `BB_DIAG0` is a GPIO-matrix index only. No header selects a baseband node |
| PHY ADC | NOT_AVAILABLE | NOT_AVAILABLE | NOT_AVAILABLE | NOT_AVAILABLE | No PHY-ADC stream in the public headers. The SAR ADC is a different peripheral and was not started |
| Wi-Fi PHY | PARTIAL | PARTIAL | NOT_AVAILABLE | PARTIAL | Public channel, bandwidth, protocol, and CSI metadata. No sample mux |
| CSI | FACT | FACT | NOT_AVAILABLE | FACT | Callback copy into RAM, then PSRAM. No CSI DMA API |
| PHY metadata | FACT | FACT | NOT_AVAILABLE | FACT | `wifi_pkt_rx_ctrl_t` fields on each callback |
| MAC | FACT | FACT | NOT_TESTED | NOT_AVAILABLE | STA association. Promiscuous mode was not enabled |
| DMA | NOT_TESTED | NOT_TESTED | NOT_AVAILABLE | NOT_AVAILABLE | AHB-GDMA exists for memory. No RF, PHY, or CSI DMA API in this tree |
| GPIO matrix | FACT | FACT | FACT | PARTIAL | Six named indices were connected to GPIO4 and sampled. A level is not a sample stream |
| PSRAM | FACT | FACT | NOT_AVAILABLE | FACT | CSI bytes from this gate and from A-2026-144 |

## CSI

Same configuration on two boots. Drops, overruns, gaps, checksum misses, and truncations are 0. A 1 ms re-read of the register list matched (`unst` 0). The callback rate follows beacon traffic.

| boot | git | timestamp_ms | callbacks | callbacks/s | bytes | duration | len | result |
|------|-----|-------------:|----------:|------------:|------:|---------:|----:|--------|
| 1 | `fa153763e369` | 20370 | 21 | 4.20 | 2688 | 5003934 µs | 128 | PASS |
| 1 | `fa153763e369` | 25526 | 19 | 3.80 | 2432 | 5003933 µs | 128 | PASS |
| 2 | `8314f937b880` | 5876 | 17 | 3.40 | 2432 | 5004935 µs | max 384 | PASS |
| 2 | `8314f937b880` | 11033 | 19 | 3.80 | 2432 | 5003936 µs | 128 | PASS |

On the first, second, and fourth holds, the byte count is `callbacks * 128`, so every callback was 128 bytes. The third hold stored 2432 bytes from 17 callbacks with `len_max` 384, so at least one callback was longer than 128. Nothing was truncated at 512 bytes.

The channel/bandwidth matrix was not run again. A-2026-144 already has channel 11/HT40 associated, then HT20, channel 1, and channel 6 with the station dropped and 0 CSI callbacks. `rf-state-003.json` cites that snapshot. This gate's `rf-state-001.json` and `rf-state-002.json` are the two associated reads on the second boot.

## Registers

The same nineteen bytes, read and not written, on all four holds and both boots:

| block | host | addr | value | method |
|-------|-----:|-----:|------:|--------|
| 0x62 | 1 | 0x00 | 0xa8 | `rom_chip_i2c_readReg`, prior audit |
| 0x62 | 1 | 0x01 | 0xbe | same. This is the associated byte. It is not `0xdc` or `0xe0` |
| 0x62 | 1 | 0x02 | 0x88 | same |
| 0x62 | 1 | 0x07 | 0x03 | same |
| 0x62 | 1 | 0x0b | 0x48 | same |
| 0x62 | 1 | 0x0c | 0x00 | same |
| 0x63 | 1 | 0x00 | 0x17 | same |
| 0x63 | 1 | 0x03 | 0x32 | same |
| 0x63 | 1 | 0x04 | 0x11 | same |
| 0x63 | 1 | 0x05 | 0x11 | same |
| 0x65 | 1 | 0x00 | 0x63 | same. Bit 4 is 0 |
| 0x67 | 0 | 0x04 | 0x20 | same |
| 0x67 | 0 | 0x05 | 0x20 | same |
| 0x67 | 1 | 0x04 | 0x20 | same |
| 0x67 | 1 | 0x05 | 0x20 | same |
| 0x66 | 1 | 0x02 | 0x50 | `regi2c_ctrl_read_reg`. Digital BBPLL, not the 2.4 GHz LO |
| 0x66 | 1 | 0x03 | 0x08 | same |
| 0x66 | 1 | 0x04 | 0x6b | same |
| 0x66 | 1 | 0x08 | 0xc3 | same |

No new address was read. The immediate re-read differed in 0 bytes. Field meaning stays UNKNOWN.

From A-2026-144, not remeasured here: 8 bytes UNCHANGED across the four states, 0 CHANGES_WITH_CHANNEL, 0 CHANGES_WITH_BANDWIDTH, 11 CHANGES_WITH_RF_STATE when the station left the association. A byte that follows that state is a correlation. It is not a divider and not a bandwidth field.

## GPIO matrix

GPIO4, 200 ms per index, then `SIG_GPIO_OUT_IDX` and `gpio_reset_pin`. The CPU sampled the pad. It did not capture a stream.

The first image left the input buffer off. Driven high then read 0 (`route-a.json`, `route-b.json`). The second image uses `GPIO_MODE_INPUT_OUTPUT` and `gpio_input_enable`. Driven low read 0 on every sample. Driven high read 1 on every sample. That pair is the pin check.

| index | header name | run 1 high / edges | run 2 high / edges |
|------:|-------------|-------------------:|-------------------:|
| — | floating input | 9216 / 1 | 11264 / 1 |
| — | driven low | 0 / 0 | 0 / 0 |
| — | driven high | 38912 / 0 | 38912 / 0 |
| 34 | `GPIO_WLAN_ACTIVE` | 38912 / 0 | 38912 / 0 |
| 35 | `BB_DIAG0` | 109 / 38 | 0 / 0 |
| 245 | `CH_IDX` | 0 / 0 | 0 / 0 |
| 246 | `RX_WINDOW` | 0 / 0 | 0 / 0 |
| 248 | `RX_STATUS` | 0 / 0 | 0 / 0 |
| 250 | `NBT_BLE` | 38912 / 0 | 38912 / 0 |

The floating input changed once in each window. The matrix indices held a constant level, except `BB_DIAG0` on the first window. A constant level shows that the index drove the pad for that window. It does not identify the node. `NBT_BLE` was high while the BLE host was not started, so the header name is not evidence that BLE was active. `BB_DIAG0` produced 38 edges and 109 high samples in one window and none in the next. That is not a sample clock and not a PHY ADC stream.

`BB_DIAG0` through `BB_DIAG18` appear only in `soc/esp32s3/include/soc/gpio_sig_map.h` in this tree. No header selects which node drives them. A search for a PHY test mux, `phy_debug`, or a CSI DMA API in the ESP-IDF 5.5.5 headers shipped with Arduino-ESP32 3.3.11 found none. `NOT_FOUND_IN_IDF_5_5_5`.

## Separate ADC path

`SOC_ADC_DMA_SUPPORTED` is 1. `EXT_ADC_START_IDX` shares its number with an LEDC output. That path is External GPIO → SAR ADC → DMA → RAM. It was not started. It is not the Wi-Fi PHY ADC.

## BLE inventory

NimBLE `ble_gap_disc_desc` in this tree carries the advertising PDU type, data length, address, RSSI, and the advertising bytes. It has no raw PHY samples, no I/Q, and no CRC field. On-air BLE was not measured. `NBT_BLE` on GPIO4 is the pad level above, not a BLE capture.

| | CSI / metadata | raw PHY data | raw IQ |
|--|----------------|--------------|--------|
| Wi-Fi PHY | FACT, this gate | NOT_AVAILABLE in this IDF | NOT_AVAILABLE in this IDF |
| BLE PHY | DOCUMENTED, NOT_TESTED on air | NOT_AVAILABLE in `ble_gap_disc_desc` | NOT_AVAILABLE in that struct |

## IQ stage

The highest stage this gate measured is stage 1: CSI and PHY metadata copied into RAM and PSRAM. Stages 2 through 5 were not measured. No path of the form PHY ADC → digital test mux → DMA/RAM was found in this IDF tree.

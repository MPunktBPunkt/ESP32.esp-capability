# RF CSI gate on `.88` — 2026-12-04

Read-only Wi-Fi CSI from the associated access point, copied through an internal ring into PSRAM, plus a register snapshot. No transmit, no scan, and no register write. This is not CAP16 and not an IQ capture.

| Item | Value |
|------|--------|
| Board | ESP32-S3 `.88`, MAC `68:b6:b3:29:33:9c`, module N8R2 |
| USB | QinHeng CH343 `1a86:55d3`, serial `54CE026242`, `/dev/ttyACM0` |
| Before flash | ESP32.esp-iq `0.3.4`, `sketchUsed` 1286064, `iqEnabled` true, `sysState` ready. `pre-status.json` |
| Capability app | `0.9.0`, git `965595c5db48`, build `2026-12-04T18:42:39Z`, IDF v5.5.5, size 1335264, SHA-256 `f9408157d0cd28c4343fb7eabe81ba1c5b9e90f49e41c4f74b21b93bfbc70c09` |
| Flash | esptool 5.3.1, app only at `0x10000`, `--flash-mode keep --flash-freq keep --flash-size keep`. NVS, otadata, and the partition table were not rewritten |
| `.89` | not opened. It still answered as `0.3.8`, MAC `68B6B32BC568`, `sketchUsed` 1294304 |

`post-status.json` is the capability image: version `0.9.0`, same MAC, `sketchUsed` 1335264. The stored name stayed `Esp-iq` because NVS was not erased.

## Source

The station was associated to SSID `FRITZ!Box 7490MA`, BSSID `5c:49:79:d1:8e:a6`, country `DE`. `esp_wifi_get_channel` returned primary 11 and secondary 0. `esp_wifi_get_bandwidth` returned HT40. The AP record's bandwidth field was 20. Every CSI callback in the 10 s snapshot was non-HT (`sig_mode` 0) with `cwb` 0, so those frames were 20 MHz. RSSI was −40 to −39 dBm. Noise floor on the last callback was −92 dBm. CSI length on the four timed runs was 128 bytes. The source MAC of the CSI was the AP, and the destination was the broadcast address. Protocol bitmap was 7 (`11b|11g|11n`). PHY flags on the AP record were 11b, 11g, and 11n.

Power save was set to `WIFI_PS_NONE` for the capture and restored afterwards. CSI config enabled LLTF, HT-LTF, STBC HT-LTF2, LTF merge, and the channel filter. ACK dump was left off. Manual scale was off. The callback copied at most 512 bytes into a 64-slot internal ring. The test task drained that ring into a 3072-slot PSRAM buffer. No callback was truncated.

## CSI holds

Same boot. `timestamp_ms` is 10735, 38375, 43512, 53646, then 271850 for the post-matrix check. Drops, overruns, gaps, checksum misses, and truncations are 0 on every run. A 1 ms re-read of the register list matched (`unst` 0).

| run | ask | callbacks | callbacks/s | bytes | duration | len | result |
|-----|----:|----------:|------------:|------:|---------:|----:|--------|
| `RF.CSI.5` | 5 s | 17 | 3.40 | 2176 | 5003936 µs | 128 | PASS |
| `RF.CSI.5` | 5 s | 8 | 1.60 | 1024 | 5003938 µs | 128 | PASS |
| `RF.CSI.10` | 10 s | 28 | 2.80 | 3584 | 10001936 µs | 128 | PASS |
| `RF.CSI.10` | 10 s | 32 | 3.20 | 4096 | 10001937 µs | 128 | PASS |
| `RF.CSI.5` after the matrix | 5 s | 19 | 3.80 | 2688 | 5004975 µs | max 384 | PASS |

On the four timed runs, `len_max` is 128 and the byte count is `callbacks * 128`, so every callback was 128 bytes. The post-matrix run stored 2688 bytes with `len_max` 384, which is above `19 * 128`, so at least one callback was longer than 128. Nothing was truncated at the 512-byte copy.

The callback count follows the AP's beacon traffic. It is not a fixed sample rate.

## RF states

`RF.MATRIX` changed one public Wi-Fi setting at a time, captured about 1.5 s of CSI, read the registers, and restored channel 11 / the original bandwidth. The HTTP response for that command did not arrive within 90 s. The snapshot was still in memory and was read with `GET /api/capability/rf` after the station had associated again. Uptime continued, so the board did not reboot. `matrix-rf.json` is that snapshot. `rf-state-001.json` through `rf-state-004.json` are the same four states.

| state | kind | channel | bandwidth | secondary | associated | RSSI | CSI callbacks | drops | applied |
|-------|------|--------:|----------:|----------:|------------|-----:|--------------:|------:|---------|
| 001 | home | 11 | 40 | 0 | yes | −39 | 4 | 0 | yes |
| 002 | bandwidth | 11 | 20 | 0 | no | — | 0 | 0 | yes |
| 003 | channel | 1 | 40 | 0 | no | — | 0 | 0 | yes |
| 004 | channel | 6 | 40 | 0 | no | — | 0 | 0 | yes |

The home window's four callbacks were non-HT, 20 MHz, length 128, RSSI −39, noise −91. Off the association, the CSI callback count was 0. A controlled activity comparison was not run.

## Registers

Nineteen bytes were read after each state. Blocks `0x62`, `0x63`, `0x65`, and `0x67` use `rom_chip_i2c_readReg`. Block `0x66` uses `regi2c_ctrl_read_reg` and is the digital BBPLL named by `regi2c_bbpll.h`. It is not a 2.4 GHz LO measurement. No write function was called. Field meaning is UNKNOWN.

Associated image, identical on all five CSI runs, including the run after the matrix:

| block | host | addr | value | prior published byte |
|-------|-----:|-----:|------:|----------------------|
| 0x62 | 1 | 0x00 | 0xa8 | match (`0xa8`) |
| 0x62 | 1 | 0x01 | 0xbe | differs from `0xdc` and `0xe0` |
| 0x62 | 1 | 0x02 | 0x88 | match |
| 0x62 | 1 | 0x07 | 0x03 | match |
| 0x62 | 1 | 0x0b | 0x48 | no single published byte |
| 0x62 | 1 | 0x0c | 0x00 | match |
| 0x63 | 1 | 0x00 | 0x17 | — |
| 0x63 | 1 | 0x03 | 0x32 | — |
| 0x63 | 1 | 0x04 | 0x11 | — |
| 0x63 | 1 | 0x05 | 0x11 | — |
| 0x65 | 1 | 0x00 | 0x63 | bit 4 of this byte is 0 |
| 0x67 | 0 | 0x04 | 0x20 | match |
| 0x67 | 0 | 0x05 | 0x20 | match |
| 0x67 | 1 | 0x04 | 0x20 | match |
| 0x67 | 1 | 0x05 | 0x20 | match |
| 0x66 | 1 | 0x02 | 0x50 | digital BBPLL |
| 0x66 | 1 | 0x03 | 0x08 | digital BBPLL |
| 0x66 | 1 | 0x04 | 0x6b | digital BBPLL |
| 0x66 | 1 | 0x08 | 0xc3 | digital BBPLL |

While the station was not associated, `0x62` (except `0x0c`, which was already `0x00`), `0x63`, and `0x65` read `0x00`. `0x67` stayed `0x20`. BBPLL `0x02`, `0x03`, and `0x04` stayed put. BBPLL `0x08` read `0xc2` in those three states and `0xc3` again once the station was associated. A zero read of `0x62`/`0x63`/`0x65` is not treated as a PLL word of zero. Earlier audits already recorded a blank image of those blocks and said the same thing. This run did not call `set_chanfreq` or `set_rf_freq_offset`.

The snapshot's own comparison, using the measured channel and bandwidth, found 8 registers unchanged and 11 that do not follow channel alone or bandwidth alone. Channel-only correlations: 0. Bandwidth-only correlations: 0. The 11 that changed went to the zero image, or from `0xc3` to `0xc2`, when the association dropped, and they did not take a distinct value on channel 1 versus channel 6. That is a correlation with this RF state, not a claim about what the register does.

The immediate re-read inside each state differed in 0 bytes. The read taken at the end of the matrix, after `sta_get_ap_info` succeeded, differed in 11 bytes from the original home image. The later `RF.CSI.5` matched the original 19 bytes, so that difference did not remain.

## Not done

Register writes, PLL tuning, RF calibration changes, NVS, eFuse, TX, promiscuous mode, and a controlled traffic comparison were not executed.

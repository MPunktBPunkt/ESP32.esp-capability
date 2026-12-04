# RF channel sweep on `.88` — 2026-12-04

The question was which of the known readable register bytes change with the Wi-Fi channel center while the station stays associated, at one bandwidth, with traffic present. No register was written. No PLL tune was run.

Two runs are in this directory. The SoftAP sweep below is the channel result. The files at the top of this directory are the earlier channel-11 hold, image `0.11.0`, and stay as A-2026-146 recorded them. The sweep files are in [`softap/`](softap/).

## SoftAP sweep, image 0.12.0

`.89` was the SoftAP. `.88` joined it and stayed associated while `.89` called `esp_wifi_set_channel`. The station did not call `esp_wifi_set_channel`. Wi-Fi configuration for the sweep was stored in RAM. `esp_wifi_set_country` was not called.

| Item | Value |
|------|--------|
| STA | `.88`, MAC `68:b6:b3:29:33:9c`, `/dev/ttyACM0` |
| AP | `.89`, MAC `68:b6:b3:2b:c5:68`, `/dev/ttyACM1` |
| BSSID | `6a:b6:b3:2b:c5:68`, SSID `cap-sweep`, open |
| Image | `0.12.0`, git `8865666ebba0`, build `2026-12-04T19:45:39Z`, IDF v5.5.5, size 1340672, SHA-256 `cb61b2b776273988a302f37f4957ee2482a15ca41be34615ed7193cf86839530` |
| After | `.88` restored to esp-iq `0.3.4`, `sketchUsed` 1286064, `iqEnabled` true, `sysState` ready, phase `5-remote-iqtx`, Wi-Fi connected. `.89` restored to esp-iq `0.3.8`, `sketchUsed` 1294304, name `HuProbe`, the same ready state, Wi-Fi connected |

Channels 1, 6, and 11 were each measured twice, in the order 1, 6, 11, 1, 6, 11. Channels 2, 3, 4, 5, 7, 8, 9, and 10 were then measured once. Every one of those 14 snapshots had association 1, the same BSSID, secondary channel 0, STA bandwidth 20, and AP bandwidth 20. The host WIFI polls did not record an association drop between the channel command and the snapshot. The nominal 802.11 centers (2412 MHz on channel 1, 2437 on 6, 2462 on 11, and 2407+5×channel otherwise) are the channel plan, not a measured local oscillator.

Each snapshot copied CSI into PSRAM for about 3.0 s. Callbacks were 76 to 84, drops 0, CSI gaps 0, checksum failures 0. `len` in the compact record is `len_max`, and it was 256. The last callback had `sig_mode` 1 and `cwb` 0. That describes the last callback. CSI is metadata, so the IQ stage shown here stays stage 1. During the window the station opened TCP to the SoftAP and received a response: `traffic_tx` was 26 or 27 and `traffic_rx` was 24 to 27. The one-millisecond register re-read differed in 0 bytes. The two readings of each repeated channel matched for all 28 bytes.

Five bytes followed the channel. Both repeats agree, and channel 1, channel 6, and channel 11 differ. The label is `CHANNEL_CORRELATED`: the value follows channel selection while association, BSSID, and bandwidth stay constant. The field function stays UNKNOWN. None of these bytes is a divider or a frequency.

| address | channels 1…11 |
|---------|----------------|
| `0x62:01` and `0x62:05` | `e3 df db d8 d4 d0 cd c9 c5 c2 be` |
| `0x63:03` | `30` on 1–4, `31` on 5–10, `32` on 11 |
| `0x63:04` | `66 91 bb e6 11 3b 66 91 bb e6 11` |
| `0x63:05` | `66 11 bb`, repeating |

`0x62:01` and `0x62:05` were equal at every point on this station. Whether they are one field is UNKNOWN. The step of `0x62:01` from one channel to the next is 4, 4, 3, 4, 4, 3, 4, 4, 3, 4. That is the measured difference of the byte.

The other 23 bytes stayed at one value on every measured channel, including digital BBPLL `0x66` host 1: `02=50`, `03=08`, `04=6b`, `08=c3`. `regi2c_bbpll.h` names block `0x66`. Those bytes did not follow the 2.4 GHz channel. No header in this IDF tree documents a register as the 2.4 GHz RF local oscillator. That path stays UNKNOWN.

Channel 11 on this SoftAP is the same 28-byte image as the associated channel-11 hold from image `0.11.0`. The BSSID and the STA bandwidth differ between those two runs. This sweep held bandwidth at HT20, so no byte is `BANDWIDTH_CORRELATED`. The host did not see the association drop, so the association-state bytes from A-2026-144 are not reclassified here.

`esp_wifi_set_channel` for channel 12 returned `ESP_ERR_INVALID_ARG` (258, `0x102` in `esp_err.h`). The AP stayed on channel 10 with the station still associated. Channel 13 was not sent. Both are NOT_TESTED.

Result of this sweep: PASS / MEASURED. Channels 1, 6, and 11 were measured associated, at HT20, with traffic, and the snapshots reproduced. Five bytes satisfy the stronger check, channel 1 ≠ channel 6 ≠ channel 11, with the repeats equal.

## First hold, image 0.11.0

This run did not change the access point channel. A-2026-146 records it. The conclusion of that run stays: with only channel 11 measured, nothing from that run is `CHANNEL_CORRELATED`.

| Item | Value |
|------|--------|
| Board | ESP32-S3 `.88`, MAC `68:b6:b3:29:33:9c` |
| USB | QinHeng CH343 serial `54CE026242`, `/dev/ttyACM0` |
| Before | ESP32.esp-iq `0.3.4`, `sketchUsed` 1286064 |
| Image | `0.11.0`, git `59bf7b7e9bfa`, build `2026-12-04T19:27:04Z`, IDF v5.5.5, size 1339216, SHA-256 `a801709f7b0c0d0012803804d9b7a60dd4dd0e69f8ecda280c8855ad22dc55d0` |
| After | ESP32.esp-iq `0.3.4`, `sketchUsed` 1286064, `iqEnabled` true, `sysState` ready, phase `5-remote-iqtx` |
| `.89` | not opened. Still `0.3.8`, MAC `68B6B32BC568`, `sketchUsed` 1294304 |

## Why channels 1 and 6 were not measured

`esp_wifi.h` in this IDF says `esp_wifi_set_channel` should not be called while a station is connecting to an AP. A-2026-144 already measured the result of calling it anyway: the station left the access point, CSI callbacks fell to 0, and eleven register bytes changed with that loss. Those bytes were the same on channel 1 and channel 6. That is an association-state change, not a channel correlation. This run did not call `esp_wifi_set_channel` or `esp_wifi_set_bandwidth`.

The alternative that keeps the station associated is to move the access point and let the station follow. The 2.4 GHz service reported channel 11, band 2400, possible channels 1 through 13, and automatic channel selection enabled. That service can set a channel, and it has no action that turns automatic selection back on. `SetConfig` would also rewrite the SSID and the security arguments. The host has no Wi-Fi radio, so it cannot offer a temporary access point. A SoftAP on `.88` would transmit. None of those paths was used in this run. The access point was read again after the snapshots: channel 11, automatic selection still enabled.

Channel correlation is therefore NOT_TESTED for this run. Nothing in the 0.11.0 files is `CHANNEL_CORRELATED`.

## What was measured

Two `RF.SNAP` holds on the existing association, same boot, no channel change between them. BSSID `5c:49:79:d1:8e:a6`, primary 11, secondary 0. The STA interface bandwidth stayed 40. The AP record bandwidth stayed 20. HT20 was not configured. The nominal 802.11 center for channel 11 is 2462 MHz. That number is the channel plan, not a measured local oscillator.

Each hold sent 22 TCP connection attempts to the STA gateway. Counted HTTP responses were 0. CSI was still received. The callback rate is higher than the beacon-only holds in A-2026-144. This record does not assign each callback to one of those 22 attempts.

| run | callbacks | per s | bytes | duration | drops | len | RSSI | re-read diffs |
|-----|----------:|------:|------:|---------:|------:|-----|-----:|--------------:|
| `ch11-a` | 74 | 24.7 | 26624 | 3001935 µs | 0 | 128…384 | −38 | 0 |
| `ch11-b` | 90 | 30.0 | 31744 | 3000946 µs | 0 | 128…384 | −39 | 0 |

`len_min` 128 and `len_max` 384, so the windows contained both lengths. The last callback of each window had `sig_mode` 1 and `cwb` 0. That describes the last callback, not every callback. CSI is not raw IQ.

## Registers

Twenty-eight bytes, read twice, one millisecond apart inside each hold (`reread_diff` 0) and identical across the two holds. The nineteen bytes from A-2026-145 are unchanged, including `0x62:01 = 0xbe` and digital BBPLL `0x66:08 = 0xc3`. Nine further addresses that A-2026-139 had already read with `rom_chip_i2c_readReg` were read here for the first time on this associated station:

| address | host | value |
|---------|-----:|------:|
| 0x62:03 | 1 | 0x7f |
| 0x62:04 | 1 | 0x3f |
| 0x62:05 | 1 | 0xbe |
| 0x62:06 | 1 | 0x08 |
| 0x62:08 | 1 | 0x00 |
| 0x62:09 | 1 | 0x02 |
| 0x62:0a | 1 | 0xf0 |
| 0x63:01 | 1 | 0xf3 |
| 0x63:02 | 1 | 0x00 |

No new address outside that previously read set was touched. Block `0x66` is the digital BBPLL named by `regi2c_bbpll.h`. It is not a 2.4 GHz LO measurement. No header in this IDF tree documents a register as the 2.4 GHz RF local oscillator. That path stays UNKNOWN.

`register-delta-matrix.csv` in this directory marks all 28 bytes `UNCHANGED` between the two channel-11 holds of image `0.11.0`. That file is the one A-2026-146 cites. The SoftAP comparison is `softap/register-delta-matrix.csv`. The association-state correlation from A-2026-144 is not re-measured in the 0.11.0 hold.

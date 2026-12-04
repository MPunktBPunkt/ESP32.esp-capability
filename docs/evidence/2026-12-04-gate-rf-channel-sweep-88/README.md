# RF channel sweep on `.88` — 2026-12-04

The question was which of the known readable register bytes change with the Wi-Fi channel center while the station stays associated, at one bandwidth, with traffic present. No register was written. No PLL tune was run. The access point channel was not changed.

| Item | Value |
|------|--------|
| Board | ESP32-S3 `.88`, MAC `68:b6:b3:29:33:9c` |
| USB | QinHeng CH343 serial `54CE026242`, `/dev/ttyACM0` |
| Before | ESP32.esp-iq `0.3.4`, `sketchUsed` 1286064 |
| Image | `0.11.0`, git `59bf7b7e9bfa`, build `2026-12-04T19:27:04Z`, IDF v5.5.5, size 1339216, SHA-256 `a801709f7b0c0d0012803804d9b7a60dd4dd0e69f8ecda280c8855ad22dc55d0` |
| After | ESP32.esp-iq `0.3.4`, `sketchUsed` 1286064, `iqEnabled` true, `sysState` ready, phase `5-remote-iqtx` |
| `.89` | not opened. Still `0.3.8`, MAC `68B6B32BC568`, `sketchUsed` 1294304 |

## Why channels 1 and 6 were not measured

`esp_wifi.h` in this IDF says `esp_wifi_set_channel` should not be called while a station is connecting to an AP. A-2026-144 already measured the result of calling it anyway: the station left the access point, CSI callbacks fell to 0, and eleven register bytes changed with that loss. Those bytes were the same on channel 1 and channel 6. That is an association-state change, not a channel correlation. This gate did not call `esp_wifi_set_channel` or `esp_wifi_set_bandwidth`.

The alternative that keeps the station associated is to move the access point and let the station follow. The 2.4 GHz service reported channel 11, band 2400, possible channels 1 through 13, and automatic channel selection enabled. That service can set a channel, and it has no action that turns automatic selection back on. `SetConfig` would also rewrite the SSID and the security arguments. The host has no Wi-Fi radio, so it cannot offer a temporary access point. A SoftAP on `.88` would transmit. None of those paths was used. The access point was read again after the snapshots: channel 11, automatic selection still enabled.

Channel correlation is therefore NOT_TESTED. Nothing in this directory is `CHANNEL_CORRELATED`.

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

`register-delta-matrix.csv` marks all 28 bytes `UNCHANGED` between the two channel-11 holds. There is no channel column to compare, so none is `CHANNEL_CORRELATED`, `BANDWIDTH_CORRELATED`, or `ASSOCIATION_STATE_CORRELATED` from this gate. The association-state correlation from A-2026-144 is not re-measured here.

# Gate 15A-2 — power-save and the return of `0x6001c02c`

Board `.88`, MAC `68:b6:b3:29:33:9c`, USB serial `54CE026242` on `/dev/ttyACM0`. Image `capability.0.17.2.esp32s3.bin`, 1373072 bytes, SHA-256 `145bd5b32dd2a604228602e4a7703e0bb55c2e256679c3cedd6886d2c8618af1`, git `d2de20f01c71`, built `2026-12-05T11:10:28Z`. One serial session. No AGC call, no CAP16, no raw capture, no channel change, no RFPLL write, and no store to blocks `0x62`, `0x63`, `0x65`, or `0x67`. `.89` was not opened.

The station stayed associated to `5c:49:79:d1:8e:a6` on channel 11, RSSI −39, through every reply. Boot generation 1. The sampler busy-waited on the command task between reads. The times below are `esp_timer` values after `phy_force_rx_gain` returned, not the requested marks treated as exact.

## Baseline

`RGAIN PSQ` before any change. Driver power-save and `WiFi.getSleep()` were both 1, which is `WIFI_PS_MIN_MODEM`. `0x6001c02c` was `0x364052ed`: bits 31:24 = `0x36`, bit 23 = 0, bits 22:0 = `0x4052ed`. The AGC words were `ce200ebf`, `900187a4`, and `4019d408`.

## Windows

`PSM` set `WIFI_PS_MIN_MODEM` again, waited one second with no association drop, then called `phy_force_rx_gain(1, 0)`. `PSW` repeated that window without setting the mode. `PSN` set `WIFI_PS_NONE` and ran the same window. The second `PSW` repeated it while the driver still reported 0.

| Actual time | MIN trial 1 | MIN trial 2 | NONE trial 1 | NONE trial 2 |
|---|---|---|---|---|
| 0 ms | `00c052ed` | `00c052ed` | `00c052ed` | `00c052ed` |
| 1 ms | `00c052ed` | `00c052ed` | `00c052ed` | `00c052ed` |
| 2 ms | `00c052ed` | `00c052ed` | `00c052ed` | `00c052ed` |
| 5 ms | `00c052ed` | `00c052ed` | `00c052ed` | `00c052ed` |
| 10 ms | `00c052ed` | `364052ed` | `00c052ed` | `00c052ed` |
| 20 ms | `364052ed` | `364052ed` | `00c052ed` | `00c052ed` |
| 40 ms | `364052ed` | `364052ed` | `00c052ed` | `00c052ed` |
| 60 ms | `364052ed` | `364052ed` | `00c052ed` | `00c052ed` |
| 100 ms | `364052ed` | `364052ed` | `00c052ed` | `00c052ed` |
| 150 ms | `364052ed` | `364052ed` | `00c052ed` | `00c052ed` |
| 200 ms | `364052ed` | `364052ed` | `00c052ed` | `00c052ed` |

The recorded microseconds sit within 10 µs of those marks. Bits 22:0 stayed `0x4052ed` in every sample.

Under `WIFI_PS_MIN_MODEM` the whole pre-test word came back. Trial 1 was still `0x00c052ed` at 10.001 ms and `0x364052ed` at 20.001 ms. Trial 2 was still `0x00c052ed` at 5.001 ms and `0x364052ed` at 10.001 ms. Bit 23 was already 0, so the command did not call `phy_force_rx_gain(0, 0)`.

Under `WIFI_PS_NONE` the forced word `0x00c052ed` was still present at 200.000 ms and 200.001 ms. The command then called `phy_force_rx_gain(0, 0)`. The next read, at 6 µs and at 3 µs, was `0x004052ed`, and that word was still there at 200 ms. The high byte stayed 0. The full baseline word did not return.

## After the windows

`PSR` wrote the saved mode back. The driver value went from 0 to 1. Association stayed. The word stayed `0x004052ed`, because bit 23 was already 0 and this command does not write the saved index. The following `PSQ` read the same word and driver value 1.

The 28 register bytes read as zeros on the `0x62`, `0x63`, and `0x65` fields, with `66.1.8=c2` and `67.*=20`, on every reply taken while the driver mode was 1. Both replies taken while the driver mode was 0 matched each other and the earlier non-zero image, including `62.1.0=a8`, `63.1.3=32`, `66.1.8=c3`, and `67.*=20`. This command did not store those blocks. The zero read is the same pattern recorded before. Here it lined up with the modem-sleep mode.

`.88` was then restored to ESP32.esp-iq `0.3.4`, sketchUsed 1286064, MAC `68B6B329339C`, `sysState` ready, iq phase `5-remote-iqtx`. `.89` answered `0.3.8`, HuProbe, sketchUsed 1294304, MAC `68B6B32BC568`, and its uptime was already 14 hours.

## Classification

Power-save correlation: strongly supported. The full-word return happened on both minimum-modem trials and on neither power-save-off trial. `esp_phy_enable` was not traced, so it is not shown to be the writer. Gate 15B and Gate 15C were not started.

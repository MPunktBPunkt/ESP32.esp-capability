# Gate 15A — bit 23 of `0x6001c02c` on `.88`

PARTIAL. `phy_force_rx_gain` writes bit 23 from argument 0, and that 1 does not stay.

Board `.88`, MAC `68:b6:b3:29:33:9c`, USB serial `54CE026242` on `/dev/ttyACM0`. Associated to FRITZ!Box 7490MA, BSSID `5c:49:79:d1:8e:a6`, channel 11, STA bandwidth enum 2. No `esp_wifi_set_channel`. No write of regi2c blocks `0x62`, `0x63`, `0x65`, or `0x67` from this command. `.89` was not opened for serial or flash. CAP16 was not started. `ram_disable_wifi_agc` was not called.

Images, both app-only at `0x10000`, flash mode/freq/size `keep`:

| Image | Git | Role |
|---|---|---|
| esp-capability `0.17.0` | `64d0df3c0c65` | separate host commands, 20 ms between reads |
| esp-capability `0.17.1` | `1a6da86b02ac` | one serial command does `(0,0)`, `(1,0)`, `(0,0)`, then the saved pair |

Package is Arduino-ESP32 3.3.11, IDF v5.5.5. `CONFIG_FREERTOS_HZ` in the `0.17.1` build is 1000, so the requested delays are 5 ms and 20 ms ticks. Control was serial `RGAIN` only. HTTP was not used for the force calls.

The saved word before the first change was `0x364052ed`: bits 31:24 = 54, bit 23 = 0, bits 22:0 = `0x4052ed`. That 54 is the station's own byte. It was not chosen as a test value.

## What the calls did

`phy_force_rx_gain(0, 0)` left `0x004052ed`. Bit 23 stayed 0, bits 31:24 became 0, bits 22:0 stayed `0x4052ed`. Later peeks still read `0x004052ed`.

`phy_force_rx_gain(1, 0)` left `0x00c052ed` on the immediate read. That is the same low 23 bits with bit 23 set. The same immediate 1 was read on both `0.17.0` trials and both `0.17.1` trials.

The 1 did not remain:

| Trial | Still 1 | Already 0 |
|---|---|---|
| `0.17.0` first `(1,0)` | 0, 20, 40 ms | 60 ms, word `0x004052ed` (index still 0) |
| `0.17.0` second `(1,0)` | 0, 20 ms | 40 ms, word `0x004052ed` |
| `0.17.1` edge 1 | 0, 5, 10 ms | 20 ms, word `0x364052ed` (index 54 and bit 23 both back) |
| `0.17.1` edge 2 | 0, 5, 10, 20 ms | cleared by the following `(0,0)`, not by the delay |

Association stayed up (`assoc` 1, RSSI about −39) through every one of these reads. The host did not lose the serial port.

On edge 2 the third delay still read bit 23 as 1. The next instruction was `phy_force_rx_gain(0, 0)`, and the immediate read was `0x004052ed`. That is the 1→0 produced by the call. On the other trials the bit was already 0 before that call, so those trials do not separate the call from the spontaneous clear.

Edge 1, during a delay that only read the word, came back as the whole pre-test word `0x364052ed`. The other spontaneous clears left index 0 and only dropped bit 23. Both were observed. Which agent writes the word back is UNKNOWN. This command did not call `ram_disable_wifi_agc` or `ram_enable_wifi_agc` between those reads.

## Restore

`phy_force_rx_gain(0, 54)` on `0.17.1` read `0x364052ed` immediately and again at 20, 50, and 200 ms, on both edges. A later 2 s `RGAIN READ` still read `0x364052ed` at both ends of the window. Association was present.

The earlier `0.17.0` `RGAIN RESTORE` is not the same result. Its only read, after a 200 ms delay, was `0x004052ed`, and the following `RGAIN READ` was still `0x004052ed`. The saved index in that reply was 54. The in-PHY restore is therefore not unconditional.

The three AGC words stayed `ce200ebf`, `900187a4`, `4019d408` on every sample, including the `AGCON` that followed the `0.17.0` restore.

## Other registers

The settled `RGAIN READ` after the `0.17.1` restore matched the baseline on all 28 regi2c bytes, including blocks `0x62`, `0x63`, `0x65`, and `0x67` (`67.0.4/5` and `67.1.4/5` were `20`). `unst` was 0.

Several `STEP`, `PEEK`, `EDGE`, and `AGCON` replies instead read `00` for many `0x62`, `0x63`, and `0x65` bytes, and `66.1.8` as `c2` rather than `c3`. The two reads inside those replies agreed. One peek between those replies matched the baseline again. `0x67` stayed `20` in the zero replies. This command has no store to those blocks. The zeros are not classified as a commanded VCO or RFPLL write. Why those reads returned 0 is UNKNOWN.

## What this does not say

Bit 23 is the register state `rom_rx_gain_force` derives from bit 0 of its first argument. It is not identified here as an AGC bypass, a gain index, or a dB value. No RSSI step, CSI step, or CAP16 capture was taken as a gain measurement. The AP RSSI staying near −39 is only the association reading.

## Later gates

| Gate | Result | Reason |
|---|---|---|
| 15B AGC off/on | NOT_EXECUTED | 15A is not PASS. Bit 23 does not remain 1, so there is no held force state to compare with AGC |
| 15C force plus CAP16 | NOT_EXECUTED | blocked by 15A. The existing `CAP1` path also calls `set_chanfreq` and `rom_rx_gain_force(0, 0)` |
| 15D LO2405 floor | NOT_EXECUTED | blocked by 15C |

Blocking record: this directory.

## Device

After the last settled read, `.88` was flashed back to ESP32.esp-iq `0.3.4` at `0x10000`. `GET /api/status` then reported version `0.3.4`, MAC `68B6B329339C`, `sketchUsed` 1286064, `sysState` ready, Wi-Fi connected, `iqEnabled`, phase `5-remote-iqtx`. `.89` was not flashed. Its status read afterwards was still `0.3.8`, `HuProbe`, `sketchUsed` 1294304, MAC `68B6B32BC568`.

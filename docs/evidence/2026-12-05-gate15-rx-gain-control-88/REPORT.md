# Gate 15 — controlled RX-gain test on .88

`.88` only. `.89` was not opened and was not flashed.

| Item | Value |
|---|---|
| Image | esp-capability `0.16.0`, git `9513a0252f9f`, build `2026-12-05T09:14:39Z` |
| Binary | `capability.0.16.0.esp32s3.bin`, 1368416 bytes, SHA-256 `ace4c37043ee2d4f1fdacb5ced5fe6662f7ffa4aebe65c7501eb63dc1edc19a0` |
| Package | Arduino-ESP32 3.3.11, IDF v5.5.5 |
| Board | ESP32-S3, esptool revision v0.1, MAC `68:b6:b3:29:33:9c`, USB serial `54CE026242` |
| Link | STA associated to `FRITZ!Box 7490MA`, BSSID `5c:49:79:d1:8e:a6`, channel 11, STA bandwidth HT40 (`wifi_bandwidth_t` 2), AP HT20, second channel 0 |
| Command | `GET /api/capability/rgain`. Force pairs accepted by the firmware: `(0,0)` and `(1,0)` only |
| CAP16 | not started. The existing `CAP1` path calls `set_chanfreq` and writes the dump control words |

No `esp_wifi_set_channel`. No write from this command to regi2c `0x62`, `0x63`, `0x65`, or `0x67`. The 28 register bytes are reads.

Library reading: [LIBRARY.md](LIBRARY.md). Rows: [raw/measurements.csv](raw/measurements.csv) and the JSON files beside it.

## States that were measured

Three baseline windows, then `phy_force_rx_gain(0, 0)`, then three windows. Each window is about 2 s of CSI. Channel, BSSID, bandwidth, and the 28 regi2c bytes stayed on the baseline image. `unst` was 0 in every window.

| Window | `0x6001c02c` | bit 23 | bits 31:24 | `phy_get_rx_gain(0)` | AP RSSI | CSI RSSI | noise | callbacks | CSI sum |
|---|---|---|---|---|---|---|---|---|---|
| base-1 | `364052ed` | 0 | 54 | 82, 82 | −40 | −40..−39 | −93 | 4 | −2575 |
| base-2 | `364052ed` | 0 | 54 | 82, 82 | −40 | −40 | −93 | 4 | −481 |
| base-3 | `364052ed` | 0 | 54 | 82, 82 | −40 | −40 | −93 | 6 | 1115 |
| force `(0,0)` | `004052ed` | 0 | 0 | — | −39 | — | — | — | — |
| force-a-1 | `004052ed` | 0 | 0 | 82, 82 | −40 | −40 | −93 | 6 | 916 |
| force-a-2 | `004052ed` | 0 | 0 | 82, 82 | −40 | −40 | −93 | 6 | −887 |
| force-a-3 | `004052ed` | 0 | 0 | 82, 82 | −40 | −41..−39 | −93 | 11 | −2281 |

The word change is only bits 31:24, `0x36` to `0x00`. Bits 23:0 stayed `0x4052ed`. Both samples inside each window (`w0` and `w2`) matched, so the byte held through the CSI interval. The same 28 bytes were read before and after, including `0x63:03/04/05` = `32,11,11` and `0x62:01` = `be`.

`phy_get_rx_gain(0)` stayed 82. It did not follow bits 31:24.

RSSI stayed in −41..−39. Noise stayed −93. CSI length was 128 except one force window whose max length was 384 and whose byte max was 64. The signed CSI sums already cross zero in the baseline. The force-A sums sit in that same wander. They are not a repeated step.

## `phy_force_rx_gain(1, 0)`

The HTTP request was sent. No JSON came back. The host then had no route to `192.168.178.88`. No register word, RSSI, or CSI sample was taken while that request's result was the current state.

Serial `RGAIN RESTORE` still reached the running image. The image had saved bit 23 = 0 and bits 31:24 = 54 from before the first force. The reply was:

`w=364052ed`, bit 23 = 0, index = 54, association present, channel 11, BSSID unchanged, `saved_manual=0`, `saved_index=54`.

Serial `RGAIN AGCON` then read the same word. `ram_disable_wifi_agc` was not called. The three AGC words stayed `ce200ebf`, `900187a4`, `4019d408`, the baseline values.

Three HTTP windows after that read `364052ed` again, `phy_get_rx_gain` 82, RSSI −41/−40/−40, noise −93, and the same 28 bytes as base-1.

The effect of bit 23 on RSSI, CSI, or IQ was not measured. Reachability failed after the request and returned after the serial restore. That order is recorded. It is not a gain reading.

## What this does not show

A changed `phy_get_rx_gain` was not observed at all. A changed RSSI was not observed. A reproducible CSI step was not observed. CAP16 was not run. AGC off was not run. No dBm value is assigned to 54, to 0, or to the return 82.

## Restore of the lab image

App-only write of `iq.0.3.4.esp32s3.bin` at `0x10000`, flash mode, frequency, and size `keep`. File SHA-256 `d263855a2a7bd4057eb3d6650740dc8eeeff99623f818be3f65331d772221a5a`, 1286064 bytes. MAC checked as `68:b6:b3:29:33:9c` before the write. The live check is `raw/post-restore-status.json`.

## Answers

| # | Question | Class | Result |
|---|---|---|---|
| Q1 | Does `phy_force_rx_gain` run on `.88`? | MEASURED | `(0,0)` ran. The high byte changed and held. `(1,0)` was sent and did not return a sample |
| Q2 | Does it take a reproducible gain parameter? | MEASURED for one pair | `(0,0)` reproducibly wrote 0 into bits 31:24. A second index was not measured |
| Q3 | Does `phy_get_rx_gain` return a reproducible state? | MEASURED | It returned 82, twice, in every window, including after the byte changed. It did not track bits 31:24 |
| Q4 | Does force A then force B change an observable PHY/RX state? | MEASURED for the register byte of A only | Bits 31:24 changed from 54 to 0 and held. Force B was not sampled |
| Q5 | Does RSSI change? | MEASURED | No step. −41..−39 in baseline, force A, and after restore. A constant RSSI is not a proof that the gain path is idle |
| Q6 | Does CSI change? | MEASURED | No reproducible step. Signed sums wander in both states |
| Q7 | Does CAP16 IQ change? | NOT_EXECUTED | The dump path was not started |
| Q8 | Is a physical RX-gain effect shown? | UNKNOWN | The control byte moved. RSSI, CSI, and the getter did not show a repeated physical step |
| Q9 | Is AGC on/off controllable here? | NOT_EXECUTED | `ram_disable_wifi_agc` was not called. `ram_enable_wifi_agc` was called after the restore and the three AGC words stayed on the baseline values |
| Q10 | Is there a safe next step toward gain calibration? | — | Not a calibration. A later test of bit 23 has to keep the command path on serial, because this HTTP call did not come back. It is not a dBm sweep |

Classification of the five statements:

| Statement | Class |
|---|---|
| PHY function exists | FACT, already in A-2026-153, and the ROM body above |
| PHY function executed | MEASURED for `phy_force_rx_gain(0, 0)` |
| Gain state changed | MEASURED for bits 31:24 of `0x6001c02c` only |
| Physical RX gain changed | UNKNOWN |
| Gain calibrated | NOT_EXECUTED |

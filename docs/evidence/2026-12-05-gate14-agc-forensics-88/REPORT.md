# Gate 14 AGC forensics on `.88` — 2026-12-05

Read-only check of whether receiver gain control is observable when the input level changes. The level was not changed. No register was written. `.89` was not opened.

## Record

| Item | Value |
|------|--------|
| Board | `.88`, MAC `68:b6:b3:29:33:9c` |
| Image | esp-capability `0.14.0`, git `b67f93c20cf3`, build `2026-12-04T21:01:52Z` |
| IDF | v5.5.5, Arduino-ESP32 3.3.11 |
| Sender | `FRITZ!Box 7490MA`, BSSID `5c:49:79:d1:8e:a6` |
| Channel | 11, held. STA bandwidth 40. AP bandwidth 20 |
| Association | 1 on every window |
| Commands | `RF.SNAP` six times, `CSIH 3000` three times. No `esp_wifi_set_channel` |
| `.89` | HTTP status only. Stayed iq `0.3.8`, `sketchUsed` 1294304 |
| Restore | iq `0.3.4`, `sketchUsed` 1286064, phase `5-remote-iqtx`, Wi-Fi connected |

`RF.SNAP` does not call `rom_rx_gain_force`. The product call `rom_rx_gain_force(0, 0)` is in the esp-iq prepare path and did not run here.

## Answers

Q1. Is an AGC function demonstrable in the PHY code in use? **NEIN.** The closed `libphy.a` contains symbols whose names say `agc` and `rx_gain`, and the ROM linker script places `rom_rx_gain_force` at `0x4000642c`. Those are names. No C body in this tree shows that any of them changes a gain. The product source does call `rom_rx_gain_force(0, 0)`; the comment next to that call is not a measurement.

Q2. Is a gain state observable on the hardware? **NEIN.** The public RX control header exposes `rssi` and `noise_floor` in dBm. It has no gain field. The 28 already-known regi2c bytes were read. None is identified as a gain code.

Q3. Does an observed value follow a change of RF level? **NOT_TESTED.** Transmit power was not changed. At this one level the 28 bytes were the same on all six `RF.SNAP` reads, and the AP RSSI was −40 on each of them.

Q4. Is there a plausible AGC candidate among the known RF registers? **NEIN.** Nothing moved, and the input level did not move. A stable byte is not a candidate.

Q5. Correlated, or functionally shown? **Neither.** There is no candidate.

Q6. Can AGC be controlled now? **NEIN.**

Q7. Can the gain be stated as a number? **NEIN.**

Q8. Is there a safe next perturbation? **NEIN** for a register write. The five conditions for a write are not met. A later read-only test needs a sender whose only change is transmit power. This lab did not have that sender.

## A — code search

FACT. `libphy.a` in the v5.5.5 esp32s3 package exports the symbols listed in `symbols.txt`, including `ram_enable_wifi_agc`, `ram_disable_wifi_agc`, `rom_agc_reg_init`, `phy_get_rx_gain`, and `phy_force_rx_gain`. `rom_rx_gain_force` is an undefined reference resolved by `esp32s3.rom.ld` to `0x4000642c`.

FACT. The public headers of this package do not declare `phy_get_rx_gain` or `phy_force_rx_gain`. `wifi_pkt_rx_ctrl_t` on ESP32-S3 carries `rssi` and `noise_floor` and no field named gain or AGC. The header unit for both is dBm.

FACT. This firmware's CSI callback copies `rssi`, `noise_floor`, length, and the CSI bytes. `RF.SNAP` publishes the last packet's `noise_floor` and the RSSI range. It does not publish a gain code. The HTTP field `sum` on `RF.SNAP` is the checksum-fail count, not an amplitude.

INFERENCE. A symbol named `agc` is a reason to look. It is not evidence that the symbol implements automatic gain control.

UNKNOWN. Which register, if any, those symbols read or write. The bodies were not opened.

`phy_get_rx_gain` was not called. A call would be a new path into a closed body.

## B — baseline

Six `RF.SNAP` windows and three `CSIH` windows, same association, channel left at 11. Rows are in `baselines.csv`.

MEASURED. All six snapshots read the same 28 bytes:

`62.1.00=a8, 01=be, 02=88, 03=7f, 04=3f, 05=be, 06=08, 07=03, 08=00, 09=02, 0a=f0, 0b=48, 0c=00, 63.1.00=17, 01=f3, 02=00, 03=32, 04=11, 05=11, 65.1.00=63, 67.0.04=20, 67.0.05=20, 67.1.04=20, 67.1.05=20, 66.1.02=50, 03=08, 04=6b, 08=c3`

The immediate reread differed by 0. The three `CSIH` short reads were `be,be,32,11,11,50,08,6b,c3`, with `unst` 0. That is the same channel-11 image as the earlier holds. It is not a new register fact.

MEASURED. AP RSSI was −40 on every `RF.SNAP`. Per-packet CSI RSSI stayed inside −41..−39. Last-packet `noise_floor` was −93 on snapshots D, E, and F. The `CSIH` noise range was −94..−93, −93..−93, and −93..−93. The header calls that field a noise floor in dBm. This report does not call it a gain.

MEASURED. `RF.SNAP` stored 84, 76, 83, then 77, 75, and 89 callbacks in about 3.0 s, with no drop and no checksum miss. Length was 128 or 384. `CSIH` does not generate the extra traffic that `RF.SNAP` does, and it stored 9, 7, and 7 callbacks. The copied source MAC on those callbacks was the AP BSSID, with `mac_mis` 0. Frame type was not classified. This does not reopen the earlier beacon-only result.

MEASURED. Signed CSI byte sums on the three `CSIH` windows were 1336, −163, and −755. Extents were −22..21, −26..80, and −19..21. At one reported RSSI the sum is not stable. A moving sum with a still RSSI is not an AGC step.

## C — RF level

NOT_EXECUTED. The host has no Wi-Fi radio. WLANConfiguration on the Fritz box exposes `GetChannelInfo`, `SetChannel`, and `SetConfig`. It has no transmit-power action. `SetChannel` and `SetConfig` were not called. `.89` was not used as a sender. No HIGH/MEDIUM/LOW series exists, so no AGC effect is claimed.

## D and E — reaction and timing

NOT_EXECUTED. There is no second level to compare, and no register moved inside the one level that was read. No HIGH → LOW → HIGH series. No hysteresis sample.

## F — writes

NOT_EXECUTED. No candidate, no traced write of a gain register, nothing to save, no restore of such a register, no expected effect that could be measured. `AGC WRITE TEST = NOT_EXECUTED`.

## G — kept apart from the VCO check

Channel stayed 11. The five channel bytes stayed `be, be, 32, 11, 11`. No VCO field was written. The VCO question stays the one already recorded for this gate.

## Restore

`.88` was flashed with `0.14.0` three times and restored to iq `0.3.4` after each pass. The last read is `raw/post-http.json`: version `0.3.4`, MAC `68B6B329339C`, `sketchUsed` 1286064, phase `5-remote-iqtx`. `.89` stayed `0.3.8`.

No new technology-audit entry. A repeated channel-11 image, a constant RSSI, and a symbol name are not an AGC fact.

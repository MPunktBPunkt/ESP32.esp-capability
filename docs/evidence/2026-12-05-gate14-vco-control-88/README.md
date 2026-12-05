# Gate 14 on `.88` — 2026-12-05

Whether the channel-dependent bytes are a controllable RF-tuning or VCO parameter. No free register write. `.89` was not opened.

| Item | Value |
|------|--------|
| Board | ESP32-S3 `.88`, MAC `68:b6:b3:29:33:9c` |
| Image used to read | esp-capability `0.14.0`, git `b67f93c20cf3`, build `2026-12-04T21:01:52Z`, size 1344080, SHA-256 `717eaed0a5601047f5ae38097eaa981c1cb4a29e8142922b99d8757917b1efa2`, IDF v5.5.5 |
| Command | HTTP `RF.SNAP`, twice. It reads. It does not call `esp_wifi_set_channel` |
| Live association | channel 11, second 0, STA bandwidth 40, RSSI −40, associated |
| Before and after | iq `0.3.4`, `sketchUsed` 1286064, phase `5-remote-iqtx` |
| `.89` | stayed iq `0.3.8`, MAC `68B6B32BC568`, `sketchUsed` 1294304 |
| Audit | none. This run adds no new chip fact |

The two reads are identical. `0x62:01` and `0x62:05` are `be`. `0x63:03/04/05` are `32 11 11`, the word `321111`. `0x62:07` is `03`. `0x62:12` is `00`. `0x63:00` is `17`. `0x65:00` is `63`. Digital BBPLL `0x66:02/03/04/08` is `50 08 6b c3`. That is the associated channel-11 image already recorded on the HT20 series. These two reads are HT40. They are not a bandwidth experiment.

Channels 1 and 6 were not switched on this run. Moving the associated STA with `esp_wifi_set_channel` drops the association, and the bytes then move with that loss rather than with the channel number (A-2026-144). Holding the association across channels used `.89` as the SoftAP (A-2026-147). That sweep is not repeated, and `.89` stays untouched. The associated pairs already on record:

| Channel | Nominal MHz | `0x62:01` | `0x62:05` | `W` | Source |
|---------|-------------|-----------|-----------|-----|--------|
| 1 | 2412 | e3 | e3 | 306666 | A-2026-147, two reads |
| 6 | 2437 | d0 | d0 | 313bbb | A-2026-147, two reads |
| 11 | 2462 | be | be | 321111 | A-2026-147, two reads, and these two HT40 reads |

## Write path

The open product source does not write `0x62` or `0x63`. The call that is linked from the Wi-Fi channel API is `esp_wifi_set_channel` in `libnet80211.a`, which references `phy_change_channel`, which is defined in `libphy.a` `phy_api.o`. `set_chanfreq`, `set_channel_rfpll_freq`, `set_rfpll_freq`, and `write_rfpll_sdm` are defined in `phy_rfpll.o`. Their C bodies are not in this tree.

One instrumented `set_rf_freq_offset(0, 2405, 0)` on `.89` (A-2026-139) wrote `0x63:03/04/05` once, bytes `30 2a aa`, between `0x63:00 = 07` and `0x63:00 = 17`. It also wrote `0x62:01` thirteen times and left it at `e0`. The log contains no write of `0x62:05`, while the snapshots show `0x62:05` equal to `0x62:01`. Naming that `0x63` sequence `write_rfpll_sdm` is the INFERENCE already recorded, because the return address was the hook. The body of `set_chanfreq` was not in that log.

eSpDR writes `0x62:01` as a capacitor scan. That scanner is not in esp-iq and not in esp-sdr S3. The name is not adopted.

No single register in this tree has a documented save, one-step change, and restore. The perturbation was not run.

## Ergebnis

```
VCO PARAMETER:   UNKNOWN. No field is identified as the VCO control.
CONTROL PATH:    the channel API. Closed PHY. Not a single-register write.
0x62:01:         UNKNOWN
0x62:05:         UNKNOWN
0x63:03/04/05:   equality with the truncating expression is FACT. The tuning role is INFERENCE.
RF LOCK:         UNKNOWN. 0x62:07 read 03. That is not a measured lock.
ABSOLUTE RF Hz:  UNKNOWN
ABSOLUTE POWER:  UNKNOWN
SAFE VCO WRITE:  NOT_EXECUTED
VCO SWEEP:       NEIN
DEVICE RESTORED: JA. .88 is iq 0.3.4. .89 was not opened.
AUDIT:           none
```

## Fragen

Q1: NEIN. The channel call changes the five bytes. That does not name a VCO parameter.

Q2: UNKNOWN. `0x62:01` is not shown to be that parameter.

Q3: UNKNOWN. `0x62:05` is not shown to be that parameter. No write to it was logged while it tracked `0x62:01`.

Q4: The 24-bit equality is FACT. Calling `0x63:03/04/05` the frequency control word is INFERENCE, not an Espressif specification and not a measured LO.

Q5: JA for the existing channel API, which moves these bytes while the station stays associated. NEIN for a direct register write with a restore.

Q6: UNKNOWN. `set_rf_freq_offset` exists and one logged call on `.89` changed the bytes. This run does not call it, and that log is not a measured oscillator frequency.

Q7: UNKNOWN. Not taken from the register word.

Q8: UNKNOWN.

Q9: NEIN. A sweep would write a field whose restore is not a single documented value. The channel API is already the controlled path, and it was measured in A-2026-147.

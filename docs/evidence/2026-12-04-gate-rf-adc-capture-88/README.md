# RF ADC capture gate — read-only

Image `0.14.0`, git `b67f93c20cf3`, build `2026-12-04T21:01:52Z`, size 1344080, SHA-256 `717eaed0a5601047f5ae38097eaa981c1cb4a29e8142922b99d8757917b1efa2`, IDF v5.5.5. The image only reads. It does not reserve `0x3fcb0000..0x3fce0000` and it does not call `dump_once`.

Decision: **FALL B**. The capture sequence is identified in `esp-iq` and in A-2026-135. This gate did not run it. A running capture is **NOT_EXECUTED**, because arming it writes `0x60033d5c`, `0x60033d90`, and `0x600c101c`.

## Idle reads on `.88`

MAC `68:b6:b3:29:33:9c`, associated to `FRITZ!Box 7490MA`, BSSID `5c:49:79:d1:8e:a6`, channel 11, STA bandwidth 40, RSSI −39. Two reads after that association:

| Read | `0x60033d5c` | `0x60033d90` | `0x600c101c` | words at `0x3fcd0000` | `0x62:01,05` `0x63:03,04,05` |
|------|--------------|--------------|--------------|------------------------|------------------------------|
| 1 | 00000000 | 00000000 | 00000000 | 44a2eabf 0dbe49a6 ea78d14c 30e1ce1e | 00 00 00 00 00 |
| 2 | 00000000 | 00000000 | 00000000 | same four words | be be 32 11 11 |

The three control words stayed 0. The four SRAM words are not the product marker `0xa5a0055a`. An earlier pair, taken before the Wi-Fi poll, read the same three zeros and the words `44e2ea3f 0dbe49a6 ca38d14c 30e1ca3e`, with the five radio bytes also 0. The second associated radio read is the channel-11 image already matched in A-2026-149. The zero radio image on the read before it is not treated as a PLL word of zero.

`.89` was not opened and was not flashed. It stayed iq `0.3.8`. `.88` was restored to iq `0.3.4`.

## Classification

HIGHEST PROVEN DIGITAL RF SAMPLE POINT: unchanged. Prior CAP16 records remain in A-2026-127. This gate stored no new I/Q samples.

RAW I/Q: **NOT_EXECUTED** in this gate.

ADC → SRAM: **NOT_PROVEN** as a capture. The address is readable. The four words are ordinary memory in an image that never arms the dump.

CSI: **MEASURED** in A-2026-150. Not the same path, and not shown to be the same path.

NEXT EXPERIMENT: one already-existing esp-iq CAP16 dump on `.88`, under a separate authorization to run that write sequence. This gate does not start it.

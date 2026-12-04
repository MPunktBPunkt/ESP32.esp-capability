# Register delta — SoftAP sweep

Every successful point is associated to BSSID `6a:b6:b3:2b:c5:68`, HT20 on the STA interface and on the AP record, secondary channel 0. Channels 1, 6, and 11 were read twice. Those two readings match for every byte. Channels 2, 3, 4, 5, 7, 8, 9, and 10 were read once. Channel 12 was rejected. Channel 13 was not sent.

| class | count |
|-------|------:|
| UNCHANGED | 23 |
| CHANNEL_CORRELATED | 5 |
| BANDWIDTH_CORRELATED | 0 |
| ASSOCIATION_STATE_CORRELATED | 0 |
| NON_REPRODUCIBLE | 0 |

`CHANNEL_CORRELATED` here means the byte follows the configured channel while association, BSSID, and bandwidth stay constant, and the repeated channels agree. It does not name the field. It is not a divider and not a frequency.

Block `0x66` is `BBPLL` because `regi2c_bbpll.h` names it. Those four bytes are in the unchanged set. They did not follow the channel. The 2.4 GHz RF LO path in this IDF tree stays UNKNOWN.

## Bytes that followed the channel

Channel order 1 through 11. Values are the raw bytes.

- `0x62:01`: e3 df db d8 d4 d0 cd c9 c5 c2 be
- `0x62:05`: e3 df db d8 d4 d0 cd c9 c5 c2 be
- `0x63:03`: 30 30 30 30 31 31 31 31 31 31 32
- `0x63:04`: 66 91 bb e6 11 3b 66 91 bb e6 11
- `0x63:05`: 66 11 bb 66 11 bb 66 11 bb 66 11

`0x62:01` and `0x62:05` were equal on every measured point of this station. Whether the two addresses are one field is UNKNOWN.

The step from one channel to the next in `0x62:01` is 4, 4, 3, 4, 4, 3, 4, 4, 3, 4. That sequence is the measured difference of the byte. It is not a fit to megahertz.

`0x63:03` is `30` on channels 1–4, `31` on channels 5–10, and `32` on channel 11. Several channels share one value.

`0x63:04` repeats every six channels through channel 11: `66`, `91`, `bb`, `e6`, `11`, `3b`, then the same run again. Channel 11 equals channel 5.

`0x63:05` repeats every three channels: `66`, `11`, `bb`. Channel 11 equals channels 2, 5, and 8.

The triples at `0x63:03`, `0x63:04`, and `0x63:05` are `30 66 66` on channel 1, `31 3b bb` on channel 6, and `32 11 11` on channel 11. A-2026-139 recorded `30 66 66` and `31 3b bb` during a write procedure this gate did not run. The third triple from that trace, `30 2a aa`, does not appear on channels 1–11 here. None of these bytes is a hertz value.

## Bytes that stayed put

`0x62:00`, `0x62:02`, `0x62:03`, `0x62:04`, `0x62:06`, `0x62:07`, `0x62:08`, `0x62:09`, `0x62:0a`, `0x62:0b`, `0x62:0c`, `0x63:00`, `0x63:01`, `0x63:02`, `0x65:00`, `0x67@0:04`, `0x67@0:05`, `0x67@1:04`, `0x67@1:05`, `0x66:02`, `0x66:03`, `0x66:04`, `0x66:08`

Channel 11 on this SoftAP matches the associated channel-11 image from the 0.11.0 hold: the same 28 bytes, with the five channel-following bytes at `be`, `be`, `32`, `11`, `11`. That earlier hold had a different BSSID and STA bandwidth 40. This sweep held bandwidth at 20, so no byte is marked `BANDWIDTH_CORRELATED`. The host polls did not record an association drop, so the association-state bytes from A-2026-144 are not reclassified here.

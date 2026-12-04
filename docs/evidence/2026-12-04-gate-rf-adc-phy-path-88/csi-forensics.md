# CSI holds

Station `.88`, MAC `68:b6:b3:29:33:9c`. SoftAP `.89`, MAC `68:b6:b3:2b:c5:68`, BSSID `6a:b6:b3:2b:c5:68`, SSID `cap-sweep`, open, HT20, RAM storage. CSI config is the existing one: L-LTF, HT-LTF, STBC HT-LTF2, LTF merge, and channel filter enabled; manual scale off; shift 0; ACK dump off. The station did not call a transmit API during `CSIH`. The access point sent ordinary UDP. No PHY test function was called.

Nominal centers used only as labels: channel 1 is 2412 MHz, channel 6 is 2437 MHz, channel 11 is 2462 MHz. They are not measured LO frequencies.

## Beacon-only, and a broadcast that did not count

Image git `018606b9f287` sent 40 UDP datagrams to the subnet broadcast. Twelve idle windows and six broadcast windows all reported `cb` 0. Association, BSSID, HT20, and the register bytes were intact. File: `raw/broadcast-holds.json`.

## Unicast

Image git `fbb3afaddb96`. Destination `192.168.4.2` (`dest` 3232236546). Forty datagrams of the payload `cap-path-burst`, 15 ms apart, started about 0.45 s after `CSIH 2500`.

| Tag | Callbacks | Length | RSSI min/max | Noise | sig 0 / 1 | Invalid | Registers |
|-----|-----------|--------|--------------|-------|-----------|----------|-----------|
| ch1 idle, both visits, four windows | 0 | — | — | — | — | — | `e3,e3,30,66,66,50,08,6b,c3` |
| ch1 traffic, first | 42 | 128–256 | −8 / −5 | −91 / −90 | 2 / 40 | 0 | same |
| ch1 traffic, second | 40 | 256 | −8 / −7 | −91 | 0 / 40 | 0 | same |
| ch6 idle, four windows | 0 | — | — | — | — | — | `d0,d0,31,3b,bb,50,08,6b,c3` |
| ch6 traffic, first | 40 | 256 | −10 / −9 | −91 | 0 / 40 | 0 | same |
| ch6 traffic, second | 40 | 256 | −10 / −10 | −91 | 0 / 40 | 0 | same |
| ch11 idle, four windows | 0 | — | — | — | — | — | `be,be,32,11,11,50,08,6b,c3` |
| ch11 traffic, first | 40 | 256 | −12 / −12 | −92 | 0 / 40 | 0 | same |
| ch11 traffic, second | 40 | 256 | −12 / −12 | −92 | 0 / 40 | 0 | same |

`cwb` was 0 on every callback. Channel mismatch was 0. Source-MAC mismatch was 0. Drops, bad callbacks, truncation, and the register reread difference were 0.

Signed payload totals on the six traffic windows, in order: sum 5058, −17680, 880, −12599, −12117, 2783. Square sums on the five windows that were entirely 256-byte HT frames: 6346530, 6232062, 6344343, 6164427, 6132821. Byte min/max stayed inside −61..61. The signed sum is not repeatable on a repeated channel. It is not an RF amplitude.

The RSSI field moved about 4 dB from channel 1 to channel 11 in this geometry. The boards were not moved, and no independent power measurement was made. Test C, a controlled level sweep, is NOT_TESTED.

`first_word_invalid` was 0, so the header's hardware caveat did not flag these buffers. The first four bytes were still summed separately (`hsum`). That split is accounting. It is not a decode of the CSI layout.

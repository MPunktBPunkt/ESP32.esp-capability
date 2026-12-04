# Register boundaries

Read with the existing methods. Nothing in these blocks was written.

## Group A — frequency word

`0x63:03`, `0x63:04`, `0x63:05`, host 1.

`W = (0x63:03 << 16) | (0x63:04 << 8) | 0x63:05`

On this run the bytes were `30 66 66` on channel 1, `31 3b bb` on channel 6, and `32 11 11` on channel 11, on every idle and every traffic hold. That is the same image A-2026-149 matched to `trunc(f_MHz * 65536 / 30) - 32 * 65536` for the nominal centers. Status remains strong inference. It is not an Espressif specification, and it is not a measured LO.

## Group B — channel-dependent bytes

`0x62:01` and `0x62:05` were equal: `e3` on channel 1, `d0` on channel 6, `be` on channel 11. Both visits of each channel matched.

FACT: channel-dependent. Function: UNKNOWN. No VCO name and no capacitor name.

## Group C — digital BBPLL

`0x66:02 = 0x50`, `0x66:03 = 0x08`, `0x66:04 = 0x6b`, `0x66:08 = 0xc3` on every hold.

FACT: constant across these channels, and the IDF header names block `0x66` as the digital BBPLL. Not the 2.4 GHz LO.

The other 23 bytes of the 28-byte set were not re-listed. A-2026-147 already records them as unchanged across channels 1–11. This gate did not give them new names.

# Cross-board codes for `0x62:01` and `0x62:05`

`.88` values are the A-2026-147 JSON. `.89` values are the A-2026-139 snapshot table, one run, firmware 0.3.8, MAC `68:b6:b3:2b:c5:68`. Cap in that report is `0x62:1`, because `0x62:2` bit 4 was 0 on every snapshot. `0x62:5` held the same byte as `0x62:1` on those snapshots. No write to register 5 was in that call's log. The mechanism stays UNKNOWN there.

S0 of that run read cap 202 and `W=313bbb`. The Wi-Fi channel was not read. That row is not given a frequency.

## Overlap

| board | frequency label | channel | `0x62:01` | `0x62:05` | `W` | evidence |
|-------|----------------:|--------:|----------:|----------:|-----|----------|
| `.88` | 2412 nominal | 1 | `e3` (227) | `e3` (227) | `306666` | A-2026-147 `softap/ch01-a.json`, `ch01-b.json` |
| `.89` | 2412, argument of `set_chanfreq` | not a joined-AP channel read | `dc` (220) | `dc` (220) | `306666` | A-2026-139 snapshot S2 |
| `.89` | 2405, argument of `set_rf_freq_offset` | none | `e0` (224) | `e0` (224) | `302aaa` | A-2026-139 snapshot S4. That audit rejects `302aaa` as a measured 2405 MHz and rejects the gap as an exact 7 MHz |

No other `.89` snapshot has both a stated frequency and a cap byte. Channels 2–11 on `.88` have no `.89` partner. They are not extrapolated.

At the one shared nominal label, 2412 MHz, both boards show `W=306666` and both show `0x62:01 = 0x62:05`. The code bytes differ: 227 on `.88`, 220 on `.89`.

## Slope

`.88`, channel 1 to channel 11, nominal 2412 to 2462 MHz: the code goes from 227 to 190. That is −37 counts over 50 MHz, −0.74 counts per nominal MHz. The first differences are 4, 4, 3, 4, 4, 3, 4, 4, 3, 4. Channels 1, 6, and 11 were read twice and matched. The series is strictly decreasing. An ordinary least-squares line of the byte against nominal MHz has slope about −0.735 per MHz and a max absolute residual of about 0.38. That line is a description of this series. It is not a divider.

`.89`, using the two request labels 2412 → 220 and 2405 → 224: (224 − 220) / (2405 − 2412) = −4/7 ≈ −0.57 counts per requested MHz. A-2026-139 does not treat that interval as a measured 7 MHz.

Classification of “same code-to-frequency slope”: **INSUFFICIENT DATA**. One shared nominal label, different absolute codes, and the second `.89` point is a request label rather than a measured frequency. A hypothesis that the code depends on the chip, the boot, a VCO band, or temperature is only a hypothesis. This gate does not adopt it, and it does not call `0x62:01` a VCO capacitor code.

## What stays out of the 24-bit word

`0x62:01` and `0x62:05` are not bytes of `W`. On `.88` they move while `W` moves, and on `.89` they also moved between the 2412 snapshot and the offset snapshot, but the two series are not the same function. The 24-bit check does not use them.

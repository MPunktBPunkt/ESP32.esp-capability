# FritzBox as a configured RF source — CAP16 on `.88`

The absolute LO is not determined. There is no independent frequency counter. The FritzBox configuration is the channel reference, not a measurement of a continuous carrier.

`.88` stayed on ESP32.esp-iq `0.3.4` (sketch 1286064, MAC `68:b6:b3:29:33:9c`). `.89` was not opened. The host used `PLLPROBE product`, then `IQ CFG` and `CAP16`. It did not call the offset path, did not write regi2c by hand, and did not call the AGC functions. No WLAN frame was decoded.

## Access point, before any retune

| Item | Read |
|------|------|
| BSSID | `5C:49:79:D1:8E:A6` |
| TR-064 channel | 11 |
| Nominal center of channel 11 | 2462 MHz |
| Auto channel | on, before and after |
| Standard string | `n` |
| STA `WIFICH` | channel 11, 2462 MHz, second channel 0, before and after |
| TR-064 channel width | not in `GetInfo` or `GetWLANExtInfo` |

Second channel 0 is the STA's report that no extension channel is in use. That is the association's view of a 20 MHz primary, not a measured spectrum. The TR-064 transmit-packet counter stayed at 28457 across the run. The receive counter rose. Those counters are not a duty cycle of the RF carrier.

`SetChannel` was not called. Automatic channel selection was on, and WLANConfiguration1 has no action that turns it back on. `SetConfig` would also rewrite the security settings. The 3×3 channel hop was not run.

## PLL word

`0x63:03..05`, host 1, after at least one dump. A word of `000000` is a failed read of the kind already seen on a cold probe. It is not a tune of 0 Hz. `0x62:1` and `0x62:5` are not in the 0.3.4 reply, so those columns are blank. On the successful reads, `0x62:7` was `0x03` and `0x67:4` and `0x67:5` were `0x20`.

| Requested label | Word read | Formula at that label |
|-----------------|-----------|------------------------|
| 2412 | `306666` | `306666` |
| 2437 | `000000` | `313bbb` (not read) |
| 2452 | `31bbbb` | `31bbbb` |
| 2457 | `31e666` | `31e666` |
| 2462 | `000000` | `321111` (not read) |
| 2467 | `323bbb` | `323bbb` |
| 2472 | `326666` | `326666` |

The formula is the one already recorded: `trunc(f_MHz * 65536 / 30) - 32 * 65536`. Equality is what the table says. It is not a measured LO. 2467 and 2472 are outside the earlier channel-1-to-11 table. Their words match the same expression.

## CAP16

80 windows, 16380 samples, 16 MS/s, 1023.75 µs, CRC matched on every one. The peak is the strongest bin at least 200 kHz from DC. The center and the occupied width are the 5-to-95 percent span of that off-DC power. A span of about 14.8 MHz is almost the whole ±8 MHz window. White noise produces that span and a center near 0. It is not, by itself, a WLAN channel.

| Label | Windows | Median center | Median 90% width | Median RMS | Repeated peak |
|-------|---------|---------------|------------------|------------|----------------|
| 2462 | 24 | −10 kHz | 14.86 MHz | 7.3 | +1.257 MHz on 13, −6.361 MHz on 4 |
| 2457 | 12 | −20 kHz | 14.76 MHz | 8.2 | +7.000 MHz on 12/12 |
| 2467 | 12 | +15 kHz | 14.89 MHz | 7.0 | +6.218 MHz on 9/12 |
| 2452 | 8 | −22 kHz | 14.75 MHz | 7.3 | −4.000 MHz on 8/8 |
| 2472 | 8 | −229 kHz | 15.53 MHz | 7.6 | −8.000 MHz on 8/8 |
| 2437 | 8 | −17 kHz | 14.82 MHz | 7.1 | +3.001 MHz on 6/8 |
| 2412 | 8 | −56 kHz | 14.92 MHz | 10.0 | no single bin |

Saved captures put those repeated bins 160 to 1700 times above the median off-DC bin. They are narrow lines, not the tallest bin of a flat draw. The −4.000 MHz line is exactly −fs/4. The −8.000 MHz line is the Nyquist bin.

If the configured 2462 MHz center were mixed against an LO at the requested label, the baseband would be `2462 − label`, folded into ±8 MHz by the 16 MS/s sample rate:

| Label | That prediction | Repeated peak |
|-------|-----------------|---------------|
| 2462 | 0 | +1.26 or −6.36 |
| 2457 | +5 | +7.000 |
| 2452 | +10, folds to −6 | −4.000 |
| 2467 | −5 | +6.218 |
| 2472 | −10, folds to +6 | −8.000 |
| 2437 | +25, folds to +9 or −7 | +3.001 |
| 2412 | +50, folds to +2 | no single bin |

No single offset K makes `peak = (2462 − label) + K` true for every label, with or without the fold. The energy center stays near 0 at every label, including 2412, which is 50 MHz from the configured channel. That is the full-band floor, not a WLAN hump sliding through the window.

## The −7.3 MHz question

It is not a constant offset of this access point. At the matched label 2462 the repeated peaks are near +1.26 MHz and −6.36 MHz. Two of the eight windows at label 2412 peak near −7.34 MHz. That is the same region as the earlier coordinator lobe and it is not repeated at the other labels.

## Models

| Model | Result |
|-------|--------|
| A. `F_CAP ≈ ±(F_RF − F_LO)` with `F_LO` equal to the label | Does not fit the repeated peaks |
| B. Same, plus one constant K | No single K fits every label |
| C. `F_LO = f(label)` other than the label itself | Not identified. The PLL word matches the old formula where it was read |
| D. One internal IF that dominates | The −7.3 MHz lobe does not |

## Answers

1. The configured channel is a usable reference for the nominal center. It is not proof of a continuous carrier, and it was not checked with a counter.
2. CAP16 shows repeated narrow lines and a full-band floor. It does not show a WLAN-shaped occupancy that appears and disappears with the label.
3. The CAP16 peak does not follow `F_RF − F_RX`.
4. No constant offset was found.
5. −7.3 MHz is not reproduced as that offset.
6. The absolute RX frequency is not calibrated.
7. The LO is not known inside a stated uncertainty.
8. The mixer path is not experimentally established by this run. The PLL word does follow the requested grid label.
9. Still unknown: absolute LO, actual radiated center, 20/40 MHz width as a spectrum, whether the narrow lines are the access point or spurs, and the words at 2437 and 2462 on this pass.

The chain “configured channel → PLL word → RX label → CAP16 frequency” is complete only through the word. The CAP16 frequency does not continue it. This gate is not PASS.

`plots/modal-peak.svg` shows the repeated peaks against the folded `2462 − label` line.

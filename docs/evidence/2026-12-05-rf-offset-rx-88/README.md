# Off-grid RX through `set_rf_freq_offset` — CAP16 on `.88`

The absolute LO is not determined. A word that matches `trunc(f_MHz * 65536 / 30) - 32 * 65536` is the programmed value, not a measured frequency. No independent counter was used.

`.88` stayed on ESP32.esp-iq `0.3.4` (sketch 1286064, MAC `68:b6:b3:29:33:9c`). The host used the existing `PLLPROBE offset` and `PLLCAP offset` commands. It did not write regi2c by hand and did not call the AGC functions. `rom_rx_gain_force(0, 0)` is inside the existing tune and was not a separate experiment. `.89` was not opened.

## Phase A — call that the probe lines show

On a Wi-Fi grid label the offset command reports `offset=0` and does not sample the edge. `pre_w` and `post_w` stay `000000` on that path. That pair is the unsampled struct, not a tune of 0 Hz.

Off the grid the same command reports `chanfreq=2412`, `offset=1`, and `edge=1`. The edge read immediately before the offset call is the 2412 word `306666`. The edge read immediately after it is the formula word of the requested label. The tree's `tune_rx` path 1 does that with `set_chanfreq(2412)` and then `set_rf_freq_offset(0, mhz, 0)`. Crystal selector 0 is the 40 MHz case. The third argument, the kilohertz offset, is 0, so the call is asked to program the requested megahertz. The live lines match that order. They do not show a later calibration restart as a separate step.

After the tune the existing path still stops the TX tone, turns TX down, turns RX on, enables the RX clock, waits 3 ms, and calls `rom_rx_gain_force(0, 0)`.

## Phase B — PLL word

`0x63:03..05`, host 1. Forty-four successful probes left `0x63:0` at `0x17`, `0x63:3` at `0x30`, `0x62:7` at `0x03`, `0x62:12` at `0x00`, `0x65:0` at `0x63`, CKGEN bit 4 at 0, and `0x67:4` / `0x67:5` at `0x20` on both hosts. Only `0x63:4` and `0x63:5` changed. The 0.3.4 reply does not contain `0x62:1` or `0x62:5`. Four probes returned `000000`. Those are failed reads, not a tune of 0 Hz.

| Requested label | Offset called | Edge before | Edge after / word | Formula |
|-----------------|---------------|-------------|-------------------|---------|
| 2412 | 0 on 8/8 | not sampled | `306666` on 8/8 | `306666` |
| 2407 | 1 on 8/8 | `306666` on 8/8 | `303bbb` on 8/8 | `303bbb` |
| 2405 | 1 on 8/8 | `306666` on 7/8 | `302aaa` on 7/8, one `000000` | `302aaa` |
| 2402 | 1 on 8/8 | `306666` on 8/8 | `301111` on 8/8 | `301111` |

## CAP16

16380 samples. Peak means the strongest FFT bin at least 200 kHz from 0, Hann window. A `PLLCAP` immediately after `PLLPROBE` often returns `ERR incomplete`. Thirty windows did, and one 80 MS/s window returned no header. Those 31 are not spectra. Every window that returned `DATA` matched its CRC. Forty-one spectra remain. The 5-to-95 percent off-DC span stays near 15 MHz at 16 MS/s, with its midpoint near 0, including on the windows whose narrow line is more than 1000 times the median bin. That span is the floor, not the width of the line.

| State | Spectra | Repeated argmax |
|-------|---------|-----------------|
| 2412, 16 MS/s | 4 | none. Bins near +0.21, +5.77, −0.31, +5.91 MHz |
| 2407, 16 MS/s | 4 | 3 within ±0.22 MHz. One bin at −6.999756 MHz, 433 times the median bin |
| 2405, 16 MS/s | 4 | two bins within one bin of −5 MHz (RMS 13 and 30). One at +0.21 MHz. One at −7.972 MHz |
| 2402, 16 MS/s | 4 | −2.000488 MHz on 4/4, 107 to 625 times the median bin |
| 2405, 40 MS/s | 5 | −4.998779 MHz on 4/5. Fraction of Fs is −0.125 |
| 2405, 80 MS/s | 4 | −5.001221 MHz on 4/4. Fraction of Fs is −0.0625 |
| 2405, coordinator stopped, 16 MS/s | 8 | −4.999267 MHz on 7/8 and −5.000244 MHz on 1/8. RMS 9.5 to 31. The bin is 114 to 2371 times the median bin |
| 2405, flood on, 16 MS/s | 4 | −5.00 MHz on 2/4 (RMS 155) and +0.20 MHz on 2/4 |
| 2412, flood on, 16 MS/s | 4 | all four within ±0.23 MHz. Offset was not called. Word `306666` |

Bin width is 977 Hz at 16 MS/s, 2442 Hz at 40 MS/s, and 4884 Hz at 80 MS/s. −4.999267 MHz and −5.000244 MHz are the two 16 MS/s bins that straddle −5 MHz. −2.000488 MHz is the 16 MS/s bin nearest −2 MHz, 488 Hz below it.

From the repeated 2405 bin −4.999267 MHz to the repeated 2402 bin −2.000488 MHz is +2.998779 MHz. The requested label dropped by 3 MHz. The residual is 1.2 kHz, about 1.25 bins. The single 2407 bin at −6.999756 MHz is 2.000489 MHz below the 2405 bin, against a requested step of +2 MHz. It won the argmax once in four spectra.

At label 2405 the same line stays within one bin of −5 MHz at 16, 40, and 80 MS/s. Its fraction of the sample rate changes from −0.3125 to −0.125 to −0.0625. ±Fs/4 would stay at fraction 0.25, and ±Fs/2 at 0.5. This line is neither. The one 16 MS/s bin near −7.97 MHz did not repeat and is not the Nyquist bin.

## Phase D — SLZB-06, nominal channel 11

NIB channel 11, PAN 5706, nwk 0. The nominal center of that channel is 2405 MHz. That is the coordinator's channel label, not a measured carrier. The coordinator was stopped, eight windows were taken, then a broadcast flood was accepted from `tx_ok` 13 to 6225. An accept is not a MAC ACK. The −5 MHz line is in all eight stopped windows, so the flood does not create it. The flood does not move it off that bin either. The coordinator was enabled again. `zigbee.0.info.connection` was true afterwards.

The FritzBox 2.4 GHz radio was left on. Turning it off would drop the house WLAN. `SetChannel` was not called.

## What the two levels support

The offset call reproducibly replaces `306666` with the formula word of 2407, 2405, and 2402. Between 2405 and 2402 a narrow CAP16 line moves by the same 3 MHz, within one bin, and it does not stick to a fraction of the sample rate. That is relative movement of one baseband line with the requested label. It does not identify the emitter. The line is present with the Zigbee coordinator stopped. The FritzBox was not switched off, so an alias of that radio is not excluded by an on/off test. A spur that sits at a fixed baseband frequency is excluded, because the frequency moved. A spur whose offset follows the programmed word is not excluded by two labels. The requested label is not shown to be the LO frequency.

## TX — not executed

`.89` was not opened and nothing was transmitted. The two boards sit a few centimetres apart. That is coupling through the antennas, not a cable and not a defined attenuator. The order allows a transmit only into a defined attenuated conducted path. It does not allow radiation into the room, and the FritzBox and the Zigbee coordinator are both on a live channel 11. No NCO value was programmed. No conducted level was measured.

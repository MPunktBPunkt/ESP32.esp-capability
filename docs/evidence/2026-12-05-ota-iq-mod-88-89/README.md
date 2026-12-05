# OTA IQ constellations from `.89` into CAP16 on `.88`

The absolute TX frequency is not determined. The absolute TX power is not determined. A CAP16 bin is a baseband frequency. A constellation point is a complex sample after the recovery steps below.

The boards were a few centimetres apart. There was no cable and no conducted attenuator. The path under test is the air between a controlled IQ buffer on `.89` and the product CAP16 path on `.88`.

Counted run: `2026-12-05T17:22:59Z` to `2026-12-05T17:28:04Z`. Raw windows, the script, and `raw/summary.json` are in this directory.

## What was already on the boards

`.88` stayed ESP32.esp-iq `0.3.4` (sketch 1286064, MAC `68:b6:b3:29:33:9c`). `.89` started as ESP32.esp-iq `0.3.8` (sketch 1294304, MAC `68:b6:b3:2b:c5:68`, name HuProbe). The TX image is the same already-built `nco_iq_tx` image used in A-2026-165. `.89` was flashed app-only at `0x10000` after `read-mac` matched, then restored to `iq.0.3.8.esp32s3.bin`. HTTP afterwards: `.89` `0.3.8`, sketch 1294304, HuProbe, Wi-Fi connected; `.88` `0.3.4`, sketch 1286064, Wi-Fi connected. The last TX `INFO` was `run=0`. `zigbee.0.info.connection` was true before the flash and true after the restore.

## Channels before any burst

| Source | Read | Nominal center |
|--------|------|----------------|
| STA `WIFICH` on `.88` | channel 11, second channel 0, mode 1 | 2462 MHz |
| SLZB-06 NIB | channel 11, PAN 5706, nwk 0 | 2405 MHz |

Those centers are configuration, not counted carriers. The coordinator was read, then enabled again, before the flash. TX command was `CH 1`, which asks `set_chanfreq` for the channel-1 label, 2412 MHz. The IQ carrier in the buffer is 1 MHz, so the requested label sits near 2413 MHz if the sign in the air matches the buffer. The script refuses a start when channel 1 is the live WLAN channel, or when any label from 2409 through 2415 MHz is within 11 MHz of the WLAN center or within 2 MHz of the Zigbee center. None of those matched. The requested label is still not a measured carrier.

Each ON window was `START`, one `CAP16`, `STOP`. `START` returned `STARTED nco=1 play=80083200`. `STOP` returned `STOPPED`. No WLAN frame, no Zigbee frame, no BLE frame, and no sweep was commanded.

## Waveforms

UART 2000000. `CH 1`, `RATE 40`, and `NCO 1` each returned `OK`. `NCO 1` is the clear-bit flag. The frequency and the modulation are the IQ buffer.

| Item | Value |
|------|--------|
| DAC rate | 40 MS/s |
| Carrier in the buffer | 1 MHz, `cos + j sin` |
| Symbol rate | 100 kSym/s |
| Samples per symbol | 400 at the DAC, 160 at 16 MS/s |
| Symbols in the loop | 32 |
| Buffer | 12800 IQ10 words, 320 carrier cycles |
| Amplitude | 400, clip rails −512 and +511 |
| Shaping | rectangular hold, one pass |

`LOAD` returned `LOADED 12800` for the CW buffer and for each modulation. The loop is phase-continuous because 12800 samples is an integer number of 1 MHz cycles.

BPSK, QPSK, and 8-PSK stay inside ±400 and do not touch the rail. The 16-QAM outer corner is `(±3 ± j3) / 3`, magnitude `sqrt(2)`. At amplitude 400 that circle crosses the IQ10 rails. 1600 of the 12800 words have I or Q on a rail: 400 samples at +511 and 400 at −512 on each of I and Q. The EVM reference is the unclipped symbol, so that clip is part of the 16-QAM error.

### Maps

BPSK: bit `0 → +1`, bit `1 → −1`, Q = 0.

```
1 0 1 1 0 0 1 0 0 1 1 1 0 1 0 1 1 0 0 1 0 0 1 1 1 0 1 0 1 1 0 0
```

QPSK, Gray, then divided by `sqrt(2)` so the peak magnitude is 1:

| Bits | Point |
|------|--------|
| 00 | `(+1 + j) / sqrt(2)` |
| 01 | `(−1 + j) / sqrt(2)` |
| 11 | `(−1 − j) / sqrt(2)` |
| 10 | `(+1 − j) / sqrt(2)` |

```
00 01 11 10 00 11 10 01 11 00 10 01 00 11 01 10
01 00 11 01 10 11 00 10 10 10 00 11 11 01 01 11
```

QAM4 uses the same four points. It was not loaded a second time. QAM4 and this QPSK are the same constellation.

8-PSK: symbol `k → exp(j 2π k / 8)` for `k = 0…7`, natural binary, not a Gray labeling.

```
0 1 3 2 6 7 5 4 0 2 5 7 1 4 6 3 1 2 4 7 0 3 5 6 2 1 7 4 3 0 6 5
```

16-QAM: `I, Q ∈ {−3, −1, +1, +3} / 3`. Gray on each axis: `−3 = 00`, `−1 = 01`, `+1 = 11`, `+3 = 10`. The symbol byte is `(gi << 2) | gq`. The 32-symbol loop is the 16 points twice, in this order:

```
0x0 0x1 0x3 0x2 0x4 0x5 0x7 0x6 0xC 0xD 0xF 0xE 0x8 0x9 0xB 0xA
0x0 0x1 0x3 0x2 0x4 0x5 0x7 0x6 0xC 0xD 0xF 0xE 0x8 0x9 0xB 0xA
```

## RX and the decision rule

Product path: `IQ CFG 16380 6 2412`, then `CAP16 16380 6`, 16 MS/s, 16380 samples, 1023.75 µs. Header durations were 1028 or 1029 µs. Bin width is 977 Hz. Every `DATA` payload matched its CRC. An `ERR incomplete` window has no spectrum and is not counted as a constellation.

The limits below were written into the script before the air run and were not edited afterwards.

| Stage | EVM max | SER max |
|-------|---------|---------|
| BPSK | 0.45 | 0.20 |
| QPSK | 0.40 | 0.20 |
| 8-PSK | 0.35 | 0.25 |
| 16-QAM | 0.25 | 0.20 |

A stage passes when at least two ON windows meet both limits and the median ON RMS is at least twice the median OFF RMS. One such window is PARTIAL. T0 passes when at least three ON peaks lie within 15 kHz of 1 MHz, each with RMS above 50, and that ON median RMS is at least twice the OFF median. `f0` is the median of those peaks. A failed T0 would have stopped the ladder before any modulated buffer.

Recovery, in the order it ran:

1. Signed conversion. I is the first byte as int8. Q is the negation of the second byte as int8.
2. Subtract the complex mean.
3. Derotate by the T0 peak `f0`.
4. One residual from the M-th power (BPSK 2, QPSK 4, 8-PSK 8, 16-QAM 4), searched inside ±40 kHz times M, then derotate by that residual.
5. Integrate-and-dump. The sample offset, step 2, is the one with the largest mean magnitude.
6. Known 32-symbol sequence: both conjugations, every cyclic shift, one global phase from the inner product. Keep the lowest EVM.
7. A symbol decision is the nearest catalog point.

Three repeats of the 32-symbol block fit in the window, so EVM, SER, and BER use 96 symbols. The SVG scatter is the first of those three repeats after alignment.

```
EVM_rms = sqrt(mean(|r − s|²)) / sqrt(mean(|s|²))
```

`s` is the ideal symbol after the same unit-RMS scaling as `r`. Percent is `100 * EVM_rms`. Decibels are `20 log10(EVM_rms)`.

SER compares constellation points. BER uses the map above, and only after the winning shift is separated from the next inequivalent shift. A conjugation that ties a real BPSK cloud, and a 16-QAM shift of +16 (the sequence repeats), are the same alignment and are not a second hypothesis.

A residual of about 0.1 to 1.7 kHz turns the raw cloud through a large fraction of a cycle inside one 1023.75 µs window. The clusters below are the cloud after step 4, not the raw spinning plot.

## T0 — 1 MHz tone

3 of 4 ON windows returned a spectrum. 5 of 6 OFF windows did. The missing two are `ERR incomplete`.

| Window | Peak | RMS |
|--------|------|-----|
| ON 0, 2, 3 | +996337, +1002198, +1000244 Hz | 95.53, 92.64, 93.89 |
| OFF, five spectra | argmax elsewhere, including +7.20, +6.07, and +1.159 MHz | 6.82 to 24.36 |

Median ON RMS 93.89, median OFF RMS 9.72. `f0 = +1000244 Hz`, FFT bin 1024. T0 is PASS. The later stages use this `f0`.

## ON / OFF energy

| Stage | ON spectra | ON RMS, median | OFF spectra | OFF RMS, median |
|-------|------------|----------------|-------------|-----------------|
| BPSK | 3/3 | 59.48, 88.58, 77.23 → 77.23 | 3/4 | 7.01, 12.83, 8.19 → 8.19 |
| QPSK | 3/3 | 66.30, 78.36, 48.57 → 66.30 | 3/4 | 157.92, 6.89, 9.61 → 9.61 |
| 8-PSK | 3/3 | 84.01, 79.43, 75.71 → 79.43 | 3/4 | 6.88, 6.96, 7.25 → 6.96 |
| 16-QAM | 2/3 | 48.82, 50.44 → 49.63 | 3/4 | 6.65, 13.71, 6.89 → 6.89 |

The QPSK OFF window at RMS 157.92 peaks at −221734 Hz. A QPSK fit of that window has EVM 1.28 and SER 0.70. The two quiet QPSK OFF windows fit the same sequence with EVM 1.23 and 1.23. The ON peaks sit at about +1 MHz. That loud OFF window is energy at another baseband frequency.

Every counted ON window preferred the unconjugated decode.

## BPSK — PASS

Two bins, 180° apart, both occupied. Blind angular RMS inside a bin is 3.8° to 5.9°. Cluster radii on the unit-RMS cloud are 0.14 to 0.26. The next inequivalent shift has EVM 0.87 to 0.88.

| Window | EVM | SER | BER | Residual |
|--------|-----|-----|-----|----------|
| 0 | 0.1504 (15.04%, −16.45 dB) | 0/96 | 0/96 | −1381 Hz |
| 1 | 0.2435 (24.35%, −12.27 dB) | 0/96 | 0/96 | −1049 Hz |
| 2 | 0.2237 (22.37%, −13.01 dB) | 0/96 | 0/96 | −120 Hz |

I/Q means stayed inside ±0.7 counts. Variances were 1737 to 3975.

## QPSK — PASS

Four bins, 90° apart, all occupied, on every ON window. Blind angular RMS is 4.6° to 6.1° on window 0 and 0.24° to 0.44° on windows 1 and 2. The next inequivalent shift has EVM 1.056.

| Window | EVM | SER | BER | Residual |
|--------|-----|-----|-----|----------|
| 0 | 0.2034 (20.34%, −13.83 dB) | 0/96 | 0/192 | −657 Hz |
| 1 | 0.005192 (0.519%, −45.69 dB) | 0/96 | 0/192 | −1379 Hz |
| 2 | 0.007215 (0.722%, −42.83 dB) | 0/96 | 0/192 | −1659 Hz |

Windows 1 and 2 match the ideal points almost sample for sample after the recovery. Window 0 is the loose one and still decides every symbol. I/Q means stayed inside ±0.9 counts. Variances were 1160 to 3121.

QAM4 was not given its own ON/OFF run.

## 8-PSK — PASS

Eight bins, 45° apart, all occupied, on every ON window. Blind angular RMS is 6.7° to 10.4° on window 0, 1.8° to 6.1° on window 1, and 10.4° to 12.6° on window 2. Half the sector is 22.5°. Window 2 crosses into the neighbor often enough to make 14 symbol errors. The next inequivalent shift still has EVM 0.95 to 0.96, so those errors belong to that alignment.

| Window | EVM | SER | BER | Residual |
|--------|-----|-----|-----|----------|
| 0 | 0.3183 (31.83%, −9.94 dB) | 0/96 | 0/288 | −733 Hz |
| 1 | 0.1257 (12.57%, −18.02 dB) | 0/96 | 0/288 | −1122 Hz |
| 2 | 0.3266 (32.66%, −9.72 dB) | 14/96 | 25/288 | −1566 Hz |

BER uses the natural-binary index, three bits per symbol. I/Q means stayed inside ±1.2 counts. Variances were 2821 to 3567. This is the loosest constellation of the ladder. It still meets the gate that was fixed beforehand.

## 16-QAM — PASS

One ON window returned `ERR incomplete`. The other two place at least one symbol on each of the 16 grid points. Adjacent spacing on the unit-RMS grid is 0.632. Window 1 cluster radii are 0.0018 to 0.0075. Window 2 radii reach 0.16, and one of 96 symbols lands on a neighbor. A phase-only fit to the 16-point grid, without the symbol sequence, has EVM 0.0774 and 0.0991 and still occupies 16 of 16 points. The next inequivalent alignment, a conjugation, has EVM 0.620 and 0.623.

| Window | EVM | SER | BER | Residual |
|--------|-----|-----|-----|----------|
| 1 | 0.07610 (7.61%, −22.37 dB) | 0/96 | 0/384 | −1498 Hz |
| 2 | 0.1020 (10.20%, −19.83 dB) | 1/96 | 1/384 | −1597 Hz |

BER uses the per-axis Gray map, four bits per symbol. The single bit error is that one neighbor decision. I/Q means stayed inside ±0.8 counts. Variances were 1178 to 1292.

## Left unrun

RRC shaping, a symbol-rate sweep, the same constellation at a second TX carrier, and 64-QAM were not run.

## Result

**PASS** for a relative complex IQ path. `.89` produced a 1 MHz CW tone and then rectangular BPSK, QPSK, 8-PSK, and 16-QAM at 100 kSym/s. `.88` recovered two, four, eight, and sixteen occupied clusters from the CAP16 windows, with the EVM and SER in the tables. QAM4 is the same four points as the QPSK map and was not sent again.

That is `known symbols → IQ buffer → air → CAP16 → constellation`. It does not assign the channel-1 label an absolute hertz value, and it does not assign the burst a power. No dBm, EIRP, WLAN frame, Zigbee frame, BLE frame, or standards receiver is claimed.

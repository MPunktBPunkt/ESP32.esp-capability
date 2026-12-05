# A-2026-167 — limits of the relative OTA IQ path

A-2026-166 showed that `.89` can put BPSK, QPSK, 8-PSK, and 16-QAM into CAP16 on `.88`. This run asks how fast, how clean, and how robust that same path is. It does not measure the absolute RF frequency or the TX power.

Counted run: `2026-12-05T17:55:29Z` to `2026-12-05T18:12:08Z`. The script, the CAP16 files, and `raw/summary.json` are in this directory.

## What the code already did

The TX image, the 12800-word IQ10 buffer, the maps, and the demod are the A-2026-166 ones. No firmware change.

The demod removes the mean, derotates by a reference, then searches one M-power line inside ±40 kHz and removes it. Timing is integrate-and-dump at the offset with the largest mean magnitude. The symbol decision is the nearest catalog point after a known-sequence shift and one global phase. Both conjugations are tried. That carrier search and that timing search are evaluation code. They are not a phase locked loop, and they are not assumed from the transmitter.

The baseline reference was the commanded 1 MHz. Every later point used the median FFT peak of the three baseline ON windows, +1,027,595 Hz. `residual_hz` in the summary is relative to the reference that point used. The corrected tone is reference plus residual. On the windows that decide, that sum sits within a few kilohertz of 1 MHz. The raw FFT peak of a wide QPSK spectrum does not.

A point is called stable only if at least two ON windows have EVM at or under the A-2026-166 limit (QPSK 0.40, 8-PSK 0.35, 16-QAM 0.25) and SER at or under 0.02, and the median ON RMS is at least twice the median OFF RMS. Those lines were fixed before the air run. SER 0.02 is the stability line for this audit. The A-2026-166 discovery line of 0.20 is not reused as "stable".

Open-loop EVM, with the residual left in place, is about 1.0 to 1.4 on the same bytes that decide after the correction. The clusters are a product of that correction.

## Boards

`.88` stayed esp-iq 0.3.4, sketch 1286064, MAC `68:b6:b3:29:33:9c`. `.89` was flashed app-only with the existing `nco_iq_tx` image and restored to esp-iq 0.3.8, sketch 1294304, HuProbe. HTTP afterwards matches that. The last TX `INFO` was `run=0`. WLAN stayed channel 11, 2462 MHz. Zigbee stayed channel 11, PAN 5706, and `zigbee.0.info.connection` was true before the flash and after the restore. The boards were a few centimetres apart. No cable.

TX was `CH 1`, `RATE 40`, `NCO 1`. The buffer is 12800 words, 40 MS/s, amplitude 400 unless a point says otherwise. CAP16 is `IQ CFG 16380 6 2412`, 16 MS/s, 16380 samples, 1023.75 µs. Every `DATA` payload matched its CRC. `ERR incomplete` is not a spectrum.

## 1. QPSK symbol rate

Rectangular QPSK, amplitude 400, commanded tone 1 MHz. Four clusters on every spectrum below.

| Rate | RX samples/symbol | ON spectra | EVM | SER | Stable under the full rule |
|------|-------------------|------------|-----|-----|----------------------------|
| 50 kSym/s | 320 | 3/3 | 0.093, 0.148, 0.004 | 0/48, 0/48, 0/48 | yes |
| 100 kSym/s | 160 | 3/3 | 0.253, 0.009, 0.115 | 0/96 each | yes, this is the baseline |
| 250 kSym/s | 64 | 3/3 | 0.016, 0.007, 0.012 | 0/240 each | yes |
| 500 kSym/s | 32 | 3/3 | 0.250, 0.020, 0.025 | 6/480, 0/480, 0/480 | yes |
| 1 MSym/s | 16 | 2/3 | 0.055, 0.072 | 0/960, 0/960 | no |

At 1 MSym/s the two spectra meet the EVM and SER lines. The OFF windows and one ON window returned `ERR incomplete`, so the energy rule has no OFF RMS and the precommitted word is not stable. The highest rate that met the full rule is 500 kSym/s. 1 MSym/s was not a constellation failure, and it was not tested above that.

The 90% lobe around the peak is about 0.38 MHz at 250 kSym/s, 0.86 to 0.92 MHz at 500 kSym/s, and 1.56 to 1.59 MHz at 1 MSym/s. At 50 and 100 kSym/s the same measurement scatters from 0.13 to 0.69 MHz.

## 2. 16-QAM symbol rate

No rate met the full rule. Amplitude 400 still clips 1600 of 12800 words, as in A-2026-166.

| Rate | ON spectra | Best window | Other windows |
|------|------------|-------------|---------------|
| 50 kSym/s | 3/3 | EVM 0.194, SER 2/48, 16 points | EVM 1.25 and 1.35, SER 48/48 and 45/48 |
| 100 kSym/s | 2/3 | EVM 0.223 and 0.235, SER 9/96 both, 16 points | no third spectrum |
| 250 kSym/s | 2/3 | EVM 0.393, SER 27/240 | EVM 1.39, SER 223/240, and no OFF spectrum |
| 500 kSym/s | 2/3 | EVM 0.397, SER 60/480 | EVM 1.40, SER 438/480 |
| 1 MSym/s | 3/3 | EVM 0.084, SER 0/960, 16 points | EVM 1.30 and 1.12, SER 836/960 and 731/960 |

The maximum stable 16-QAM rate under this rule is none. The 100 kSym/s pair is the useful comparison with A-2026-166, which had SER 0/96 and 1/96. Here both spectra still occupy all 16 points, and both miss 9 of 96 symbols. A second demod of those same bytes, referenced to 1 MHz and to the A-2026-166 CW bin, produces the same EVM and the same SER. The carrier line on those two windows is within 1.5 kHz of 1 MHz. The extra symbol errors are not a missed search bin. Their cause is NOT_PROVEN.

## 3. 8-PSK

| Rate | ON spectra | EVM and SER |
|------|------------|-------------|
| 50 kSym/s | 2 | 0.005 and 0.004, SER 0/48, eight bins |
| 100 kSym/s | 3 of 4 | 1.13 SER 75/96, 1.21 SER 79/96, and 0.007 SER 0/96 |
| 250 kSym/s | 3 | 0.016, 0.008, 0.011, SER 0/240 |
| 500 kSym/s | 3 | 1.38 SER 414/480, 1.17 SER 384/480, and 0.032 SER 0/480 |

The clean windows have the corrected tone within about 1 kHz of 999 kHz and a cluster radius under 0.04. The bad windows have the M-power search 36 to 38 kHz away from 1 MHz, on the edge of the ±40 kHz window, and a radius of 0.24 to 0.32. Of the symbol errors in those bad windows, 31% to 56% are a one-bin neighbor. The rest are not.

INFERENCE: in this run the 8-PSK failures follow a missed carrier line, not the symbol rate. At 50 and 250 kSym/s every spectrum is cleaner than the A-2026-166 windows. A phase-noise, timing, or amplitude cause for the single A-2026-166 window with 14/96 errors is NOT_PROVEN.

## 4. RRC against rectangular

QPSK, 100 kSym/s, amplitude number 400. Rectangular multiplies the unit-magnitude symbol by 400. RRC is scaled so the peak I or Q sample equals 400, because the filter gain is otherwise arbitrary. Buffer RMS is then 400 rectangular, 286 at α=0.35, and 294 at α=0.50.

| Shape | EVM | SER | Corrected tone |
|-------|-----|-----|----------------|
| Rectangular baseline | 0.253, 0.009, 0.115 | 0/96 | within a few kHz of 1 MHz |
| RRC α=0.35 | 1.33, 1.34, 1.33 | 66/96, 71/96, 66/96 | about +23 kHz, the search did not sit on 1 MHz |
| RRC α=0.50 | 0.328, 0.344, 0.336 | 0/96 | on the 1 MHz line |

α=0.50 meets the gate. Its EVM is about 0.33 against a rectangular window that reached 0.009 on the same day. α=0.35 does not decide. The three α=0.35 lobes and the three α=0.50 lobes are all 0.79 to 0.81 MHz. The three rectangular baseline lobes are 0.49, 0.18, and 0.19 MHz. A claim that RRC improved the constellation, or that it shows the expected bandwidth, is NOT_PROVEN. The measured difference is that α=0.50 decides and α=0.35 does not.

## 5. Commanded tone offset

QPSK, 100 kSym/s, amplitude 400. The buffer tone steps by 3125 Hz, so +10 kHz is not an integer number of cycles in 12800 words and was not sent. The neighbours are ±12.5, ±25, and ±50 kHz.

With the residual left in place, EVM is about 1.2 to 1.3. The constellation rotates. After the ±40 kHz M-power correction:

| Commanded step | Applied correction from the 1,027,595 Hz reference | SER | EVM |
|----------------|-----------------------------------------------------|-----|-----|
| +12.5 kHz | −16.2 kHz | 0/96 | 0.309, 0.271 |
| +25 kHz | −3.7 kHz | 0/96 | 0.215, 0.253 |
| +50 kHz | +21.2 and +21.3 kHz | 0/96 | 0.235, 0.005 |
| −25 kHz | about 0, while the ±80 kHz measurement sees −53.7 kHz | 62/96, 67/96 | 1.26, 1.35 |
| −50 kHz | −16.8 and −3.9 kHz, while the ±80 kHz measurement sees −78.8 kHz | 69/96, 56/96 | 1.24, 1.02 |

A positive step that stays inside the ±40 kHz corrector still decides. A negative step whose 4th-power line falls outside that window is visible to the wider measurement and is not removed. The symbols then fail. This is the appearance of a controlled buffer-frequency offset in this CAP16 chain. It is not a calibrated carrier-frequency offset of the RF carrier.

## 6. TX amplitude

QPSK at 100 kSym/s. Buffer RMS tracks the amplitude number: 400, 300, 200, 100, 50. On the windows whose carrier line is found, SER is 0 from 400 down to 50. EVM on those windows runs from 0.006 to 0.38. The amplitude-100 point is not stable under the full rule because the median ON RMS is 13.9 and the median OFF RMS is 18.8. One of its three windows also missed the carrier line.

16-QAM from 300 down to 50 does not clip. SER stays above 0.02 on every spectrum. At amplitude 300 the three windows have SER 13/96, 6/96, and 10/96 with all 16 points occupied. Dropping the amplitude until the IQ10 rail is clear does not restore the A-2026-166 error rate. This is a relative amplitude curve. It is not an SNR, a dBm figure, or a path loss.

## 7. 64-QAM

NOT_EXECUTED. Two separate reasons. A 100 kSym/s loop needs 400 samples per symbol, so 64 symbols need 25600 words. The loader accepts 256 to 16128 words, a multiple of 256. The largest legal 1 MHz buffer holds 32 symbols. The phase-7 gate also required 16-QAM to be stable at 250 kSym/s. It was not. No 64-QAM buffer was loaded.

## 8. What is the path, and what is the evaluator

The mapper, the rectangular or RRC samples, the IQ10 buffer, and the air into CAP16 are the path. The signed decode, the choice of reference frequency, the ±40 kHz M-power search, the integrate-and-dump clock, and the known-sequence alignment are the evaluator. Open-loop EVM near 1.2 on bytes that decide after the search shows that the clusters are not in the raw window. A search that misses the 1 MHz line accounts for the bad 8-PSK windows and for the negative tone steps. It does not account for the 16-QAM spectra whose line is already within 1.5 kHz of 1 MHz and which still miss 9 of 96 symbols.

## Left unrun

A spatial distance series was not part of this order. 64-QAM was not sent. No new carrier-recovery loop was added.

## Result

QPSK on this path decides at every tested rate from 50 kSym/s through 1 MSym/s. The full OFF/ON rule holds through 500 kSym/s. 16-QAM does not repeat the A-2026-166 symbol-error rate at any tested rate, including the original 100 kSym/s point. 8-PSK is clean at 50 and 250 kSym/s and fails in this run when the carrier search misses. RRC α=0.50 decides and α=0.35 does not. A commanded positive tone step that the existing corrector can see still decides. The negative steps outside that window do not. QPSK symbol decisions survive an amplitude number of 50. Absolute RF frequency, LO frequency, TX power, EIRP, path loss, and SNR remain UNKNOWN.

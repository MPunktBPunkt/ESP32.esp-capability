# Relative RX detection against a controlled TX IQ amplitude

A-2026-168. `.89` sent a 1 MHz IQ tone. `.88` recorded product CAP16. The ON/OFF label was saved before the first `START` and was not an argument of the detector. No absolute dBm is assigned.

The two boards were a few centimetres apart. WLAN stayed on channel 11 at 2462 MHz. Zigbee stayed on channel 11, PAN 5706, nominal 2405 MHz. `.88` stayed esp-iq 0.3.4. `.89` was restored to esp-iq 0.3.8.

## Setup

| Item | Value |
|------|--------|
| Run | 2026-12-05T21:16:38Z to 2026-12-05T23:11:51Z |
| RX | CAP16, `IQ CFG 16380 6 2412`, 16 MS/s, 16380 samples |
| TX | Existing `nco_iq_tx` image, CH 1, 40 MS/s, NCO flag 1, 12800 words |
| Tone | 1 MHz, integer cycles, amplitudes 400, 300, 200, 150, 100, 75, 50, 30, 20, 15, 10, 7, 5, 3, 2, 1 |
| Sequence | 25 ON and 25 OFF, shuffled, seed 2026168, same sequence at every amplitude |
| Repeat | Seed 2026169, amplitudes 30 and 20, threshold frozen from run 1 |
| Counted windows | 800 in run 1, 100 in run 2. Eighteen invalid payloads were excluded and were not counted as misses |

Stock detectors are the host classes in `esp-iq` `host/analyzer/trigger/conditions.py`, called with their defaults. POWER is a 256-sample RMS against 40. IQ is a 128-sample magnitude against 60. BAND is the ±2 MHz fraction against 0.15, with the in-band peak at or above −15 dBFS. PEAK is a 1024-sample RMS against 15, and it ignores its stored −6 dBFS field. The class boolean and the numpy score agreed on all 800 run-1 windows.

QPSK and a distance sweep were not run.

## What the captures contain

ON median RMS does not fall with the TX amplitude.

| TX amplitude | ON median RMS | ON median POWER score | ON median peak | ON median correlation |
|-------------:|---------------:|----------------------:|---------------:|----------------------:|
| 400 | 87.3 | 106.1 | 999 kHz | 44.8 |
| 300 | 78.5 | 98.2 | 1000 kHz | 32.9 |
| 200 | 74.2 | 91.9 | 1000 kHz | 25.6 |
| 150 | 70.1 | 88.6 | 1001 kHz | 18.8 |
| 100 | 65.2 | 85.6 | 783 kHz | 4.9 |
| 75 | 67.5 | 83.8 | 727 kHz | 6.9 |
| 50 | 69.0 | 85.4 | 787 kHz | 18.2 |
| 30 | 64.5 | 80.7 | 860 kHz | 15.7 |
| 20 | 61.1 | 77.7 | 1074 kHz | 12.7 |
| 15 | 60.7 | 76.5 | 1074 kHz | 12.5 |
| 10 | 58.9 | 75.4 | 1074 kHz | 12.0 |
| 7 | 57.1 | 71.0 | 1002 kHz | 38.5 |
| 5 | 55.4 | 74.0 | 1002 kHz | 34.6 |
| 3 | 58.5 | 72.9 | 1002 kHz | 36.1 |
| 2 | 60.8 | 79.9 | 1002 kHz | 33.8 |
| 1 | 78.6 | 94.6 | 1002 kHz | 37.4 |

OFF median RMS stays between 6.8 and 9.5. No counted OFF window had its strongest bin within 20 kHz of 1 MHz. The last quarter of the OFF windows has 1.04 times the RMS of the first quarter, and 1.11 times the spectral floor. The floor did not drift in a way that moves the threshold.

Three OFF windows are a separate population. Their POWER score is 180.3 and their RMS is 151 to 155. The peaks are −205 kHz, −205 kHz, and +205 kHz, at amplitudes 50, 15, and 3. They are louder than every ON median in the sweep.

## Stock detectors

Over the 400 ON and 400 OFF windows of run 1:

| Detector | TP | FN | FP | TN | Pd | Pfa |
|----------|---:|---:|---:|---:|---:|----:|
| POWER, RMS 40 | 400 | 0 | 62 | 338 | 1.00 | 0.155 |
| PEAK, RMS 15 | 376 | 24 | 76 | 324 | 0.94 | 0.190 |
| BAND, fraction 0.15 | 400 | 0 | 397 | 3 | 1.00 | 0.9925 |
| IQ, magnitude 60 | 400 | 0 | 109 | 291 | 1.00 | 0.2725 |

POWER, BAND, and IQ fire on every counted ON window, including TX amplitude 1. PEAK misses 24 of the 25 ON windows at amplitude 1. Those windows are saturated: the short FFT peak is DC, so the PEAK rule skips them, while the full-window peak is still near 1.003 MHz.

None of the four stock thresholds has a false-alarm rate at or under 1 %. BAND fires on nearly every OFF window because a large share of the laboratory spectrum already sits inside ±2 MHz.

## Swept POWER threshold

Pfa is pooled over all 400 OFF windows. Pd is per amplitude. The grid was fixed before the run.

POWER score 80 is the operating point that the precommitted rule selected: pooled Pfa is 3/400 = 0.0075, and run 1 has Pd 25/25 from amplitude 400 through 30. The same threshold has Pd 0/25 from 20 through 3, 10/25 at amplitude 2, and 22/25 at amplitude 1. Score 60 has Pfa 17/400 = 0.0425. Score 100 still has the same three false alarms and keeps Pd 25/25 only at amplitude 400.

The step from amplitude 30 to 20 is real in this score, and it is not a sensitivity cliff. Amplitude 1 has a higher POWER score than amplitude 20. TX amplitude does not order the CAP16 level.

## Repeat

The threshold stayed at 80. The second sequence used seed 2026169.

| Amplitude | ON detected | OFF false alarms | Pd | Pfa |
|----------:|------------:|-----------------:|---:|----:|
| 30 | 24/25 | 0/25 | 0.96 | 0 |
| 20 | 0/25 | 2/25 | 0 | 0.08 |

Run 1 at these two amplitudes was 25/25 and 0/25. The direction repeats. The 25/25 result does not. With 25 ON windows, 24/25 is 96 % and does not meet 99 %.

## Correlation reference

The reference correlates the capture with a complex exponential within ±5 kHz of 1 MHz. It is not a product detector. At absolute correlation 5 it has 0 false alarms in 400 OFF windows. Pd is 25/25 except 10/25 at amplitude 100, where the strongest bin has moved to 783 kHz and left the search. At correlation 20 the middle amplitudes drop out and amplitudes 7 through 1 come back, because the bin has returned to about 1.002 MHz. That is the search window, not a weaker tone becoming easier to see. The captures at amplitude 1 still have median RMS 78.6.

## Adaptive rule

A causal threshold of k times the median of up to eight previous OFF scores does not improve on the fixed score of 80. At k = 12 the pooled Pfa is 0.0076 and the detections collapse. At k = 8 the Pfa is 0.013 and Pd is already uneven at the high amplitudes.

## Answers

1. At the stock POWER threshold, Pd is 25/25 at every tested TX amplitude. At POWER score 80, run 1 Pd is 25/25 from 400 through 30 and is not monotone below that.
2. Stock POWER Pfa is 62/400. At score 80 it is 3/400, and those three OFF windows are louder than the test tone.
3. Of the four existing detectors, POWER has the best Pd/Pfa. BAND does not separate the tone from the laboratory floor.
4. Score 80 is the lowest precommitted POWER threshold with pooled Pfa at or under 1 % and Pd 25/25 on the upper amplitudes. It is an operating point, not a sensitivity limit.
5. The OFF floor moves by about 4 % in RMS from the first quarter of the run to the last. Three OFF bursts sit far above that floor.
6. Run 1 meets Pd 25/25 and Pfa 3/400 at score 80 for amplitudes 30 and above. The repeat at amplitude 30 is 24/25. The 99 % figure does not reproduce.
7. POWER rejects more OFF windows than PEAK or IQ and still sees every ON window at its stock threshold. BAND accepts almost every OFF window. PEAK rejects saturated ON windows whose short FFT peak is DC.
8. The ON median POWER score stays between 71 and 106. The OFF median is 9.4 and the OFF 90th percentile is 50. The three loud OFF windows reach 180, above the ON scores. The median gap is large. The tail gap is not.
9. The adaptive rule tested here does not beat the fixed score.
10. The correlation reference has zero false alarms at a low threshold because it ignores energy outside 1 MHz ± 5 kHz. It misses the tone when the strongest bin leaves that window. It is not a lower amplitude limit.
11. The tone does not disappear into the CAP16 floor. The lowest ON median RMS is 55, against an OFF median near 7. The energy detectors are limited by laboratory bursts that are louder than the tone, and by a RX level that does not follow the TX amplitude.
12. Amplitude 30 stays mostly above score 80 on both runs, and amplitude 20 stays below it. One ON window of the second run at amplitude 30 falls short.

A reproducible single relative detection threshold was not found. The CAP16 level is not monotone in the TX IQ amplitude, and amplitude 1 is received about as strongly as amplitude 300.

Plots: `plots/pd_stock.svg`, `plots/pfa_stock.svg`, and one ROC per score in `plots/roc_*.svg`. Rows and the ground-truth sequences are in `raw/`. The curves are in `results/curves.json`.

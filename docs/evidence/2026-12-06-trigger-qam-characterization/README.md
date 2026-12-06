# A-2026-172 — trigger separation and synchronized 16-QAM

Counted run: `2026-12-06T10:22:45Z` to `2026-12-06T11:52:47Z`. The script is `scripts/char172.py`. Scores are in `raw/rows.jsonl`. The rollup is `results/summary.json`.

`.88` stayed esp-iq 0.3.4, sketch 1286064, MAC `68:b6:b3:29:33:9c`. `.89` was flashed app-only with the existing `nco_iq_tx` image and restored to esp-iq 0.3.8, sketch 1294304, HuProbe. HTTP afterwards matches that. The last TX `INFO` was `run=0`. WLAN stayed channel 11 at 2462 MHz. Zigbee stayed channel 11, PAN 5706, and `zigbee.0.info.connection` was true before the flash and after the restore.

TX was `CH 1`, `RATE 40`, `NCO 1`. The carrier is a 1 MHz tone in the IQ buffer, not the NCO flag. CAP16 is `IQ CFG 16380 6 2412`, 16 MS/s, 16380 samples, 1023.75 µs. Each ON is `START`, one CAP16, `STOP`. Each OFF is a CAP16 with TX stopped. An incomplete capture was retried once and then excluded. It is not a miss. Absolute RF frequency, TX power, and dBm were not measured.

The four triggers are the host classes in esp-iq `host/analyzer/trigger/conditions.py`. They score one window. There is no freeze-on-trigger, and the delay from `START` to the snapshot is the STA wait inside CAP16. Trigger latency against the TX edge is NOT_MEASURABLE. What is measured is the sample index of the first hit inside the window.

## What was separated

Detection is the class boolean at its default threshold. Localization is a separate check: the first POWER hit is in the first quarter of the window and at least half of the 256-sample hops are above RMS 40. Capture quality is the demodulation, and it was run only at full amplitude.

The logged diagnosis tag `sync` on several 16-QAM windows is not a sync failure. `train_ser` of 0 is treated as missing by a boolean in the script, so the tag fires even when every training symbol is correct. The table below uses the training error count, the correlation, the carrier, and the int8 rail fraction.

## Default triggers at full amplitude

Full amplitude is a peak `|I|` or `|Q|` sample of 400. The buffer has no IQ10 rail hit. Defaults are POWER RMS 40, PEAK RMS 15, BAND fraction 0.15, and IQ magnitude 60.

| Signal | Valid ON/OFF | ON/OFF RMS | POWER Pd | POWER Pfa | PEAK Pd | PEAK Pfa | BAND Pd | BAND Pfa | IQ Pd | IQ Pfa | POWER localized |
|--------|-------------:|-----------:|---------:|----------:|--------:|---------:|--------:|---------:|------:|-------:|----------------:|
| CW | 19/20 | 90.5 / 10.5 | 19/19 | 8/20 | 19/19 | 9/20 | 19/19 | 20/20 | 19/19 | 13/20 | 19/19 |
| BPSK | 19/19 | 72.2 / 6.9 | 19/19 | 5/19 | 19/19 | 5/19 | 19/19 | 19/19 | 18/19 | 7/19 | 19/19 |
| QPSK | 20/20 | 70.8 / 8.0 | 20/20 | 4/20 | 20/20 | 6/20 | 20/20 | 20/20 | 16/20 | 10/20 | 20/20 |
| 8-PSK | 20/18 | 62.0 / 16.6 | 20/20 | 8/18 | 20/20 | 9/18 | 20/20 | 18/18 | 15/20 | 9/18 | 20/20 |
| 16-QAM | 20/20 | 54.7 / 9.2 | 20/20 | 8/20 | 20/20 | 8/20 | 20/20 | 20/20 | 15/20 | 10/20 | 12/20 |

All five waveforms are detected. The false-alarm rate is the laboratory floor, and it does not depend on which constellation was loaded. BAND fires on essentially every OFF window. IQ misses some ON windows. POWER and PEAK see every full-amplitude ON window and still accept a large minority of OFF windows. The first POWER hit at this amplitude is near the start of the window, except for 16-QAM, where 8 of the 20 detections are not in that early, filled-window sense.

## Amplitude

CW and QPSK were repeated at 50, 25, 10, 5, 2, and 1 percent of 400, with 20 ON and 20 OFF. CW ON median RMS stays between 56 and 90 all the way to 1 percent and is not monotone. OFF median RMS stays near 7 to 10. POWER still detects 20/20 CW ON windows at 1 percent. QPSK ON median RMS falls to 29 at 25 percent, and POWER detection falls to 14/20 at 1 percent. Below 50 percent the QPSK POWER hit moves from the first hops to several thousand samples into the window, so detection and localization come apart.

A threshold was chosen on the first half of the QPSK 100 percent windows and scored on the second half.

| Trigger | Threshold | Held-out Pd | Held-out Pfa |
|---------|----------:|------------:|-------------:|
| POWER | 70 | 9/10 | 0/10 |
| PEAK | 60 | 9/10 | 0/10 |
| IQ | 180 | 9/10 | 0/10 |
| BAND | 0.70 | 10/10 | 2/10 |

POWER, PEAK, and IQ tie on that split. BAND does not. The tie is one operating point for loud QPSK. It is not a threshold that tracks TX amplitude, and N=10 on the held-out half is a wide interval.

## Synchronized demodulation

The frame is 4 BPSK preamble symbols, 12 known QPSK training symbols, and 16 payload symbols. The same training sequence is used for QPSK and 16-QAM. The payload of the 16-QAM frame is the full 16-point alphabet. The receiver removes the mean, estimates the carrier over ±1 MHz with a fourth-power line, searches symbol timing, aligns the known training sequence, and removes one gain and one phase. The ±40 kHz span is recorded. On the plotted 16-QAM window it agrees with the wide estimate, so it was not a second correction.

Host loopback of both aired buffers, including an extra 20 kHz, had SER 0. The 16-QAM buffer peaks at 400, has 0 samples on the IQ10 rail, and the smallest distance between distinct symbol centers is 95 counts. That is not an IQ10 quantization limit. The logged minimum distance near zero is the distance between repeated copies of the same symbol.

QPSK at 100 kSym/s, four ON windows, training errors 0 on each:

| Window | Payload | EVM | Carrier | RX samples at ±127 | RMS |
|--------|---------|----:|--------:|-------------------:|----:|
| 0 | 0/48 | 0.296 | 1,002,072 Hz | 0.077 | 86.6 |
| 1 | 0/32 | 0.005 | 1,000,304 Hz | 0 | 48.8 |
| 2 | 0/48 | 0.280 | 999,533 Hz | 0.077 | 82.5 |
| 3 | 0/32 | 0.004 | 999,289 Hz | 0 | 74.7 |

Both OFF windows stayed unlocked, with correlation 0.75 and 0.78, no frames, and RMS near 7. QPSK symbol decisions hold. The two large EVM values are the two windows that hit the CAP16 int8 rails.

16-QAM at 100 kSym/s, five ON windows, training errors 0 on each, all 16 decision bins occupied:

| Window | Payload | EVM | Carrier | Correlation | RX samples at ±127 | RMS |
|--------|---------|----:|--------:|------------:|-------------------:|----:|
| 0 | 6/48 | 0.250 | 999,784 Hz | 0.9999 | 0.043 | 56.0 |
| 1 | 3/32 | 0.175 | 999,601 Hz | 0.9838 | 0.010 | 46.6 |
| 2 | 12/32 | 0.346 | 999,509 Hz | 0.9505 | 0.096 | 73.6 |
| 3 | 2/32 | 0.250 | 999,530 Hz | 0.9996 | 0.050 | 66.3 |
| 4 | 0/32 | 0.089 | 999,703 Hz | 0.9998 | 0 | 35.4 |

The precommitted gate asked for two windows at SER ≤ 0.02 and EVM ≤ 0.25. One window met it. 64-QAM was not sent. 256-QAM and 1024-QAM were not sent.

Window 4 is the plotted capture, `69486ecb82216216.cap16`.

| Step | Value |
|------|------:|
| Carrier estimate | 999,703 Hz, wide fourth-power, direct IQ |
| Carrier correction | 999,703 Hz |
| Residual after that estimate | 0 Hz |
| ±40 kHz estimate on this window | 999,703 Hz |
| Symbol rate | 100 kSym/s |
| Samples per symbol | 160 |
| Timing offset | 77.0 samples |
| Training length | 12 |
| Preamble length | 4 |
| Frame start | symbol 42, sample 6797 |
| Phase correction | −2.703 rad |
| Amplitude normalization | 35.95 |
| Training EVM | 0.011 |
| Payload EVM | 0.089 |
| Payload SER | 0/32 |

The raw plot is that same capture after the carrier correction and a timing offset chosen by symbol magnitude, with no training phase or amplitude removal. Those points do not sit on the 16 ideals. The synchronized plot does. The spectrum of that same capture has its 90 percent power from 0.918 MHz to 1.077 MHz. The strongest bin is at 1.021 MHz. The carrier mark is the 999.7 kHz correction, not that bin.

The two OFF 16-QAM windows have RMS 6.7 and 6.8. A correlation near 0.75 produced a false frame and SER 0.88 and 1.0. The fitted amplitude was about 0.4, against about 36 on the ON window. They are not locks.

## Where the 16-QAM errors come from

The carrier on every ON window is within about 500 Hz of 999.5 kHz, the training correlation is at least 0.95, and the training SER is 0. A missed carrier search does not explain the payload errors. I and Q variances stay within 7 percent of each other. The TX buffer does not clip and its smallest 16-QAM step is 95 IQ10 counts. The payload SER rises with the fraction of CAP16 samples on the int8 rails: 0 at no rail hits, 12/32 at 9.6 percent. The clean window is also the quietest, RMS 35. The failure mode in this run is RX clipping and the remaining scatter, not the TX word and not the training lock.

## Result

| Function | Result |
|----------|--------|
| POWER trigger | MEASURED. Default Pd is 1 at full amplitude and Pfa is 0.2 to 0.4. Held-out threshold 70 on loud QPSK is Pd 0.9 and Pfa 0. |
| PEAK trigger | MEASURED. Same pattern. Held-out threshold 60 is Pd 0.9 and Pfa 0. |
| BAND trigger | MEASURED. Default Pfa is 1. It does not separate the tone from the laboratory floor. |
| IQ trigger | MEASURED. It misses some ON windows. Held-out threshold 180 is Pd 0.9 and Pfa 0. |
| Best threshold | POWER 70, PEAK 60, and IQ 180 tie on the held-out half of QPSK at 100 percent. |
| Best Pd | 0.90 at Pfa 0 on that split. BAND reaches 1.0 only with Pfa 0.2. |
| Best Pfa | 0 on that split, for POWER, PEAK, and IQ. |
| QPSK synchronized | PROVEN for symbol decisions at 100 kSym/s, 4/4 SER 0. EVM is 0.004 to 0.005 on two windows and about 0.28 on the two windows that hit the int8 rails. |
| 16-QAM synchronized | PARTIAL. Training locks on all five windows. One window is SER 0/32 and EVM 0.089 with all 16 points. The gate asked for two. |
| 16-QAM spectrum | MEASURED, same capture as the constellation. |
| 16-QAM constellation | MEASURED. Raw is not the grid. Synchronized is the grid on that one window. |
| 64-QAM | NOT_EXECUTED |
| 64-QAM maximum stable rate | NOT_EXECUTED |
| 256-QAM | NOT_EXECUTED |
| 1024-QAM | NOT_EXECUTED |

| Modulation | This run |
|------------|----------|
| CW | PROVEN, as a controlled CAP16 tone |
| BPSK | not demodulated here; the earlier cluster result stands |
| QPSK | PROVEN at 100 kSym/s after training sync |
| 4-QAM | not retested; same points as QPSK |
| 8-PSK | trigger source only; the earlier cluster result stands |
| 16-QAM | PARTIAL after training sync |
| 64-QAM | NOT_EXECUTED |
| 256-QAM | NOT_EXECUTED |
| 1024-QAM | NOT_EXECUTED |

The default triggers do not reliably separate a known transmission from the laboratory background. A higher POWER, PEAK, or IQ threshold can, for loud QPSK, on a ten-window held-out split. BAND cannot. The CAP16 level does not follow the TX amplitude.

With the training sequence, QPSK decides. 16-QAM locks and still makes payload errors on four of five windows. Those errors line up with int8 clipping in the capture. They do not line up with a missed carrier, with IQ10 clipping, or with a failure of the training alignment. 64-QAM was not put on the air, so the order at which this path stops is not known from this run.

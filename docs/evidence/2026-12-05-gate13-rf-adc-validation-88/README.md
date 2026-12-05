# Gate 13 on `.88` — 2026-12-05

Not run. Gate 12 did not deliver a reproducible sample buffer, so the format, rate, FFT, and RF-sensitivity work in this gate has no input.

Gate 12 ran the existing 256-word dump three times on `.88`. The done bit was set and every marker was replaced. Capture A is the single word `046fcbcc`. Capture C is the single word `04680600`. Capture B has 230 distinct words. Those three buffers are not one repeated texture. A second identical capture did not produce the same kind of data.

No further image was flashed for this gate. `.88` stayed on the iq `0.3.4` restore from Gate 12. `.89` was not opened. No new audit. A-2026-152 remains the measurement.

The raw words are `docs/evidence/2026-12-04-gate-rf-adc-capture-run-88/raw-capture.bin`. This directory does not add a transformed capture.

## Bericht

```
RAW RF-ADC CAPTURE:                 NOT_PROVEN
SAMPLE FORMAT:                      not determined
I/Q:                                UNKNOWN
SAMPLE RATE:                        NOT_TESTED
RF SENSITIVITY:                     NOT_PROVEN
FFT:                                NOT_AVAILABLE
CAP16 CROSS-CHECK:                  NOT_TESTED
ABSOLUTE RF FREQUENCY:              UNKNOWN
ABSOLUTE POWER:                     UNKNOWN
HIGHEST PROVEN DIGITAL RF SAMPLE POINT:
                                    unchanged. Prior CAP16 stays in A-2026-127.
NEXT BLOCKING GAP:                  the 256-word buffer is not a reproducible sample stream, so packing, rate, and RF sensitivity have nothing stable to measure.
```

| Property | Result | Status |
|----------|--------|--------|
| Capture engine completion | three done reads of `80040100` in Gate 12 | FACT, A-2026-152. Not a new Gate 13 measurement |
| SRAM destination filled | 256 markers replaced, three times | FACT, A-2026-152 |
| Sample width | — | NOT_TESTED |
| I position | — | UNKNOWN |
| Q position | — | UNKNOWN |
| Signedness | — | UNKNOWN |
| Bytes/sample | 4 bytes stored per word. Sample packing not identified | UNKNOWN |
| 16 MS/s | rate code 6 not run | NOT_TESTED |
| 40 MS/s | rate code 1 not run | NOT_TESTED |
| 80 MS/s | rate code 0 was configured. The 7–8 µs poll is not Fs | NOT_TESTED |
| RF sensitivity | no quiet-versus-traffic pair | NOT_PROVEN |
| I/Q statistics | — | NOT_TESTED |
| FFT | — | NOT_AVAILABLE |
| absolute RF Hz | — | UNKNOWN |
| absolute dBm | — | UNKNOWN |

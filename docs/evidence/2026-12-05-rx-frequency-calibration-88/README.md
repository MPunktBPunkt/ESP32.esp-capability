# RX frequency chain — relative only

The absolute RX frequency is not determined. No signal generator was on the bench. The RTL2838 / R820T dongle did not lock its tuner PLL, and `rtl_power` over 2390–2430 MHz raised SIGFPE, so it is not a frequency reference. `external_rf_hz` is UNKNOWN in every row. The SLZB-06 was used only as a commanded channel-11 transmitter (NIB channel 11, PAN 5706, nominal center 2405 MHz). That nominal center is not a measured carrier.

`.88` stayed on ESP32.esp-iq `0.3.4` (sketch 1286064, MAC `68:b6:b3:29:33:9c`). HTTP after the run still reported `0.3.4`. `.89` was not opened. The host used `PLLPROBE product` and then `IQ CFG` / `CAP16`. It did not call the offset path, did not write regi2c by hand, and did not call the AGC functions. `zigbee.0` was stopped for the flood and started again. The connection was true afterwards.

CAP16 is 16380 samples at 16 MS/s, 1023.75 µs. The peak below is the strongest FFT bin at least 100 kHz from DC. Bin width is 16e6/16380 = 976.8 Hz.

## Register reads

`0x63:03..05` as a 24-bit word, host 1, after `PLLPROBE product`. The first probe, before any CAP16, and the probe after the flood stopped, returned `000000` with `0x67` still `0x20`. Those two reads did not see the SDM bytes. They are not a tune of 0 Hz. The six probes between them did.

| Requested label | Word read | Formula word for that label | Same formula word elsewhere |
|-----------------|-----------|-----------------------------|-----------------------------|
| 2400 MHz | `301111` | `300000` | equals the formula at 2402 MHz |
| 2405 MHz | `306666` | `302aaa` | equals the formula at 2412 MHz |
| 2410 MHz | `306666` | `305555` | equals the formula at 2412 MHz |
| 2412 MHz | `306666` | `306666` | match |
| 2417 MHz | `309111` | `309111` | match |
| 2422 MHz | `30bbbb` | `30bbbb` | match |

The formula is the one already recorded: `trunc(f_MHz * 65536 / 30) - 32 * 65536`. Equality with that expression is what the table says. It is not a measured LO. `0x63:0` was `0x17` on the six successful reads. `0x62:7` was `0x03`. `0x67:4` and `0x67:5` were `0x20` on both hosts. They did not change across the six labels. The 0.3.4 probe line does not contain `0x62:1` or `0x62:5`, so those two columns are blank, not a measured zero. The offset edge fields stay zero because the offset path was not called.

## CAP16 peaks while the flood was accepting

The first CAP16 after every `PLLPROBE` returned `ERR incomplete` (6 windows). They are not spectra. Accepts ran from 14 to 28858 with zero request errors. An accept is not a measured carrier.

| Label | Word | Good windows | What the argmax did |
|-------|------|--------------|----------------------|
| 2400 | `301111` | 7 | six near ±0.44 MHz at RMS 37–82; one at −2.00 MHz, RMS 6.8 |
| 2405 | `306666` | 19 | all within ±0.53 MHz, RMS 56–95. None in −8…−6 MHz |
| 2410 | `306666` | 7 | six near ±0.45 MHz, RMS 65–96; one bin at −7.922 MHz, RMS 3.9 |
| 2412 | `306666` | 19 | 12 windows at +1.160 MHz; 6 at −7.922 MHz; one at +3.797 MHz. RMS mostly 3–14 |
| 2417 | `309111` | 7 | 5 windows at −3.840 MHz (one of them RMS 44); 2 at +5.536 MHz |
| 2422 | `30bbbb` | 7 | one at +7.859 MHz, one at −6.968 MHz, two at +0.828 MHz, two at +0.535 MHz |

Idle, flood off, label 2405: 16 windows, all within ±0.54 MHz, RMS about 54–100. No −8…−6 MHz bin. The register read beside the idle sets was the zero read above.

Two pairings sit one bin-residual from a 5 MHz step, which is the nominal spacing of those labels and the step of the matching formula words:

- label 2412, +1.160440 MHz, against label 2417, −3.839805 MHz. Difference −5.000244 MHz.
- label 2417, +5.535531 MHz, against label 2422, +0.535287 MHz. Difference −5.000244 MHz.

The bin width is 977 Hz. The 244 Hz leftover is inside one bin. Labels 2405 and 2410 read the same word as 2412 and did not show the +1.160 MHz bin. Their argmax stayed on the near-DC noise floor at RMS about 70. The same word does not by itself place the CAP16 peak.

## The earlier −7.3 MHz lobe

This sweep did not repeat it. At the 2405 label, 0 of 19 flood windows had an argmax in −8…−6 MHz. The earlier characterization found that lobe in 3 of 100 windows, at RMS 39–49 and about 1.1 MHz half-power width.

A bin at −7.922 MHz did appear in six quiet windows at the 2412 label (RMS 3–12). One saved payload has three 4096-point bins above half power, spanning 0.59 MHz, and RMS 12. That is a different capture from the earlier lobe. It is not identified as the same emission, and it is not an absolute frequency.

## Classification

| Question | Result |
|----------|--------|
| Absolute RX frequency determined? | NO |
| `0x63:03..05` calibrated to absolute hertz? | NO. On 2412, 2417, and 2422 the word matches the old formula. On 2400, 2405, and 2410 it matches a different label's formula word. No external hertz was measured. |
| One constant baseband offset? | NO. The argmax is not fixed. Two repeated bins move by 5 MHz when the label and the word move by 5 MHz. |
| Does this explain the −7.3 MHz lobe? | NO. The lobe did not recur at the 2405 label. The 2405 label does program the 2412 formula word, which keeps a near-7 MHz offset possible and still unmeasured. |
| A frequency equation from external, config, and CAP16? | NO. The external frequency is UNKNOWN. |
| LO inside a stated uncertainty? | NO |
| Analog mixer measured? | NOT PROVEN. The 5 MHz digital step is consistent with a mixer that follows the word. The LO was not measured, and the same word at the 2405 label did not show that step. |

Sweep B, stepping the external transmitter, was not run. The coordinator channel was not rewritten, and the Bluetooth adapter could not be opened.

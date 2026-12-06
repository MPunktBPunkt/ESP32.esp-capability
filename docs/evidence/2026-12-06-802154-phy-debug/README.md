# A-2026-171 — where the 802.15.4 waveform disagrees

The digital ACK matches an independent reading of IEEE 802.15 document 15-05-0101-00-004b Table 21 and the Microchip/AT86RF231 FCS example. The IQ10 path preserves that complex sequence. The SLZB-06 was not asked to decode, because a capture at the 2425 label does not show the waveform at baseband.

802.15.4 TX PHY: PARTIAL.

## Layer results

| Layer | Result |
| --- | --- |
| PSDU | PASS. Published ACK `02006ae479`. The A-2026-170 ACK `02007e412f` matches the same generator. |
| FCS | PASS. Example remainder bits `0010011110011110`. |
| PHR | PASS. Preamble, SFD `A7`, length `05`. |
| DSSS | PASS. All 16 Table 21 rows, c0 first. |
| O-QPSK | PASS. Same samples as the A-2026-170 generator, max difference 0. |
| Half-chip timing | PARTIAL. The text delays Q by Tc, and that is what the generator does. On the strong A-2026-170 window, Tc scores 291275 and a Tc/2 delay scores 271082. |
| IQ mapping | PASS. Asymmetric probe: baseline 3.82e6, reversal 9.67e5, swap and both inversions 8.28e5. |
| IQ10 transport | PASS. Packed SHA of the 0x7E frame matches the A-2026-170 file. The probe above was loaded through the same IQ10 loop. |
| `.89` TX | PASS for the known tone. Channel 4, peak +1.015 MHz, 56% of the power inside 20 kHz of that bin. |
| `.88` measured RF | PARTIAL. At label 2427 the A-2026-170 ON windows hold 93–95% of their power inside ±1.5 MHz. At label 2425 the same unshifted transmission holds 0.2% there and 68% in the 1 MHz band at +5 MHz. |
| SLZB-06 detection | NOT_EXECUTED |
| valid 802.15.4 frame | NOT_PROVEN |
| CRC/FCS at the SLZB | NOT_PROVEN |
| payload | NOT_PROVEN |
| repeatability | PARTIAL. Baseline ratios on the A-2026-170 ON windows are 3.89, 1.35, 3.74, and 2.44. |

## What was compared

`scripts/reference171.py` types the 16 chip rows from Table 21. It does not import the A-2026-170 table. Q is delayed by Tc. Even chips go to I and odd chips go to Q. Chip 1 is a positive half-sine of width 2 Tc. The FCS is the reflected CRC-16, init 0, no final XOR. The published ACK MHR is `02 00 6a`, and the computed remainder bits match the published string.

`scripts/compare171.py` compares that reference with `phy170`. DSSS, FCS, PHR, symbols, samples, and the IQ10 bytes all pass. A Tc/2 delay differs from `phy170` by 306 counts. The matrix is `generator-comparison/matrix.md`.

The reference, tiled to one 16380-sample window, keeps 7% of its power within 20 kHz of the peak and 99% within ±1.5 MHz. A pure tone keeps essentially all of its power within 20 kHz. The few-kilohertz contiguous width reported in A-2026-170 is the width of that sharp peak. It is not evidence that the capture was tonal. The ON windows from that run have the reference's wide power split. The OFF window does not: 0.2% of its power is inside ±1.5 MHz.

On the strong A-2026-170 window the baseline chips beat Q inversion, I inversion, I/Q swap, and reversal by 3.9 times. Those four transport errors are not the reason the SLZB-06 returned nothing.

## This run

`2026-12-06T01:46Z`. `.89` was app-flashed with the existing NCO IQ TX image and restored to esp-iq 0.3.8. `.88` stayed 0.3.4. WLAN stayed channel 11 at 2462 MHz. Zigbee stayed connected. The NIB was not rewritten. No Inter-PAN listen was started.

Seven windows. The 1 MHz tone passed the control. The band-limited probe preferred the true sequence. The fresh ACK at label 2427, and both −2 MHz captures at label 2425, returned `ERR incomplete` and are not spectra. The unshifted ACK at label 2425 is a spectrum: the precommitted search of ±400 kHz does not find the chips (ratio 1.02), and the ±1.5 MHz band holds 0.4% of the power.

A search across ±8 MHz, chosen after that peak was known, finds the baseline chips at +5.000 MHz with a ratio of 1.75 over the reversed sequence. That ratio was not a precommitted gate. The power split itself was measured directly: 68% in the +5 MHz band, under 0.4% in each of the ±2 MHz bands. A 2 MHz label step did not move this waveform by 2 MHz.

The SLZB-06 step stayed NOT_EXECUTED. The rule for this run was that the external decoder is used only after a window at label 2425 shows the reference shape at baseband.

## REJECTED

The radiated ACK is only a few-kilohertz line. I/Q swap, either inversion, and time reversal explain the missing SLZB frame. A programmed 2 MHz label difference is a 2 MHz baseband difference for this transmission.

## NOT_PROVEN

An independent receiver accepted the frame. Absolute hertz and power were not measured. A data frame still does not fit the 16128-word loader, and an ACK is not a `MAC.DataInd`.

## One next measurement

A-2026-172 should send the known 1 MHz tone on channel 4 and capture it at label 2425, so the offset is one bin. One ACK is then shifted by that measured offset. The SLZB-06 is used only if that window meets the same shape gate: at least 80% of the power inside ±1.5 MHz, the peak inside 500 kHz, and a baseline chip ratio of at least 1.5.

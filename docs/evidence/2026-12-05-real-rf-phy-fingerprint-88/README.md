# A-2026-169 — real-RF PHY fingerprint on .88

Product CAP16 on `.88` (esp-iq 0.3.4, MAC `68:b6:b3:29:33:9c`). `.89` was not opened. No classifier was trained or applied. Group ids are bins of measured shape. They are not protocol names.

Run `2026-12-05T23:16:06Z` to `2026-12-05T23:45:42Z`. Script `scripts/phy169.py`. Rows `captures/rows.jsonl`. Blind bins `analysis/groups.json`. The merged reading is `analysis/reading.json`. Plot `plots/peak_vs_label.svg`.

## Capture

348 commanded windows, 16380 samples each. 332 payloads passed CRC. The 16 failures are all at label 2462 and are not spectra. At 16 MS/s the aperture is 1023.75 µs and the median time from one capture to the next is 5.422 s.

| Block | Label | Rate | Commanded | Valid |
| --- | ---: | --- | ---: | ---: |
| zb | 2405 | 16 MS/s | 80 | 80 |
| zb neighbors | 2400, 2410 | 16 MS/s | 24 each | 24 each |
| wlan | 2462 | 16 MS/s | 80 | 67 |
| wlan neighbors | 2457, 2467 | 16 MS/s | 24 each | 24 each |
| survey | 2426, 2442, 2472 | 16 MS/s | 16 each | 16 each |
| rate | 2405 and 2462 | 40 and 80 MS/s | 8 each | 8, 8, 6, 7 |
| coordinator off | 2405 | 16 MS/s | 12 | 12 |

WLAN on `.88` stayed `WIFICH chan=11 mhz=2462` after every block. The FritzBox TR-064 file was absent, so this run did not re-read the AP. The 2.4 GHz radio was not switched off. The SLZB NIB at the start was channel 11, PAN 5706, nominal center 2405. Both sensor temperature timestamps advanced during the run. An HCI socket did not open (`Address family not supported`), so a controlled Bluetooth stimulus was not run.

Shape rule, fixed before the first capture: a window is FLOOR when the strongest off-DC bin is under 20 times the median off-DC bin. Otherwise the contiguous 10 dB lobe is NARROW under 0.4 MHz, MID from 0.4 to 2.5 MHz, or WIDE above 2.5 MHz. Counts: NARROW 324, MID 4, FLOOR 4, WIDE 0.

## FACTS

Two reproducible narrow lines, plus the already known artifact positions.

**Loud two-sided line near ±450 kHz.** At 16 MS/s it is the strongest bin in 22/24 windows at label 2400, 67/80 at 2405, and 23/24 at 2410. The absolute frequency of that bin at label 2405 has median 453 kHz, 10th percentile 444 kHz, 90th percentile 537 kHz. Median RMS is 69.5. The median 10 dB width is 4.9 kHz, about five FFT bins, so the line is not resolved. The stronger sideband and the weaker sideband differ by a median factor of 1.19. The I variance is about 23 times the Q variance. The same hertz, still loud, is the strongest bin in 5/8 windows at 40 MS/s and 7/8 at 80 MS/s on label 2405. With the coordinator disabled it is 12/12, median RMS 71. The folded 2400 MHz bin at label 2405 (−5 MHz) sits below the median floor in the loud windows (median ratio 0.44, none at or above 20).

**Quiet one-sided line at +1.257 MHz on label 2462.** It is the strongest bin in 63/67 valid windows at 16 MS/s, median RMS 6.86, 10 dB width one bin (977 Hz). I and Q variances match (ratio 1.07). The same hertz, within one FFT bin, is the strongest bin in 4/6 windows at 40 MS/s and 5/7 at 80 MS/s. At label 2457 a top-five peak sits on the slid frequency +6.257 MHz in 23/24 windows. At label 2467 a top-five peak sits near −3.743 MHz in 19/24 windows. Those are the offsets a fixed difference from the programmed label would have. At labels 2426 and 2442 that slid frequency is not in the top five.

**LINE_2400 and the sample-clock fractions.** The strongest bin is the folded `(2400 MHz − label)` line in 15/16 windows at 2442 (+6.000 MHz, median RMS 7.8) and 23/24 at 2457 (+7.000 MHz, median RMS 7.5). At 2472 it is −8.000 MHz in 16/16, which is also ±Fs/2 at 16 MS/s, so those two labels coincide there. At label 2405, six windows have their strongest bin within two bins of +4 MHz, which is +Fs/4, at low RMS. No valid window is WIDE.

**Sensor times.** Four temperature-timestamp steps were recorded. The bracketing windows are the ordinary line of that block: RMS 57 and 69 near ±450 kHz at label 2405, RMS 15 at the same frequency at label 2400, and RMS 6.6 at +6.22 MHz at label 2467. The loud line is already present from window 10 of the first block. The first sensor step is window 39.

The blind grouper splits these lines across 250 kHz bins, labels, and rates (`analysis/groups.json`, `RF_EVENT_001` through `RF_EVENT_051`). The loud line is the cluster around `RF_EVENT_002`, `003`, `006`, `009`, `010`, and `011`. The quiet 2462 line is `RF_EVENT_001`. The 2400-arithmetic lines are `RF_EVENT_004` and `008`. `RF_EVENT_005` is the −8 MHz coincidence.

## CORRELATIONS

The loud line occupies the programmed labels 2400, 2405, and 2410, which is the nominal Zigbee channel 11 and its two neighbors. It does not stop when the coordinator is disabled, and the four sensor-report times do not select a different spectrum. The correlation with "Zigbee is configured here" is the label region. It is not a correlation with a sensor packet or with the coordinator.

The +1.257 MHz line is strongest at the programmed WLAN label 2462, and a peak at the matching offset is present at the ±5 MHz neighbors. WLAN stayed on channel 11 for the whole run. No AP frame counter was read, and the line is present in most windows rather than in a packet duty cycle. The correlation is with the programmed label, not with counted WLAN frames.

No group was compared with a Bluetooth activity window. That stimulus was not executed.

## PHY CANDIDATES

None. A candidate would need a repeated bandwidth and a time structure that match a known PHY. Both reproducible lines are a few FFT bins wide. A 20 MHz WLAN channel and a ~2 MHz Zigbee channel are not in this set.

## INFERENCES

The loud line and the quiet 2462 line are different signals. RMS near 70 versus near 7, an I/Q variance ratio near 23 versus near 1, and two sidebands versus one sideband separate them on the captured windows. The loud line does not move when the programmed label moves by 5 and by 10 MHz, so this run does not show it as an external carrier at a fixed RF frequency. The 2462 line does move with the label, which fits a fixed offset from the programmed tune. That offset is not a channel bandwidth, and the absolute LO is not measured, so the RF frequency of either line stays unknown.

The Fs/4 bins, the Fs/2 bin at label 2472, and the 2400-arithmetic lines are the same classes already separated in A-2026-163 and A-2026-164. They are not external protocols in this run either.

## UNKNOWN

Which transmitter, if any, produces the loud line. Which transmitter, if any, produces the +1.257 MHz line. Whether the LO actually moved between labels 2400, 2405, and 2410 while the loud line was up: the 2400-arithmetic bin was below the floor in those windows, so this run does not repeat the A-2026-164 label walk there. Absolute RF frequency, absolute power, and Bluetooth.

## REJECTED

- H1, that WLAN would show a clearly larger occupied bandwidth. No window has a 10 dB lobe above 2.5 MHz. The reproducible feature at the WLAN label is one FFT bin, narrower than the loud line.
- H2, that Zigbee would show a repeated ~2 MHz profile. The energy at labels 2400–2410 is a line a few kilohertz wide. The four MID windows are single snapshots. Three of them sit just over the floor rule, with RMS about 6.
- H6, in the form "every strong peak is an external signal." The +4 MHz bins are +Fs/4. The −8 MHz bins at label 2472 are ±Fs/2 and the 2400-arithmetic fold at once. The full-window 5–95% span was not used as a signal width.
- A hop signature for the loud line. Its baseband frequency stays near ±450 kHz across labels 2400, 2405, and 2410.
- The loud line as the coordinator, and the loud line as one of the two sensor packets. It fills 12/12 windows with the coordinator off, and it is already the ambient before the first sensor timestamp step. A few-millisecond packet in a 1.024 ms aperture every 5.4 s would not land in 67 of 80 windows.

## NOT_PROVEN

That either reproducible line is WLAN, Zigbee, or Bluetooth. That the label slide of the +1.257 MHz line is an external carrier rather than a spur referenced to the tune. That a sensor report was inside any aperture. Protocol identity, device identity, and event identity.

## Hypotheses

| Id | Result |
| --- | --- |
| H1 larger WLAN bandwidth | Rejected on these windows |
| H2 repeated ~2 MHz Zigbee profile | Rejected on these windows |
| H3 Bluetooth burst differs from Zigbee | Not tested. No Bluetooth activity window |
| H4 sensor bursts differ from WLAN by repetition and shape | Not proved. No sensor burst was isolated |
| H5 Bluetooth hops differ from Zigbee | Not tested |
| H6 some peaks are CAP16 artifacts | Held for ±Fs/4, ±Fs/2, and the 2400-arithmetic line |

## What the nine questions come to

1. Reproducible groups: the loud two-sided ±450 kHz line, the quiet one-sided +1.257 MHz line at label 2462, the 2400-arithmetic lines, and the Fs/4 and Fs/2 bins.
2. The features that separate the first two are RMS, I/Q variance ratio, one sideband versus two, and whether the bin moves with the programmed label.
3. The quiet +1.257 MHz line correlates with the programmed WLAN label. It does not correlate with counted WLAN frames, and it is not a WLAN channel spectrum.
4. No group correlates with Bluetooth. The activity window was not recorded.
5. No group correlates with the sensor transmissions. The label region 2400–2410 is where the loud line is strong. The report timestamps do not pick a different window.
6. No PHY assignment is proved.
7. The WLAN-label correlation and the Zigbee-label-region correlation are correlations only. The external-carrier reading of the 2462 line is an inference.
8. A later host-side test can use RMS above about 40, an I/Q variance ratio well above 1, and a two-sided peak near ±450 kHz to select the loud line, and a one-bin peak near +1.257 MHz at label 2462 to select the quiet line. Neither test names a protocol.
9. Unsuitable: the 5–95% span of the whole window, any bin at ±Fs/4 or ±Fs/2, the 2400-arithmetic line, burst length inside one 1.024 ms aperture, and a sensor timestamp by itself.

## Stages

| Stage | This run |
| --- | --- |
| Signal detection | Partly possible on the host. The loud line is far above the quiet RMS. The quiet lines need the spectral peak ratio. Nothing here is a device trigger. |
| Feature extraction | Possible offline, as done above. Not in firmware. |
| PHY classification | Not possible. The two lines separate from each other and from the artifact bins. The separation does not name a PHY. |
| Protocol detection | Not possible. A decoder is still required, and these apertures do not contain an isolated packet. |
| Event detection | The sensor reports are known from ioBroker. The IQ windows do not isolate them. |
| Trigger | Not built. The features do not justify an `if zigbee` trigger. |

## Recognition

| Question | Result |
| --- | --- |
| Signal present | Yes. Two persistent lines, plus artifact lines. |
| Signal shape recognized | Yes. Narrow two-sided and I-heavy, versus narrow one-sided and balanced. |
| PHY probably recognized | No. |
| PHY proved | No. |
| Protocol recognized | No. |
| Specific device recognized | No. |
| Specific event recognized | No. |

`.88` was left on esp-iq 0.3.4, sketch 1286064. `.89` was not opened. `zigbee.0.info.connection` was true after the coordinator was enabled again. The next useful measurement is a check that the LO moves while the loud line is up. A classifier or a protocol trigger is not that measurement.

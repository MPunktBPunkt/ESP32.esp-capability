# Zigbee-candidate / PEAK characterization — SLZB-06, CAP16 on `.88`

Same product path as the previous capture. `.88` stayed on ESP32.esp-iq `0.3.4` (sketch 1286064, MAC `68:b6:b3:29:33:9c`). After the run, HTTP still reported version `0.3.4` and sketch 1286064. `.89` was not opened. The host script did not call `phy_force_rx_gain`, `ram_enable_wifi_agc`, `ram_disable_wifi_agc`, `dump_once`, or `PLLPROBE`, and it did not write `0x62`, `0x63`, `0x65`, `0x67`, or `0x6001c02c`.

`IQ CFG 16380 6 2405` returned `OK` on every window. `CAP16 16380 6` then returned 16380 samples at rate code 6, which is 16 MS/s. The aperture is 16380 / 16e6 = 1023.75 µs. CRC matched on every payload. There is no pretrigger ring. Energy before the dump starts is not in the file.

The lobe rule was fixed before this run from the two earlier hits: the analyzer peak lies between −8 MHz and −6 MHz. That rule is the CAP16 event. A PEAK hit is a separate software event.

## Coordinator

`zigbee.0` was stopped, then started again. With it stopped, the SLZB-06 NIB at `192.168.178.133:6638` read channel 11, PAN `5706`, network address 0. The nominal center of that channel is 2405 MHz. That nominal center is not a measured carrier.

The flood is the same `AF.DataRequest` broadcast as before. Accepts moved from 12 to 41963 with zero request errors. An accept is not a MAC acknowledgement and is not a timestamp of the air packet. The script records the accept counter at the start of each capture. It does not record an air time.

After the restart, `zigbee.0.info.connection` was true. Both temperature devices were available. Their temperatures had moved: IEEE `00158d0004658ad3` read 23.99, and `00158d0005447a81` read 23.79. They were not commanded and were not used as the transmitter. Because they did report during this session, the three lobe windows are not isolated from sensor traffic.

## Counts

| Set | Windows | Lobe (−8…−6 MHz) |
|-----|---------|------------------|
| Idle, flood off | 20 | 0 |
| Flood on | 100 | 3 |

The three flood windows:

| Window | Analyzer peak | In-band FFT max | Half-power span | Width | Energy above half the loudest eighth | RMS | PEAK min_rms 15 / 40 / 80 |
|--------|---------------|-----------------|-----------------|-------|--------------------------------------|-----|---------------------------|
| tx 0 | −6.559 MHz | −6.906 MHz | −7.418…−6.254 MHz | 1.164 MHz | 0–512 µs | 49.5 | 17 / 2 / 0 |
| tx 94 | −7.447 MHz | −6.484 MHz | −7.656…−6.484 MHz | 1.172 MHz | 0–1024 µs | 39.0 | 30 / 0 / 0 |
| tx 97 | −7.381 MHz | −6.637 MHz | −7.402…−6.367 MHz | 1.035 MHz | 0–1024 µs | 46.3 | 30 / 30 / 0 |

The eighths are 128 µs wide, so 512 µs is the resolution of that split, not a measured edge. Two of the three lobes occupy the whole snapshot. One occupies the first half. The earlier single finding of about 640 µs did not repeat as a stable edge.

All three lobes sit in the same −8…−6 MHz region. They are not one stable tone at −7.3 MHz. The analyzer peaks span 0.89 MHz. The in-band FFT maxima sit between −6.91 and −6.48 MHz. The half-power width stays near 1.0–1.2 MHz. On the two stronger windows, that band holds 97% of the off-DC energy and is 74× and 95× the energy in the mirror band +6…+8 MHz. The idle control is flat across those two bands (ratio 1.15).

These frequencies are baseband, relative to whatever the product tune actually did with the label 2405. They are not an absolute RF frequency.

## Triggers

Stock host triggers, counted as “at least one hit in the window”:

| Trigger | TX hits | Idle hits | TPR | FPR | Precision |
|---------|---------|-----------|-----|-----|-----------|
| PEAK `min_rms` 15 | 15 / 100 | 1 / 20 | 0.15 | 0.05 | 0.94 |
| PEAK `min_rms` 40 | 5 / 100 | 1 / 20 | 0.05 | 0.05 | 0.83 |
| PEAK `min_rms` 80 | 1 / 100 | 0 / 20 | 0.01 | 0.00 | 1.00 |
| POWER threshold 40 | 97 / 100 | 20 / 20 | 0.97 | 1.00 | 0.83 |
| BAND −2…+2 MHz | 98 / 100 | 20 / 20 | 0.98 | 1.00 | 0.83 |

`threshold_dbfs` on PEAK is unused by the existing evaluator, so it was not swept. `min_rms` is the parameter the evaluator actually applies. No new trigger was added.

PEAK at `min_rms` 15 did mark all three lobe windows (17, 30, and 30 hits). It also marked 12 flood windows that are not the lobe. Those extra hits sit on a bin next to DC (±15.625 kHz), except one median at −7.56 MHz that the window-level analyzer peak did not place in the lobe rule. The single `min_rms` 80 hit is not one of the three lobe windows: all three lobe rows have `peak80` = 0. POWER and the ±2 MHz BAND window fire on idle as well as on flood. They do not select the lobe. The lobe is outside that BAND window on tx 94 and tx 97 (`band` = 0).

## 802.15.4

The symbol-0 chip string `11011001110000110101001000101110` was modulated as O-QPSK at 2 Mchip/s (8 samples/chip at 16 MS/s, Q delayed by half a chip) and correlated against each capture. The same test used a 4-chip rotation, the bit-reversed string, and an alternating string.

On the two stronger lobes the symbol-0 coefficient is 0.009 and 0.007. The bit-reversed control is 0.007 and 0.006. On tx 97 the alternating string scores higher than symbol 0. An idle window scores about 0.05, higher than either strong lobe, and symbol 0 does not beat the reversed string there either. A tone or a narrow lobe will correlate at many lags. This margin does not.

No preamble, SFD, PHY header, or CRC was decoded. The half-power width near 1.1 MHz is not treated as a PHY identification.

## Pass levels

| Level | Result | Why |
|-------|--------|-----|
| A | PARTIAL | The lobe is 3/100 in the flood and 0/20 in idle. The direction is real. Three percent is not a reliable event. |
| B | PARTIAL | The energy stays in −8…−6 MHz and the width stays near 1.1 MHz. The peak is not a stable −7.3 MHz. |
| C | FAIL | PEAK TPR is 0.15 at the low gate and 0.01 at the high gate. The high gate misses the lobes. |
| D | FAIL | One lobe fills half the snapshot and two fill all of it. Accepts are not an air timestamp. |
| E | FAIL | Symbol 0 does not beat a wrong chip string, and it does not beat idle. |

## What stays unknown

Absolute LO frequency. Whether any of the three lobes is a coordinator frame, a sensor report, or something else. Packet air time. Why the other 97 flood windows do not show the lobe. The product tune that the label 2405 actually programs. No claim that Zigbee or 802.15.4 was recognized.

Raw payloads kept: the three lobe windows, three idle windows, and three flood windows without the lobe. The other payloads were not copied.

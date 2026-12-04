# Signal path

Statuses are separate. A datasheet block is not a register map, and a CSI buffer is not an ADC sample.

The receiver description below is the one already recorded in A-2026-136 from ESP32-S3 datasheet v2.2 sections 4.3.1.1–4.3.1.3. This gate does not restate it as a new fact. The PCB matching network was not re-read from the hardware design guidelines in this gate, so it is not given a new FACT line.

| Stage | Block | Status | Evidence |
|-------|--------|--------|----------|
| 1 | Antenna and external RF matching | not re-verified here | A-2026-136 cites the crystal-trim section of the hardware design guidelines. The 50 Ω matching text was not opened again |
| 2 | 2.4 GHz receiver | FACT, datasheet, already recorded | A-2026-136. Demodulates 2.4 GHz to quadrature baseband and digitizes it |
| 3 | Frequency conversion / mixer | FACT as a receiver function. Control registers UNKNOWN | Same datasheet section. No mixer register is named in the IDF headers inspected here |
| 4 | Quadrature baseband | FACT, datasheet | Same section. No I/Q scale or internal width is stated there |
| 5 | RF filters, AGC, DC-offset cancellation, baseband filters | FACT as on-chip functions. Register map UNKNOWN | Same section. `bb_reg.h` in this tree only publishes power-force bits for the FFT and a DC estimator. Those bits were not used |
| 6 | Wi-Fi RX ADCs | FACT as two ADCs inside the receiver, datasheet | Same section. The SAR ADC at `0x60040000` is a different peripheral |
| 7 | ADC resolution, rate, bandwidth, clock, full scale, format, width | UNKNOWN | No such number in the CSI headers, `esp_phy.h`, or `esp_phy_cert_test.h`. Not inferred from CSI length or callback rate |
| 8 | ADC to PHY sample path | NOT_AVAILABLE as an application interface | No header declares a sample buffer or a PHY DMA the application can read. See `libphy-findings.md` |
| 9 | Digital PHY processing | FACT that a Wi-Fi baseband exists, datasheet and the closed `libpp.a`. Internal blocks UNKNOWN | `wdev_csi_rx_process` is a named function. Its body was not turned into a block diagram |
| 10 | PHY to CSI | FACT as the public API. The bytes are CSI, not ADC samples | `esp_wifi_set_csi`, `esp_wifi_set_csi_config`, `esp_wifi_set_csi_rx_cb`, `wifi_csi_info_t` |
| 11 | CSI to RAM / PSRAM | MEASURED | A-2026-144, and the unicast holds in this directory |
| 12 | Raw I/Q or raw PHY ADC access | NOT_AVAILABLE | This gate found no public call that returns those samples |

`0x63:03/04/05` stays a 24-bit frequency-word candidate, strong inference, not an Espressif specification. `0x62:01` and `0x62:05` stay a measured channel-dependent ramp with unknown function. `0x66:02/03/04/08` stays the digital BBPLL and is not the 2.4 GHz LO. Those three groups are in `register-boundaries.md`.

The GPIO matrix is not an internal RF signal matrix. A-2026-145 already measured that a named pad level is not a PHY sample.

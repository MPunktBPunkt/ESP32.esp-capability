# Zigbee real-RF event capture — controlled SLZB-06, CAP16 on `.88`

`.88` stayed on ESP32.esp-iq `0.3.4` (sketch 1286064). No new capture firmware. No `dump_once`, no AGC call, no `phy_force_rx_gain`, no write to `0x62`, `0x63`, `0x65`, `0x67`, or `0x6001c02c` from this test. `.89` was not opened. The product path was `IQ CFG 16380 6 2405` then `CAP16 16380 6`. Rate code 6 is 16 MS/s. The snapshot is 16380 / 16e6 = 1023.75 µs. There is no pretrigger ring. Samples before the dump starts are not in the file.

The two temperature sensors were not re-paired and not reconfigured. Their temperature timestamps did not move during the captures, so this test does not show a sensor transmission and does not assign a burst to either sensor.

## Sensors, recorded before the first coordinator stop

| Role | IEEE | What was read | Last temperature time |
|------|------|----------------|------------------------|
| A | `00158d0004658ad3` | temperature 23.85, available, LQI 240. Model string was not in the live state. | 2026-12-05T11:34:50Z |
| B | `00158d0005447a81` | temperature 23.63, available, LQI 255. Prior record: `lumi.weather`, NWK `0x6DE4`. | 2026-12-05T11:29:30Z |

Reporting interval: UNKNOWN. No second report arrived, so no interval was measured. The coordinator was then stopped so the socket could send a controlled flood, and started again afterwards. After the last restart both were available, the Zigbee connection was true, and LQI read 10. That drop follows the adapter restart. It is not a new pair.

## FACT — coordinator

With `zigbee.0` stopped, the NIB on SLZB-06 `192.168.178.133:6638` read channel 11, PAN `5706`, network address 0. The nominal center of channel 11 is 2405 MHz. The test then sent `AF.DataRequest` broadcasts. Run 1 accepted 3663 requests and run 2 accepted 4571, with no request errors. An accept is not a MAC acknowledgement and is not, by itself, proof that a snapshot contains the wave.

## MEASURED — snapshots

Same boot pair, LO label 2405, 16 MS/s, N=16380, CRC matched on every saved payload.

| Set | Snapshots | Spectral peak near −7.3 MHz |
|-----|-----------|------------------------------|
| Idle, flood off | 11 | 0 |
| Flood on | 20 | 2 |
| On-device SENTINEL latch | 1 | 0. It latched a DC-centered capture, RMS 165.8 |

The two flood snapshots:

| File | Analyzer peak | 4096-point peak inside −8…−6 MHz | Half-power width | RMS |
|------|---------------|-----------------------------------|------------------|-----|
| `raw/tx-05-2e6de04e43a7.cap16` | −7.273 MHz | −6.375 MHz | 1.10 MHz | 63.7 |
| `raw/tx-07-1ece7321c34b.cap16` | −7.289 MHz | −6.703 MHz | 1.12 MHz | 30.6 |

The same bytes also sit beside those files as `.bin`. The repository ignores `*.bin`, so the tracked copies are the `.cap16` files.

The first of those has the off-DC energy mainly in the first five eighths of the snapshot. The second has it through all eight eighths, so that structure lasts at least the whole 1023.75 µs window. Both can have started before the dump. That part is not in the file.

The other snapshots, idle and flood, peak at 0 Hz aside from one flood snapshot at +1.95 kHz. Idle RMS ran from 49 to 159. Flood RMS ran from 21 to 98. The flood did not raise the RMS above the idle range.

## Triggers that already exist

Stock host `POWER` at RMS threshold 40 produced hits in 11 of 11 idle windows and 20 of 20 flood windows. A hit from that setting is not an event.

Stock `BAND` on −2…+2 MHz produced hits in 11 of 11 idle windows. It produced 0 hits on the second off-DC snapshot. That window is the DC neighborhood, and the lobe is several MHz below DC.

Stock `PEAK` produced hits in 1 of 11 idle windows, and 18 and 30 hits on the two lobe snapshots. It also produced a few single hits on flood snapshots that do not have the lobe. It marks the lobe more often than `POWER` does, and it is not free of other hits.

The on-device `SENTINEL` at 1.5× the energy of its first dumps latched the loud DC capture, not the lobe. Eight dumps took 88 ms. That latch is not this lobe.

## INFERENCE

The lobe showed up in both flood runs and in none of the idle runs. That is consistent with energy that is present while the coordinator is issuing the broadcast requests, at a baseband offset of several MHz from the programmed LO label. It is not an identification of the waveform.

## NOT_PROVEN

That the lobe is 802.15.4 O-QPSK, a 32-chip sequence, a preamble, an SFD, or a frame. No decoder was run. That either temperature sensor sent during the window. That `POWER` or `BAND` can be used, at these defaults, to select the lobe. That every coordinator request lands in a snapshot: 2 of 20 flood snapshots contained the lobe. A physical gain, an AGC change, or a pretrigger.

## UNKNOWN

Protocol fields, sensor identity, CRC, the reporting interval, and the absolute RF frequency of the LO. The programmed label was 2405. A prior note that `set_chanfreq(2405)` wrote the 2412 word is not re-measured here. The 7 MHz-class offset is compatible with that note and is not a new proof of it.

## Pass levels

| Level | Result |
|-------|--------|
| 1. Reproducible CAP16 burst from a real transmitter | Partial. The lobe recurred in both floods and was absent while the flood was off. It was not in most flood snapshots. |
| 2. Spectral structure in an expected 802.15.4 place | Not at DC. A lobe about 1.1 MHz wide near −7 MHz baseband, twice. Not shown to be the 2 MHz O-QPSK shape. |
| 3. POWER / PEAK / BAND selects it | `POWER` and the default `BAND` do not. `PEAK` prefers the two lobe files and is not exclusive. |
| 4. Repeated identified sensor transmissions | No. |
| 5–6. PHY or frame decode | Not attempted. |

Table: `measurements.csv`. Raw payloads: `raw/`.

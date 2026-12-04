# RF path gate — CSI is the highest public sample point

Image `0.13.0`, git `fbb3afaddb96`, build `2026-12-04T20:49:07Z`, size 1343648, SHA-256 `faff7847eb5ec7012d95727bf12c2510a20c4a13106f66868c7653f76c74c958`, IDF v5.5.5. `.88` was the station. `.89` was the SoftAP `cap-sweep`, BSSID `6a:b6:b3:2b:c5:68`, HT20. No register write, no PHY test mode, no tone.

An earlier image of the same version, git `018606b9f287`, sent the burst as a subnet broadcast. Those holds are `raw/broadcast-holds.json`. Every callback count was 0. The reported image sends the same UDP payload to the station address `192.168.4.2`. Those holds are `raw/unicast-holds.json`.

## Classification

HIGHEST PROVEN RF DATA POINT: the public CSI callback, `wifi_csi_info_t`, when the access point sent unicast UDP to the station.

HIGHEST PROVEN DIGITAL SAMPLE POINT: the bytes in `wifi_csi_info_t.buf` from those callbacks. They are CSI bytes, not ADC samples.

RAW PHY ADC ACCESS: NOT_AVAILABLE

RAW I/Q ACCESS: NOT_AVAILABLE

CSI: MEASURED

ADC PARAMETERS: resolution, sample rate, bandwidth, clock, simultaneous I/Q sampling, full scale, quantization format, internal width, and ADC-to-PHY rate are UNKNOWN. None of them is computed from the CSI length or the callback rate.

NEXT BLOCKING GAP: This IDF 5.5.5 tree has no public header, and no named function that this gate inspected, that copies Wi-Fi receiver ADC samples into a buffer the application can read.

The IQ stage stays 1. CSI is metadata plus a channel-state buffer. It is not raw I/Q.

## What the holds showed

Twelve associated beacon-only windows, two seconds each, channels 1, 6, and 11, each channel twice, produced 0 CSI callbacks. The station stayed associated. RSSI on the AP record was −4 to −9. The nine register bytes still matched the known channel image, and the immediate reread differed by 0.

Six windows that overlapped 40 unicast UDP datagrams produced 42, 40, 40, 40, 40, and 40 callbacks. Drops, bad callbacks, truncation, and `first_word_invalid` were 0. `cwb` was 0. The source MAC was the SoftAP on every callback. Five windows were 40 HT frames (`sig_mode` 1) of 256 bytes. The first window also had two non-HT frames and a length range of 128 to 256.

The signed sum of those bytes changed between the two visits to the same channel, including a change of sign on channel 1 and on channel 11. The same channel is not a fixed CSI image. No absolute RF amplitude is taken from that sum.

The register bytes on every hold, idle and traffic:

| Channel | `0x62:01` | `0x62:05` | `0x63:03` | `0x63:04` | `0x63:05` | `0x66:02/03/04/08` |
|---------|-----------|-----------|-----------|-----------|-----------|---------------------|
| 1 | e3 | e3 | 30 | 66 | 66 | 50 08 6b c3 |
| 6 | d0 | d0 | 31 | 3b | bb | 50 08 6b c3 |
| 11 | be | be | 32 | 11 | 11 | 50 08 6b c3 |

That repeats A-2026-149. It is not a new frequency-word claim. A controlled RSSI sweep was not run. There is no attenuator, and the gain path was not written.

`.88` is back on esp-iq `0.3.4`. `.89` is back on esp-iq `0.3.8`.

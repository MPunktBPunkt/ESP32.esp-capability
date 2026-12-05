# OTA NCO tone from `.89` into CAP16 on `.88`

The absolute TX frequency is not determined. The absolute TX power is not determined. A peak in the CAP16 window is a baseband bin, not a field strength.

The boards were a few centimetres apart. There was no cable and no conducted attenuator. The only RF path under test was the air between them. The network was not the measurement path.

## What was already on the boards

`.88` stayed ESP32.esp-iq `0.3.4` (sketch 1286064, MAC `68:b6:b3:29:33:9c`). `.89` was ESP32.esp-iq `0.3.8` (sketch 1294304, MAC `68:b6:b3:2b:c5:68`, name HuProbe). `0.3.8` has no NCO load command. The existing TX harness is the already-built image `lab/nco_iq_tx_idf/build/nco_iq_tx.bin` (673360 bytes, project `nco_iq_tx`). The Arduino sketch beside it does not link on core 3.3.11, so it was not rebuilt. `.89` was flashed app-only at `0x10000` after `read-mac` matched, then restored to `iq.0.3.8.esp32s3.bin`. HTTP afterwards: `0.3.8`, sketch 1294304, HuProbe, Wi-Fi connected. `.88` afterwards: `0.3.4`, sketch 1286064, Wi-Fi connected.

## Channels before any tone

| Source | Read | Nominal center |
|--------|------|----------------|
| STA `WIFICH` on `.88` | channel 11, second channel 0 | 2462 MHz |
| SLZB-06 NIB | channel 11, PAN 5706 | 2405 MHz |

Those centers are configuration, not counted carriers. The coordinator was read and enabled again. `zigbee.0.info.connection` was true. The FritzBox channel was not changed.

TX command was `CH 1`. That asks `set_chanfreq` for the channel-1 label, 2412 MHz. The IQ tones were +1, +2, and +3 MHz in a 40 MS/s buffer, so the requested labels sit at 2409 through 2415 MHz if the sign in the air matches the buffer. None of those labels is channel 11 and none is within 2 MHz of 2405. The script would have refused the tone if they had been. The requested label is still not a measured carrier.

## TX path that ran

UART 2000000. `INFO` came back `NCO-IQ-TX iq_tx ch=1 rate=40000000 nco=1 loaded=0 run=0`. `CH 1`, `RATE 40`, and `NCO 1` each returned `OK`. `NCO 1` is the clear-bit flag, not a frequency. The frequency is the IQ buffer: 2560 IQ10 words, amplitude 400, 40 MS/s, an integer number of cycles (64, 128, 192). `LOAD` returned `LOADED 2560`.

Each ON window was `START`, one `CAP16`, `STOP`. `HOLD` cannot cover the 2.5 s STA wait inside `CAP16`, so it was not used. `START` returned `STARTED` and `STOP` returned `STOPPED` on every window. The last `INFO` was `run=0`. The air time of one window is the `CAP16` round trip, about 4 to 9 s, and the samples themselves are 1023.75 µs somewhere inside that. The two ports are not sample-synchronous.

`esp_phy_wifi_tx_tone` is a symbol in the image. This run did not call `TXTONE` and did not read a second tone out of the start path. No WLAN frame, no Zigbee frame, and no sweep was commanded.

## RX

Product path only: `IQ CFG 16380 6 2412`, then `CAP16 16380 6`, 16 MS/s. This is not the A-2026-164 offset state. Peak means the strongest FFT bin at least 200 kHz from 0. Bin width is 977 Hz.

A first pass lost most windows because `IQ CFG` collided with the boot log. Its three surviving ON windows were +0.995, +2.001, and +2.999 MHz, RMS 81 to 94. The retry below is the counted run. Both passes are in `raw/`.

## Retry, 4 windows each side

33 of 36 windows returned `DATA` and matched the CRC. Three ON windows at 3 MHz returned `ERR incomplete` and are not spectra.

| Tone in the buffer | OFF before, 4 spectra | ON | OFF after, 4 spectra |
|--------------------|-----------------------|----|----------------------|
| 1 MHz | argmax elsewhere, RMS 6.5 to 6.7 | 4/4 at +0.996337, +1.001221, +0.997314, +0.999267 MHz, RMS 91.9 to 96.3 | argmax elsewhere, RMS 6.6 to 38.1 |
| 2 MHz | argmax elsewhere, RMS 6.5 to 34.7 | 4/4 at +1.998535, +2.000488, +1.998535, +1.997558 MHz, RMS 81.9 to 84.7 | argmax elsewhere, RMS 6.6 to 30.9 |
| 3 MHz | argmax elsewhere, RMS 10.3 to 40.2 | 1/4 at +2.999756 MHz, RMS 79.4. Three windows had no spectrum | argmax elsewhere, RMS 4.4 to 39.5 |

The OFF argmax is a quiet bin, often near +7.2, −7.9, or +1.16 MHz. Those windows do not have the ON rms. The +1.16 MHz OFF bin is about 160 kHz away from the 1 MHz cluster and sits in a window whose rms stays under 40.

Median ON peak: +0.998291 MHz, +1.998535 MHz, and the single +2.999756 MHz. The steps are +1.000244 MHz and +1.001221 MHz. The sign is positive. The same sign and the same 1 MHz step are what the three windows of the first pass showed.

## Result

**PASS** for a relative OTA correlation. Changing the IQ tone by 1 MHz moves the CAP16 peak by about 1 MHz, and the ON windows are separable from the OFF windows by rms and by bin. That is `TX buffer frequency → RX baseband bin`. It does not say the channel-1 label is the LO, and it does not say the peak is an absolute hertz value in the air. No dBm, EIRP, or conducted power is claimed.

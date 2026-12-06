# A-2026-170 — 802.15.4 PHY TX against the SLZB-06

Run `2026-12-06T00:41:40Z` to `2026-12-06T00:43:24Z`. `.89` sent a computed IEEE 802.15.4 ACK waveform through the existing NCO IQ TX image. `.88` recorded product CAP16. The SLZB-06 listened on a temporary Inter-PAN channel and did not return a MAC frame.

This is not a proved 802.15.4 TX PHY. The digital sequence matches the checks in `scripts/phy170.py`. The over-the-air capture is a narrow line, not a 2 Mchip/s O-QPSK lobe. The SLZB-06 did not deliver the PSDU.

## Ladder

| Stage | Result |
| --- | --- |
| PASS-A digital PHY | PASS for the checks in the script. No external golden vector was run. |
| PASS-B OTA IQ | PARTIAL. A narrow line repeats near +436 kHz and correlates with the chip sequence. The 10 dB width is a few kilohertz, not the chip-rate lobe. |
| PASS-C SLZB recognizes the PHY | NOT_PROVEN |
| PASS-D valid FCS on the SLZB | NOT_PROVEN |
| PASS-E known PSDU returned | NOT_PROVEN |
| PASS-F SLZB reply captured on `.88` | NOT_EXECUTED |

## Devices, before the air path

`.88` HTTP: esp-iq 0.3.4, sketch 1286064, name Esp-iq, MAC 68B6B329339C. It stayed on that image. CAP16, 16380 samples, 16 MS/s, aperture 1023.75 µs.

`.89` HTTP before the flash: esp-iq 0.3.8, sketch 1294304, name HuProbe, MAC 68B6B32BC568. The flashed file is the existing `nco_iq_tx.bin`, SHA-256 `5d464da7fca68994b751dfd8ca4a2b8420f03714f0d0df40d74d8c8ca1e0dca7`. Boot INFO: `NCO-IQ-TX iq_tx ch=1 rate=40000000 nco=1 loaded=0 run=0 play=00000000`. IQ10 is I in bits 9:0 and Q in bits 19:10. The loader accepts 256 to 16128 words, a multiple of 256. Clip rails are −512 and +511. `START` loops the buffer. `HOLD 200` is the short burst used toward the SLZB. `STOP` runs after every capture and again in the cleanup.

WLAN on `.88` after the flash: `WIFICH ok=1 chan=11 mhz=2462`. Live Zigbee NIB channel was 11, which is the 2405 MHz label. The test labels were Wi-Fi channel 4 (2427) and Zigbee channel 15 (2425). Both are outside 11 MHz of 2462 and outside 2 MHz of 2405.

After the run, `.89` was restored from `iq.0.3.8.esp32s3.bin`, SHA-256 `b4cab3cc81c0202357b3b218e4ebd0a6cf675f5707af380f3658fe888c9d6997`. HTTP then read 0.3.8, sketch 1294304, HuProbe, connected. `zigbee.0.info.connection` was true.

## SPEC, as encoded

The generator uses the 2450 MHz O-QPSK parameters: 250 kbit/s, 62.5 ksymbol/s, 2 Mchip/s, 4 bits to 32 chips. Octets go LSB first, so the low nibble is the first symbol. Preamble is four `0x00` octets. SFD is `0xA7`, symbols 7 then 10. The PHY header is the PSDU length. Even chips modulate I and odd chips modulate Q. Q is delayed by one chip, not by half a chip. The pulse is a half-sine of width two chips. Chip 1 is positive and chip 0 is negative.

Symbol 0 is `0xD9C3522E`, transmitted MSB first: `11011001110000110101001000101110`. Symbol 8 is `0x8C96077B`. Symbols 1..7 and 9..15 are that word rotated right by four chips. The FCS is the reflected CRC-16, polynomial `x^16+x^12+x^5+1`, init 0, no final XOR. A bit loop and a 256-entry table agree. No published test vector was executed in this run, so the FCS constants are the program's encoding, not a third-party check.

## What fits in the loader

At 40 MS/s there are 20 samples per chip. One PHY byte is 1280 samples. SHR plus the PHY header is 6 bytes, so a buffer of 16128 words holds at most 12 PHY bytes and therefore a 6-byte PSDU. A 5-byte ACK fits: 11 PHY bytes, 22 symbols, 704 chips. The Q pulse tail adds one chip, 14100 samples, padded to 14336. A 9-byte PSDU, the smallest short-address data frame, raises `RuntimeError`. 80 MS/s does not fit SHR plus the header. The on-air frame is an ACK, FCF `0x02 0x00`, sequence `0x7E`, FCS `0x2F41` stored little-endian. PSDU hex `02007e412f`. PPDU hex `00000000a70502007e412f`. IQ10 SHA-256 `9534abacb30058ab1af73b72af8519990970caa0c56351c5158940fbd2e28871`. Peaks are 400 and 400, inside the rails. The same input rebuilds the same bytes. The reference file is `analysis/known_802154_reference.iq`, SHA-256 `5dba57fbcf929719d4aaffffc7529046af8c7d929299faeee799794e7aa8b53d`.

Chip time is 352 µs, plus the 0.5 µs pulse tail. The padded buffer is 358.4 µs at 40 MS/s, with about 6 µs of zeros. A `START` that spans a CAP16 window loops that buffer for several seconds and then stops. The SLZB holds were 200 ms each. There was no transmission left running after the cleanup.

## MEASURED on `.88`

Eleven commanded windows. Six CRC-valid. Five returned `ERR incomplete` and are not spectra: the unshifted and the −2 MHz captures at label 2425, the second OFF, the reversed-chip waveform, and the bad-FCS waveform. Those three negative controls were therefore not measured on `.88`.

The peak search ignores |f| < 200 kHz. None of the valid peaks sit on ±Fs/4, ±Fs/2, or the folded 2400 MHz bin.

| Phase | Label | RMS | Strongest bin | 10 dB width | Good/reversed |
| --- | ---: | ---: | ---: | ---: | ---: |
| off | 2427 | 52.2 | −6.701 MHz | 5.9 kHz | — |
| on, amp 400 | 2427 | 62.0 | +437.6 kHz | 2.9 kHz | 3.19 |
| on, amp 400 | 2427 | 58.2 | +435.7 kHz | 1.0 kHz | 1.68 |
| FREQ 2425 | 2425 | 46.9 | +5.065 MHz | 3.9 kHz | 1.16 |
| amp 100 | 2427 | 43.8 | +437.6 kHz | 1.0 kHz | 3.16 |
| amp 20 | 2427 | 42.0 | +241.3 kHz | 3.9 kHz | 2.85 |

The correlator slides ±500 kHz in 25 kHz steps and compares the true chip sequence with the same sequence reversed. The 1.5 ratio was fixed before the air run. Four ON windows at label 2427 pass it. The FREQ 2425 window does not. The command reply was `OK freq=2425 ch=4`. The lobe did not appear at baseband on the 2425 label.

OFF already has RMS 52. Turning the TX on moves the strongest bin and raises the peak-to-median ratio from about 214 to about 3600, while RMS only moves from 52 to 62. The 10 dB width stays a few kilohertz. A 2 Mchip/s half-sine O-QPSK main lobe is not what these windows show.

## EXTERNAL_VALIDATION

The NIB read 11 before and after. `AF.InterPanCtl` Set of channel 15 returned `Status.SUCCESS`, and Clr returned `Status.SUCCESS`. Three 200 ms holds then ran on Wi-Fi channel 4, because that was the only placement whose correlation passed: two with the valid ACK at IQ peak 400, one with the low bit of the FCS flipped. The host log collected during that listen contains SYS and AF synchronous responses only. There is no MAC data indication, no FCS result, and no PSDU. An ACK is not something this host path is known to surface as `MAC.DataInd`. The placement that correlated was the 2427 label, not the 2425 label.

## Answers

1. The digital DSSS and O-QPSK sequence matches the checks above, including the one-chip Q delay, the symbol-0 string, the rotate-by-four rule, and an FCS that the two implementations agree on. An external vector was not run.
2. The IQ10 file is deterministic, unclipped, and peak 400. The spectrum `.88` recorded is not that wide waveform.
3. `.89` repeated the narrow +436 kHz line at IQ peaks 400 and 100 on the 2427 label. Absolute RF frequency is UNKNOWN.
4. `.88` recorded that line in four valid ON windows. Five windows, including both 2425 placement attempts that were not the FREQ override, returned `ERR incomplete`.
5. The SLZB-06 did not show the host a decoded PHY frame. Recognition is NOT_PROVEN.
6. Frame acceptance is NOT_PROVEN.
7. The digital FCS is `0x2F41` for `02 00 7e`. The SLZB-06 did not report a CRC.
8. The PSDU `02007e412f` did not come back. This frame is an ACK, so it has no application payload.
9. The SLZB amplitude question was not answered: only peak 400 was sent, and no frame was reported. On `.88`, peaks 400, 100, and 20 all kept a correlation ratio above 1.5. RMS did not follow the IQ peak. These numbers are IQ counts, not dBm.
10. Still missing: a loader large enough for a data frame, a placement whose chip correlation sits on the Zigbee channel label, a host indication that can report an ACK, and any NWK, security, or ZCL path. Those last three were out of scope. PASS-F was not run.

## Files

`scripts/phy170.py` builds the waveform and ran the air path. `analysis/digital.json`, `analysis/known_802154_reference.iq`, `analysis/summary.json`, and `captures/rows.jsonl` are the records. The six CRC-valid windows are in `captures/`.

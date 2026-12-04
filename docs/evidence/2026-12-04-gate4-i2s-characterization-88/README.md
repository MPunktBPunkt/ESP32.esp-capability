# Gate 4 on `.88` — 2026-12-04

Characterization of the GPIO4 I2S pad that Gate 3 already matched. Same pin, no external wire. Not a CAP16, IQ, RF, or PLL result. 288 kHz is the highest rate this run matched. It is not a hardware maximum.

| Item | Value |
|------|--------|
| Board | ESP32-S3 `.88`, MAC `68:b6:b3:29:33:9c`, module N8R2, quad PSRAM |
| USB | QinHeng CH343 `1a86:55d3`, serial `54CE026242`, `/dev/ttyACM0` |
| Before flash | ESP32.esp-iq `0.3.4`, `sketchUsed` 1286064, `iqEnabled` true, `sysState` ready. `pre-status.json` |
| esptool `read-mac` | `68:b6:b3:29:33:9c` on `/dev/ttyACM0` before the write |
| Capability app | `0.6.0`, git `b81156ea1fa8`, build `2026-12-04T16:32:05Z`, IDF v5.5.5, size 1300048, SHA-256 `104a63596ee74ae74e3f9dd1b62aa2b58dbd3bff32aadb420012f6ab7f607087` |
| Flash | esptool 5.3.1, app only at `0x10000`, `--flash-mode keep --flash-freq keep --flash-size keep`. NVS, otadata, and the partition table were not rewritten |
| `.89` | not opened. After the restore it still answered as `0.3.8`, MAC `68B6B32BC568`, `sketchUsed` 1294304 |

`post-status.json`: version `0.6.0`, same MAC, `sketchUsed` 1300048. The stored name stayed `Esp-iq` because NVS was not erased. `original_firmware` in the evidence JSON stays null. The replaced image is iq `0.3.4`, SHA-256 `d263855a2a7bd4057eb3d6650740dc8eeeff99623f818be3f65331d772221a5a`, size 1286064.

## Path and clocks

I2S0 master, Philips. Dout and din are both GPIO4. BCLK and WS stay `I2S_GPIO_UNUSED`. DMA is 6 descriptors of 240 frames. Source clock reported by the driver: `sclk` 160000000.

`mclk_multiple` is 384 for 24-bit and 256 otherwise. `bclk_div` is 8. The 32-bit step did not need the 512 fallback. Mono is `I2S_SLOT_MODE_MONO` with `I2S_STD_SLOT_LEFT`.

JSON fields: `w` bits, `s` slots, `hz`, `tx`/`rx` slot-samples, `c` compared, `m` mismatches, `e` `on_recv` events, `o` overflow, `t` timeout, `er` errors, `us` duration, `B` received bytes per second, `k` driver `bclk_hz`, `z` class (`p` match, `r` API rejected), `mm` mclk multiple when it is not 256, `why` the driver error when `z` is `r`.

`B` is received bytes over `us`. Received bytes are `rx * (w / 8)`. Slot-samples/s are `rx * 1000000 / us`. Events/s are `e * 1000000 / us`. Configured bytes/s are `hz * slots * (w / 8)` for these frames. None of these is an IQ sample rate, and `k` is not a CAP16 rate.

## Pattern

Stereo, each frame `n`, little-endian: slot 0 is `n` masked to the width. Slot 1 cycles `0x0000…`, `0xFFFF…`, `0xAAAA…`, `0x5555…` masked to the width. The compare starts at frame 1, so `c` is two slot-samples below `tx`.

Mono: even samples are a counter, odd samples cycle `FFFF`, `AAAA`, `5555`, `0000`. The compare starts at sample 1. The stored bytes matched that pattern. This does not measure a second slot.

## Same boot

`SYSTEM.INFO` at `timestamp_ms` 7332, git `b81156ea1fa8`. Then width 7488, rate 15926, width repeat 56997, rate repeat 57262.

## Results

Both runs. Every `p` row has `m` 0, `o` 0, `t` 0, `er` 0, `e` 3.

| width | slots | rate | TX | RX | compared | mismatch | events | result |
|-------|-------|------|----|----|----------|----------|--------|--------|
| 16 | 2 | 48000 | 1440 | 1440 | 1438 | 0 | 3 | PASS / MEASURED |
| 24 | 2 | 48000 | 1440 | 1440 | 1438 | 0 | 3 | PASS / MEASURED |
| 32 | 2 | 48000 | 1440 | 1440 | 1438 | 0 | 3 | PASS / MEASURED |
| 16 | 1 | 48000 | 720 | 720 | 719 | 0 | 3 | PASS / MEASURED |
| 16 | 2 | 96000 | 1440 | 1440 | 1438 | 0 | 3 | PASS / MEASURED |
| 16 | 2 | 192000 | 1440 | 1440 | 1438 | 0 | 3 | PASS / MEASURED |
| 16 | 2 | 288000 | 1440 | 1440 | 1438 | 0 | 3 | PASS / MEASURED |
| 16 | 2 | 336000 | 0 | 0 | 0 | — | 0 | NOT_SUPPORTED |
| 16 | 2 | 384000 | 0 | 0 | 0 | — | 0 | NOT_SUPPORTED |

768 kHz and above were not sent to the driver. The ladder stopped when 384 kHz was rejected, then probed between 192 kHz and 384 kHz. Those higher steps are `NOT_TESTED`, not `NOT_SUPPORTED`.

Driver `k` on the matching rows: 16-bit stereo `hz * 32` (1536000, 3072000, 6144000, 9216000), 24-bit `hz * 48` (2304000), 32-bit `hz * 64` (3072000). Mono kept `k` at 1536000, the same figure Gate 2 reported for a 2-byte frame.

`B` by run, first then repeat:

| config | us | B |
|--------|----|---|
| 16/2/48 kHz width open | 15016, 15015 | 191795, 191808 |
| 24/2/48 kHz | 15017, 15017 | 287673, 287673 |
| 32/2/48 kHz | 15017, 15017 | 383565, 383565 |
| 16/1/48 kHz | 15004, 15014 | 95974, 95910 |
| 16/2/48 kHz width close | 15015, 15015 | 191808, 191808 |
| 16/2/48 kHz rate open | 15015, 15015 | 191808, 191808 |
| 16/2/96 kHz | 7514, 7515 | 383284, 383233 |
| 16/2/192 kHz | 3764, 3764 | 765143, 765143 |
| 16/2/288 kHz | 2515, 2514 | 1145129, 1145584 |

Configured bytes/s at 288 kHz is 1152000. The two measured values are 1145129 and 1145584. The gap is the transfer window, not a mismatched sample.

336 kHz and 384 kHz both returned `ESP_ERR_INVALID_ARG` before any sample moved. That is the driver refusing the clock. It is not an integrity failure. Nothing between 288 kHz and 336 kHz was run, so 288 kHz is only the highest tested match.

Internal heap moved across the calls. PSRAM free stayed 2084932 on every call. That is not a leak measurement.

The 16-bit stereo 48 kHz reference matched at the start of each command and again after the width variants. The run was not stopped.

## What this does not show

No external wire. No rate above 288 kHz with a matched pattern. No claim that 336 kHz is the first integer the clock math rejects. No CAP16, IQ, RF, PLL, BLE, or Zigbee result. An I2S bit clock is not an IQ sample rate.

## Restore

The capability app was replaced with iq `0.3.4`. esptool verified the hash. `restored-status.json`: version `0.3.4`, MAC `68B6B329339C`, `sketchUsed` 1286064, `iqEnabled` true, `sysState` ready, module `iq`, phase `5-remote-iqtx`.

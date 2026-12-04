# Gate 2 on `.88` — 2026-12-04

Pin-free I2S0 RX through the IDF `i2s_channel` driver, with `on_recv` counted, then the original app restored. `.89` was not opened.

| | |
|--|--|
| Board | `.88`, USB serial `54CE026242`, `/dev/ttyACM0` |
| MAC | `68:b6:b3:29:33:9c` |
| Original app | ESP32.esp-iq `0.3.4`, file `iq.0.3.4.esp32s3.bin`, size 1286064, SHA-256 `d263855a2a7bd4057eb3d6650740dc8eeeff99623f818be3f65331d772221a5a` |
| Capability app | `0.4.0`, git `2a7addaa3ff2`, build `2026-12-04T15:44:40Z`, size 1288864, SHA-256 `854d65beb29e26f308872463ca1889d6b416bd67424b1ce226bf50fd88aa4a64` |
| Flash | esptool 5.3.1, chip ESP32-S3, app only at `0x10000`, `--flash-mode keep --flash-freq keep --flash-size keep`. NVS, otadata, and the partition table were not rewritten. |
| Core | Arduino-ESP32 3.3.11. The running image reported ESP-IDF `v5.5.5`. |

`original_firmware` inside each device JSON is null on purpose. This file is the campaign record that supplies it.

This is not a pin measurement, not a sample-integrity check, and not an IQ or RF result. `meas_Bps` is `bytes_read * 1000000 / duration_us`. `dma_recv` is the sum of `on_recv` sizes. `dma_ev` is the number of those callbacks. A configured rate is the driver's setting. The measured rate is the byte count over the read time.

No GPIO was passed to the driver. There is no external wire on this board, and no free pin was identified, so none was driven. Every read buffer was entirely zero (`nz` 0). That is what an unconnected DIN shifted in. It is not a checked pattern.

## Before

`pre-status.json`: name `Esp-iq`, version `0.3.4`, MAC `68B6B329339C`, `sketchUsed` 1286064, `iqEnabled` true, `sysState` ready.

## Capability image

`post-status.json`: version `0.4.0`, same MAC, address `192.168.178.88`, Wi-Fi connected, module `capability`, git `2a7addaa3ff2`, `sketchUsed` 1288864. The stored device name stayed `Esp-iq` because NVS was not erased.

HTTP `GET /api/capability/run`:

| Test | Result | Classification | Measurement |
|------|--------|----------------|-------------|
| `SYSTEM.INFO` | PASS | MEASURED | same N8R2 board as Gate 0, IDF `v5.5.5`, git `2a7addaa3ff2` |
| `PERIPHERAL.I2S.RX` | PASS | MEASURED | six steps below, `err` 0, `ovf` 0 |
| `PERIPHERAL.I2S.RX` again | PASS | MEASURED | same steps, same boot |

Both RX calls finished in the same boot (`timestamp_ms` 7606 and 8934, after `SYSTEM.INFO` at 7484). The status after the second call was still `0.4.0` / `2a7addaa3ff2`.

Configuration: I2S0 RX, standard Philips, master, all five GPIOs `I2S_GPIO_UNUSED`. DMA pool requested as 6 descriptors of 240 frames. `on_recv` and `on_recv_q_ovf` were registered from IRAM and only increment DRAM counters. `dma_isr` is `hooked`. On every step `dma_recv` equals `bytes`. `ovf` is 0. The driver reported `clk_src` 6 (`SOC_MOD_CLK_PLL_F160M` in this header) and `sclk_hz` 160000000. Those clock fields are driver-reported, not an external count.

`cfg_Bps` is `sample_rate_hz` times the DMA frame size taken from `i2s_channel_get_info` after init. It is not a guessed width.

| Step | bits | slots | configured Hz | frame bytes | configured B/s | driver `bclk_hz` | bytes | µs | measured B/s | `dma_ev` |
|------|------|-------|---------------|-------------|----------------|------------------|-------|----|--------------|----------|
| 1 | 16 | 2 | 48000 | 4 | 192000 | 1536000 | 38400 | 200045 / 200045 | 191956 / 191956 | 40 / 40 |
| 2 | 16 | 2 | 96000 | 4 | 384000 | 3072000 | 76800 | 200046 / 200045 | 383911 / 383913 | 80 / 80 |
| 3 | 16 | 2 | 192000 | 4 | 768000 | 6144000 | 153600 | 200049 / 200044 | 767811 / 767831 | 160 / 160 |
| 4 | 24 | 2 | 48000 | 6 | 288000 | 2304000 | 57600 | 200065 / 200065 | 287906 / 287906 | 40 / 40 |
| 5 | 32 | 2 | 48000 | 8 | 384000 | 3072000 | 76800 | 200084 / 200084 | 383838 / 383838 | 40 / 40 |
| 6 | 16 | 1 | 48000 | 2 | 96000 | 1536000 | 19200 | 200018 / 200017 | 95991 / 95991 | 40 / 40 |

The two numbers in µs and measured B/s are the first call and the repeat. The largest gap between measured and configured byte rate is 189 B/s at 192 kHz (under 0.03%). `bclk_hz` for 16-bit stereo is `sample_rate_hz * 32` on both runs. The 24-bit step's frame is 6 bytes and its `bclk_hz` is `48000 * 48`, so this driver stored 24-bit slots, not 32-bit slots. The 32-bit step's frame is 8 bytes and `bclk_hz` is `48000 * 64`.

The mono step stored 2 bytes per frame. Its reported `bclk_hz` stayed 1536000, the same figure as 16-bit stereo. The DMA width changed. The driver-reported bit clock did not. That is not a measurement of a pin clock.

Heap around the calls was 2324916 then 2324932, and 2324648 then 2324660. `esp_get_free_heap_size` includes PSRAM. That is not a leak measurement.

`integrity` is `NOT_TESTED`. Nothing compared a known pattern. `loopback` is `NOT_TESTED`. No pad was routed and no wire was added.

192 kHz is the top step this ladder was allowed to run. It passed. It is not a measured maximum of the I2S hardware, and it is not a CAP16, IQ, or RF sample rate.

An earlier image from this session, `82c17b488f4d`, ran the same five stereo steps and then dropped the mono line because the measurement buffer closed first. Those files are not copied here. This record is `2a7addaa3ff2`, which keeps the mono step.

## After

`restored-status.json`: version `0.3.4`, same MAC, `sketchUsed` 1286064, `iqEnabled` true, Wi-Fi connected, `sysState` ready. esptool verified the written app hash before the hard reset.

`.89` was not opened and not flashed. HTTP during the restore showed version `0.3.8`, MAC `68:b6:b3:2b:c5:68`.

No technology-audit entry. The run shows that this IDF driver accepts a pin-free I2S0 RX channel, that an IRAM `on_recv` counts every buffer the read consumed, and that the read duration tracks the configured byte rate for the six settings above. The bytes were zeros. It does not add a pin, integrity, or IQ fact. `A-2026-139` was not reused.

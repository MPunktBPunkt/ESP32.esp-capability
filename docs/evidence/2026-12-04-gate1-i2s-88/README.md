# Gate 1 on `.88` — 2026-12-04

Pin-free I2S0 TX through the IDF `i2s_channel` driver, then the original app restored. `.89` was not opened.

| | |
|--|--|
| Board | `.88`, USB serial `54CE026242`, `/dev/ttyACM0` |
| MAC | `68:b6:b3:29:33:9c` |
| Original app | ESP32.esp-iq `0.3.4`, file `iq.0.3.4.esp32s3.bin`, size 1286064, SHA-256 `d263855a2a7bd4057eb3d6650740dc8eeeff99623f818be3f65331d772221a5a` |
| Capability app | `0.3.0`, git `79a400f053ad`, build `2026-12-04T15:05:55Z`, size 1283872, SHA-256 `e346b41a552ecd5a4dba13488e0021c81e4ea2a22e6963a1b3d426b4cb219cf3` |
| Flash | esptool 5.3.1, chip ESP32-S3, app only at `0x10000`, `--flash-mode keep --flash-freq keep --flash-size keep`. NVS, otadata, and the partition table were not rewritten. |
| Core | Arduino-ESP32 3.3.11. The running image reported ESP-IDF `v5.5.5`. |

`original_firmware` inside each device JSON is null on purpose. This file is the campaign record that supplies it.

This is not a pin measurement, not a sample-integrity check, and not an IQ or RF result. `meas_Bps` is `bytes_written * 1000000 / duration_us`. A configured rate is the driver's setting. The measured rate is that byte count over the write time.

## Before

`pre-status.json`: name `Esp-iq`, version `0.3.4`, MAC `68B6B329339C`, `sketchUsed` 1286064, module `iq`, `sysState` ready.

## Capability image

`post-status.json`: version `0.3.0`, same MAC, address `192.168.178.88`, Wi-Fi connected, module `capability`, git `79a400f053ad`, `sketchUsed` 1283872. The stored device name stayed `Esp-iq` because NVS was not erased.

HTTP `GET /api/capability/run`:

| Test | Result | Classification | Measurement |
|------|--------|----------------|-------------|
| `SYSTEM.INFO` | PASS | MEASURED | same N8R2 board as Gate 0, IDF `v5.5.5`, git `79a400f053ad` |
| `PERIPHERAL.I2S` | PASS | MEASURED | three steps below, `err` 0 |
| `PERIPHERAL.I2S` again | PASS | MEASURED | same steps, same boot |

Both I2S calls finished in the same boot (`timestamp_ms` 4929 and 6114). The status after the second call was still `0.3.0` / `79a400f053ad`.

Configuration on every step: I2S0, standard Philips, 16-bit, two slots, all five GPIOs `I2S_GPIO_UNUSED`. DMA pool from `i2s_channel_get_info`: 6 descriptors, 240 frames, 5760 bytes. `dma_isr` is `not_hooked`, so `dma_sent` stays 0. The driver reported `clk_src` 6 (`SOC_MOD_CLK_PLL_F160M` in this header) and `sclk_hz` 160000000. Those clock fields are driver-reported, not an external count.

| Step | configured Hz | configured B/s | driver `bclk_hz` | bytes | µs | measured B/s | frames (bytes/4) |
|------|---------------|----------------|------------------|-------|----|--------------|------------------|
| 1 | 8000 | 32000 | 256000 | 11520 | 359684 / 359675 | 32028 / 32028 | 2880 |
| 2 | 16000 | 64000 | 512000 | 18240 | 284839 / 284839 | 64036 / 64036 | 4560 |
| 3 | 48000 | 192000 | 1536000 | 44160 | 229946 / 229943 | 192045 / 192047 | 11040 |

`bclk_hz` is `sample_rate_hz * 32` on both runs. The largest gap between measured and configured byte rate is 28 B/s at 8 kHz (under 0.1%). Heap around the call was 2326336 then 2326352, and 2325960 then 2326136. `esp_get_free_heap_size` includes PSRAM. That is not a leak measurement.

`integrity` is `NOT_TESTED`. Nothing read the buffer back. `loopback` is `NOT_TESTED`. No pad was routed and no wire was added.

48 kHz is the top step this ladder was allowed to run. It passed. It is not a measured maximum of the I2S hardware, and it is not a CAP16, IQ, or RF sample rate.

Earlier images from the same session are not this record. They are not copied here.

## After

`restored-status.json`: version `0.3.4`, same MAC, `sketchUsed` 1286064, module `iq`, `iqEnabled` true, Wi-Fi connected, `sysState` ready. esptool verified the written app hash before the hard reset.

`.89` was not opened and not flashed. HTTP during the restore showed version `0.3.8`, MAC `68:b6:b3:2b:c5:68`.

No technology-audit entry. The run shows that this IDF driver accepts a pin-free I2S0 TX channel and that the write duration tracks the configured audio byte rate. It does not add a chip fact beyond that lab record. `A-2026-139` was not reused.

# I2S and DMA in this tree

Checked against Arduino-ESP32 3.3.11, the core this sketch builds with. Gate 0 reported `esp_get_idf_version()` as `v5.5.5` on `.88`. This file does not upgrade the core and does not treat a header as a hardware result.

## What is already in the tree

`esp-capability` and the vendored `esp-hub-base` do not call I2S or GDMA. There is no second driver to wrap. The test talks to the IDF channel driver directly from `src/hw/I2sDma.cpp`. The engine only classifies the sample.

## API that this core actually exports

| Piece | What this core has |
|-------|--------------------|
| Controller | `SOC_I2S_NUM` 2, hardware version 2. The test uses `I2S_NUM_0` only. |
| Driver | `driver/i2s_std.h` and `driver/i2s_common.h`: `i2s_new_channel`, `i2s_channel_init_std_mode`, `i2s_channel_write`, `i2s_channel_enable` / `disable`. |
| Legacy | `driver/i2s.h` is present and marked deprecated. It is not used. |
| DMA | Not a separate call. `i2s_chan_config_t.dma_desc_num` and `dma_frame_num` are the DMA buffers. `i2s_channel_get_info` returns `total_dma_buf_size` once they exist. The test asks for 6 descriptors of 240 stereo frames. |
| Clock | `I2S_CLK_SRC_DEFAULT` on this S3 header is `PLL_F160M`. Helper fields are `sample_rate_hz`, `mclk_multiple` 256, `bclk_div` 8. `sclk_hz` and `bclk_hz` in the channel info are driver-reported, not an external count. |
| Format | Standard Philips, 16-bit, stereo, both slots. Byte rate used for comparison is `sample_rate_hz * 4`. |
| Callback | `sdkconfig` sets `CONFIG_I2S_ISR_IRAM_SAFE`. The recorded image does not register `on_sent`. `dma_sent` stays 0. |
| Pins | All five pins are `I2S_GPIO_UNUSED`. No pad is routed. External loopback is not wired. |

## What one run is allowed to say

`meas_Bps` is `bytes_written / write_duration`. On this IDF driver the whole write, including the first DMA pool, blocked at the sample clock. Subtracting the pool made a matching clock look like half rate. `dma_bytes` is still the allocated pool from `i2s_channel_get_info`.

Each call writes one DMA buffer and waits at most 80 ms. A single write of the whole transfer is not used: a missed completion would otherwise repeat that timeout once per buffer. The step also stops after 800 ms.

`dma_sent` stays 0. The DMA ISR is not hooked, so a run does not count completions. `dma_bytes` is the pool `i2s_channel_get_info` reported after init. The recorded observation is the write duration against the configured byte rate, plus that allocated pool. It is not a capture of the pin and it is not an ISR count. A write that blocks at the sample clock is consistent with the driver waiting on its own queue. It does not by itself prove that a DMA completion interrupt ran.

## Why the callback was left off

This core's `sdkconfig` sets `CONFIG_I2S_ISR_IRAM_SAFE`. The header says the callback and anything it calls must be in IRAM, and the variables it touches must be in SRAM. A callback compiled into flash reboots the chip, because the ISR runs with the flash cache off. Gate 1 therefore did not register `on_sent`.

`PERIPHERAL.I2S.RX` registers `on_recv` and `on_recv_q_ovf`. Both functions are `IRAM_ATTR` and only increment a `DRAM_ATTR` counter. They do not log, allocate, or call into flash. `dma_ev` is that counter. If it stays 0, the result is not a DMA-ISR result, even when `i2s_channel_read` returns bytes.

## RX test

`PERIPHERAL.I2S.RX` is an I2S0 standard RX channel, Philips, master, pins `I2S_GPIO_UNUSED`. No pad is routed. There is no external wire on `.88`, and this board's free GPIOs are not identified, so the test does not drive a pin. Loopback and integrity stay `NOT_TESTED`. Bytes read from an unconnected DIN are not a known pattern. `nz` counts nonzero bytes in the read buffer and is not an integrity result.

The 16-bit stereo ladder is 48 kHz, then 96 kHz, then 192 kHz. A step that is not paced, or whose `on_recv` count is 0, stops the ladder. That stop is not a measured hardware maximum. After the 48 kHz 16-bit step is stable, one 48 kHz step each is attempted for 24-bit stereo (`mclk_multiple` 384, because this header says 24-bit needs a multiple of 3), 32-bit stereo, and 16-bit mono (`I2S_SLOT_MODE_MONO`, left slot). `cfg_Bps` is `sample_rate_hz` times the DMA frame size from `i2s_channel_get_info`, not a guessed width. `meas_Bps` is `bytes_read / duration`.

## GPIO matrix, not used

The S3 signal map in this core names the I2S0 pads. Nothing in the test connects them.

| Signal | Index |
|--------|-------|
| `I2S0O_BCK_OUT` / `I2S0O_BCK_IN` | 22 |
| `I2S0O_WS_OUT` / `I2S0O_WS_IN` | 24 |
| `I2S0O_SD_OUT` / `I2S0I_SD_IN` | 25 |
| `I2S0I_BCK_OUT` / `I2S0I_BCK_IN` | 26 |
| `I2S0I_WS_OUT` / `I2S0I_WS_IN` | 27 |

Sharing index 25 means the TX data-out and RX data-in signals are the same matrix index on this header. That is not a measured pad loopback. No GPIO number was passed to `i2s_std_gpio_config_t`.

## Other IDF pieces, headers only

Checked in Arduino-ESP32 3.3.11 / the IDF v5.5.5 headers this sketch builds against. None of these are called by a test. Presence is not a runtime result.

| Piece | Header in this core | Called |
|-------|---------------------|--------|
| GPTimer | `driver/gptimer.h`, `gptimer_new_timer`. Gate 0 already ran one on-chip window against `esp_timer`. | not again in Gate 2 |
| RMT | `driver/rmt_tx.h`, `driver/rmt_rx.h`, `rmt_new_tx_channel` / `rmt_new_rx_channel` | no |
| PCNT | `driver/pulse_cnt.h`, `pcnt_new_unit` | no |
| Async memcpy | `esp_async_memcpy.h`, `esp_async_memcpy_install_gdma_ahb` | no |
| GPIO matrix | `soc/gpio_sig_map.h` indices above. The I2S driver routes pads itself when a GPIO is set. | Gate 3 sets GPIO4 as dout and din. This sketch does not write the matrix indices |

These are candidates for a later clock or external-signal experiment. They are not a better measured path to CAP16. CAP16 in ESP32.esp-iq is the modem dump (`dump_once`, 4096 samples, rate codes for 16/40/80 MS/s), not this I2S standard channel.

The pin-free TX and RX commands do not compare a buffer. A counter written by those commands is not a checked sequence. `PERIPHERAL.I2S.LOOPBACK` does compare. See Gate 3.

A failed higher rate stops the ladder. That failure is a driver or configuration result for that setting, not a silicon maximum and not an IQ or RF sample rate.

## Recorded runs

Gate 1: `docs/evidence/2026-12-04-gate1-i2s-88`. Image `0.3.0` / `79a400f053ad` on `.88`, then iq `0.3.4` restored. Two HTTP runs, both PASS / MEASURED, at 8, 16, and 48 kHz. 48 kHz is the top of that ladder, not a measured hardware maximum. `on_sent` was not registered.

Gate 2: `docs/evidence/2026-12-04-gate2-i2s-88`. Image `0.4.0` / `2a7addaa3ff2` on `.88`, then iq `0.3.4` restored. Two HTTP runs of `PERIPHERAL.I2S.RX`, both PASS / MEASURED, same boot. `on_recv` counts matched `bytes_read` on every step. The ladder was 16-bit stereo at 48, 96, and 192 kHz, then 24-bit stereo, 32-bit stereo, and 16-bit mono at 48 kHz. The 24-bit DMA frame was 6 bytes, so the slot was not widened to 32 bits. The mono DMA frame was 2 bytes while the driver still reported the stereo `bclk_hz`. Every buffer was zero. 192 kHz is the top of this ladder, not a measured hardware maximum. Integrity and loopback stay `NOT_TESTED` for that pin-free run.

Gate 3: `docs/evidence/2026-12-04-gate3-i2s-loopback-88`. Image `0.5.0` / `bbc4849a7233` on `.88`, then iq `0.3.4` restored. Two HTTP runs of `PERIPHERAL.I2S.LOOPBACK`, both PASS / MEASURED, same boot. Dout and din were both GPIO4. BCLK and WS were not pinned. No external wire. The pattern is a slot-0 counter and slot 1 `0000/FFFF/AAAA/5555`. Each step sent and received 1440 samples, compared 1438, mismatch 0, three `on_recv` events. Rates were 8, 16, and 48 kHz. 48 kHz is the top of this ladder, not a measured hardware maximum, and not an IQ sample rate.

Gate 4: `docs/evidence/2026-12-04-gate4-i2s-characterization-88`. Image `0.6.0` / `b81156ea1fa8` on `.88`, then iq `0.3.4` restored. Two runs each of `PERIPHERAL.I2S.WIDTH` and `PERIPHERAL.I2S.RATE`, same boot. The GPIO4 path was unchanged. 24-bit stereo, 32-bit stereo, and 16-bit mono left matched at 48 kHz. 16-bit stereo matched at 96, 192, and 288 kHz. 336 kHz and 384 kHz were rejected with `ESP_ERR_INVALID_ARG` before any sample. 288 kHz is the highest tested match, not a hardware maximum, and not an IQ sample rate.

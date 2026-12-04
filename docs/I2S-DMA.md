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

`dma_sent` stays 0. The DMA ISR is not hooked, so a run does not count completions. `dma_bytes` is the pool `i2s_channel_get_info` reported after init. The recorded observation is the write duration against the configured byte rate, plus that allocated pool. It is not a capture of the pin.

Data integrity is `NOT_TESTED`. Nothing reads the buffer back. A counter written into the TX buffer is not a checked sequence.

A failed higher rate stops the ladder. That failure is a driver or configuration result for that setting, not a silicon maximum and not an IQ or RF sample rate.

## Recorded run

`docs/evidence/2026-12-04-gate1-i2s-88`. Image `0.3.0` / `79a400f053ad` on `.88`, then iq `0.3.4` restored. Two HTTP runs, both PASS / MEASURED, at 8, 16, and 48 kHz. 48 kHz is the top of this ladder, not a measured hardware maximum.

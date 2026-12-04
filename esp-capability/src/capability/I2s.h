#pragma once

#include "Evidence.h"

#include <stdint.h>

namespace cap {

/** One TX write. The engine does not touch I2S. */
struct I2sStep {
    bool ran;
    bool write_ok;
    uint32_t configured_hz;
    uint32_t configured_Bps;
    uint32_t driver_bclk_hz;
    uint32_t bytes_written;
    uint32_t dma_bytes_sent;
    int64_t duration_us;
    uint32_t error_count;
};

/**
 * Pin-free I2S0 TX through the IDF channel driver.
 * dma_bytes_sent counts on_sent bytes during the write, not a pin capture.
 */
struct I2sSample {
    bool init_ok;
    bool enabled;
    bool stop_ok;
    uint32_t dma_desc_num;
    uint32_t dma_frame_num;
    uint32_t dma_buf_bytes;
    uint32_t driver_sclk_hz;
    uint32_t clk_src;
    uint32_t heap_before;
    uint32_t heap_after;
    /** True only if on_sent was registered. This image leaves it false. */
    bool callback_used;
    char api_error[40];
    I2sStep steps[3];
    unsigned step_count;
};

/** True when this step's write was paced by the DMA callback and the sample clock. */
bool i2sStepStable(const I2sStep& step, uint32_t dma_buf_bytes, bool callback_used = false);

Result classifyI2s(const I2sSample& sample, Evidence& evidence);

}  // namespace cap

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

/** One RX read. The engine does not touch I2S. */
struct I2sRxStep {
    bool ran;
    bool read_ok;
    uint32_t configured_hz;
    uint32_t data_bits;
    uint32_t slots;
    uint32_t configured_Bps;
    uint32_t driver_bclk_hz;
    uint32_t bytes_read;
    uint32_t dma_bytes;
    uint32_t dma_events;
    uint32_t dma_ovf;
    uint32_t nonzero_bytes;
    uint32_t desc_bytes;
    int64_t duration_us;
    uint32_t error_count;
};

/**
 * Pin-free I2S0 RX. dma_events counts on_recv calls during the read.
 * A paced read with dma_events still 0 is not a DMA-ISR result.
 */
struct I2sRxSample {
    bool init_ok;
    bool enabled;
    bool stop_ok;
    bool callback_used;
    uint32_t dma_desc_num;
    uint32_t dma_frame_num;
    uint32_t driver_sclk_hz;
    uint32_t clk_src;
    uint32_t heap_before;
    uint32_t heap_after;
    char api_error[48];
    I2sRxStep steps[6];
    unsigned step_count;
};

/** True when this read was paced and on_recv counted the same transfer. */
bool i2sRxStepStable(const I2sRxStep& step);

Result classifyI2sRx(const I2sRxSample& sample, Evidence& evidence);

/**
 * One pad loopback. Slot 0 is a frame counter. Slot 1 is 0000/FFFF/AAAA/5555.
 * mismatch_count is the direct compare. A swapped slot order is not a pass.
 */
struct I2sLoopStep {
    bool ran;
    bool marker_found;
    bool slot_swapped;
    uint32_t configured_hz;
    uint32_t pin_tx;
    uint32_t pin_rx;
    uint32_t sent_samples;
    uint32_t recv_samples;
    uint32_t compared_samples;
    uint32_t mismatch_count;
    uint32_t first_sample;
    uint32_t expected;
    uint32_t actual;
    uint32_t align_bytes;
    uint32_t dma_events;
    uint32_t dma_ovf;
    int64_t duration_us;
    uint32_t error_count;
};

struct I2sLoopSample {
    bool init_ok;
    bool stop_ok;
    bool callback_used;
    uint32_t pin_tx;
    uint32_t pin_rx;
    uint32_t dma_desc_num;
    uint32_t dma_frame_num;
    uint32_t heap_before;
    uint32_t heap_after;
    char api_error[48];
    I2sLoopStep steps[3];
    unsigned step_count;
};

bool i2sLoopStepOk(const I2sLoopStep& step);

Result classifyI2sLoop(const I2sLoopSample& sample, Evidence& evidence);

/**
 * One GPIO4 pad configuration.
 * accepted is the driver taking the config. A later mismatch is a separate fact.
 * s=1 is the left slot. s=2 is both slots.
 */
struct I2sCharStep {
    bool ran;
    bool accepted;
    bool marker_found;
    bool slot_swapped;
    uint32_t configured_hz;
    uint32_t data_bits;
    uint32_t slots;
    uint32_t mclk_multiple;
    uint32_t bclk_hz;
    uint32_t desc_bytes;
    uint32_t sent_samples;
    uint32_t recv_samples;
    uint32_t compared_samples;
    uint32_t mismatch_count;
    uint32_t first_sample;
    uint32_t expected;
    uint32_t actual;
    uint32_t align_bytes;
    uint32_t dma_events;
    uint32_t dma_ovf;
    uint32_t timeout_count;
    int64_t duration_us;
    uint32_t error_count;
    char err_name[24];
};

struct I2sCharSample {
    bool init_ok;
    bool stop_ok;
    bool callback_used;
    uint32_t pin_tx;
    uint32_t pin_rx;
    uint32_t dma_desc_num;
    uint32_t dma_frame_num;
    uint32_t sclk_hz;
    uint32_t heap_internal_before;
    uint32_t heap_internal_after;
    uint32_t psram_before;
    uint32_t psram_after;
    char api_error[48];
    I2sCharStep steps[8];
    unsigned step_count;
};

bool i2sCharStepOk(const I2sCharStep& step);

Result classifyI2sWidth(const I2sCharSample& sample, Evidence& evidence);
Result classifyI2sRate(const I2sCharSample& sample, Evidence& evidence);

}  // namespace cap

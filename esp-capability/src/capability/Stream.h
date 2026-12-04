#pragma once

#include "Evidence.h"

#include <stdint.h>

namespace cap {

static const unsigned kStreamSteps = 12;

/**
 * One RAM-to-PSRAM AHB-GDMA stream step.
 * sustain is the 5 s ping-pong. A step with sustain clear is a short
 * back-to-back block measurement, not the rate gate.
 */
struct StreamStep {
    bool ran;
    bool accepted;
    bool rejected;
    bool sustain;
    bool full_check;
    uint32_t block;
    uint32_t psram_bytes;
    uint32_t copies;
    uint32_t mismatches;
    uint32_t drops;
    uint32_t duplicates;
    uint32_t overruns;
    uint32_t late32;
    uint32_t late80;
    uint32_t late160;
    uint32_t timeouts;
    uint32_t dma_errors;
    uint32_t first_off;
    uint32_t last_seq;
    int64_t duration_us;
    int64_t dma_wait_us;
    int64_t verify_us;
    char why[24];
};

struct StreamSample {
    char engine[8];
    char api[16];
    int core;
    int buffers;
    uint32_t psram_total;
    uint32_t heap_internal_before;
    uint32_t heap_internal_after;
    uint32_t psram_before;
    uint32_t psram_after;
    unsigned step_count;
    StreamStep steps[kStreamSteps];
    char api_error[32];
};

Result classifyMemStream(const StreamSample& sample, Evidence& evidence);

}  // namespace cap

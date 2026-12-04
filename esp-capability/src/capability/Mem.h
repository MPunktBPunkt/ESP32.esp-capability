#pragma once

#include "Evidence.h"

#include <stdint.h>

namespace cap {

static const unsigned kMemSteps = 20;

/**
 * One sized copy on one path.
 * path is rr, pp, rp, or pr (internal RAM and PSRAM).
 * A step that was not allocated has accepted and rejected clear.
 * A step the DMA call rejected has rejected set and is not an integrity failure.
 */
struct MemStep {
    bool ran;
    bool accepted;
    bool rejected;
    bool sustain;
    char path[3];
    uint32_t block;
    uint32_t copies;
    uint32_t mismatches;
    uint32_t timeouts;
    uint32_t overruns;
    uint32_t duplicates;
    uint32_t drops;
    int64_t duration_us;
    char why[24];
};

struct MemSample {
    char engine[8];
    char api[16];
    int core;
    uint32_t psram_total;
    uint32_t heap_internal_before;
    uint32_t heap_internal_after;
    uint32_t psram_before;
    uint32_t psram_after;
    unsigned step_count;
    MemStep steps[kMemSteps];
    char api_error[32];
};

Result classifyMemBurst(const MemSample& sample, Evidence& evidence);
Result classifyMemHold(const MemSample& sample, Evidence& evidence);
Result classifyMemDma(const MemSample& sample, Evidence& evidence);

}  // namespace cap

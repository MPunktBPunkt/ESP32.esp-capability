#pragma once

#include "Evidence.h"

#include <stdint.h>

namespace cap {

/**
 * One GPTimer window compared with esp_timer_get_time.
 * Both clocks are on-chip. The error is their difference, not an absolute calibration.
 */
struct TimerSample {
    bool completed;
    uint32_t resolution_hz;
    int64_t elapsed_us;
    int64_t count_delta;
    int64_t expected_counts;
    int64_t error_counts;
    char api_error[40];
};

Result classifyTimer(const TimerSample& sample, Evidence& evidence);

}  // namespace cap

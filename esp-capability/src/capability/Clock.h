#pragma once

#include "Evidence.h"

#include <stdint.h>

namespace cap {

/** Values returned by esp_clk_tree_src_get_freq_hz. Not an external frequency count. */
struct ClockSample {
    bool xtal_ok;
    bool apb_ok;
    bool cpu_ok;
    uint32_t xtal_hz;
    uint32_t apb_hz;
    uint32_t cpu_hz;
    char api_error[40];
};

Result classifyClock(const ClockSample& sample, Evidence& evidence);

}  // namespace cap

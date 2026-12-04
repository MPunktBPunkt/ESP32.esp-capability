#include "Clock.h"

#include <stdio.h>
#include <string.h>

namespace cap {

Result classifyClock(const ClockSample& sample, Evidence& evidence) {
    evidenceClear(evidence);
    char measurement[240];
    snprintf(measurement, sizeof(measurement),
             "{\"xtal_hz\":%u,\"apb_hz\":%u,\"cpu_hz\":%u,\"xtal_ok\":%s,\"apb_ok\":%s,\"cpu_ok\":%s}",
             static_cast<unsigned>(sample.xtal_hz), static_cast<unsigned>(sample.apb_hz),
             static_cast<unsigned>(sample.cpu_hz), sample.xtal_ok ? "true" : "false",
             sample.apb_ok ? "true" : "false", sample.cpu_ok ? "true" : "false");
    const bool measured = sample.xtal_ok && sample.apb_ok && sample.cpu_ok && sample.xtal_hz > 0 &&
                          sample.apb_hz > 0 && sample.cpu_hz > 0;
    if (!measured) {
        fillEvidence(evidence, "SYSTEM.CLOCK", "SYSTEM", Result::Unknown, "UNKNOWN", "LOW",
                     sample.api_error[0] ? sample.api_error : "clock_unread", "",
                     "Clock-tree API did not return three non-zero frequencies. "
                     "This is not an external frequency measurement.");
    } else {
        fillEvidence(evidence, "SYSTEM.CLOCK", "SYSTEM", Result::Pass, "MEASURED", "MEDIUM", "", "",
                     "esp_clk_tree_src_get_freq_hz returned XTAL, APB, and CPU. "
                     "These are API-reported values, not a count against an external reference.");
    }
    unsigned i = 0;
    for (; measurement[i] != 0 && i + 1 < sizeof(evidence.measurement_json); ++i) {
        evidence.measurement_json[i] = measurement[i];
    }
    evidence.measurement_json[i] = 0;
    return measured ? Result::Pass : Result::Unknown;
}

}  // namespace cap

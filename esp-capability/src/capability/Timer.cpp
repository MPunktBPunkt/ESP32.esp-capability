#include "Timer.h"

#include <stdio.h>
#include <stdlib.h>

namespace cap {
namespace {

int64_t abs64(int64_t v) { return v < 0 ? -v : v; }

}  // namespace

Result classifyTimer(const TimerSample& sample, Evidence& evidence) {
    evidenceClear(evidence);
    char measurement[320];
    snprintf(measurement, sizeof(measurement),
             "{\"resolution_hz\":%u,\"elapsed_us\":%lld,\"count_delta\":%lld,"
             "\"expected_counts\":%lld,\"error_counts\":%lld,\"completed\":%s}",
             static_cast<unsigned>(sample.resolution_hz),
             static_cast<long long>(sample.elapsed_us), static_cast<long long>(sample.count_delta),
             static_cast<long long>(sample.expected_counts),
             static_cast<long long>(sample.error_counts), sample.completed ? "true" : "false");

    Result result = Result::Unknown;
    const char* classification = "UNKNOWN";
    const char* reason = sample.api_error[0] ? sample.api_error : "timer_not_run";
    const char* note =
        "GPTimer was not compared with esp_timer. No sampling-rate claim is made.";

    if (sample.completed && sample.elapsed_us >= 90000 && sample.elapsed_us <= 150000 &&
        sample.resolution_hz > 0) {
        const int64_t tolerance = sample.expected_counts / 200 > 200 ? sample.expected_counts / 200 : 200;
        classification = "MEASURED";
        if (abs64(sample.error_counts) <= tolerance) {
            result = Result::Pass;
            reason = "";
            note = "GPTimer raw count matched esp_timer elapsed within 0.5 percent or 200 counts. "
                   "Both sources are on-chip. This does not calibrate the crystal and does not "
                   "claim an RF or ADC sample rate.";
        } else {
            result = Result::Fail;
            reason = "timer_error";
            note = "GPTimer and esp_timer disagreed beyond the tolerance. "
                   "The comparison was measured. No sample-rate capability is claimed.";
        }
    }

    fillEvidence(evidence, "SYSTEM.TIMER", "SYSTEM", result, classification,
                 result == Result::Pass ? "MEDIUM" : "LOW", reason, "", note);
    unsigned i = 0;
    for (; measurement[i] != 0 && i + 1 < sizeof(evidence.measurement_json); ++i) {
        evidence.measurement_json[i] = measurement[i];
    }
    evidence.measurement_json[i] = 0;
    return result;
}

}  // namespace cap

#include "I2s.h"

#include <stdio.h>

namespace cap {
namespace {

int64_t measuredBps(const I2sStep& step, uint32_t dma_buf_bytes) {
    if (step.duration_us <= 0 || step.bytes_written <= dma_buf_bytes) {
        return 0;
    }
    const int64_t paced = static_cast<int64_t>(step.bytes_written - dma_buf_bytes);
    return paced * 1000000 / step.duration_us;
}

bool rateClose(int64_t measured, uint32_t configured) {
    if (configured == 0 || measured <= 0) {
        return false;
    }
    const int64_t delta = measured > static_cast<int64_t>(configured)
                              ? measured - static_cast<int64_t>(configured)
                              : static_cast<int64_t>(configured) - measured;
    return delta * 10 <= static_cast<int64_t>(configured);
}

void copyMeas(Evidence& ev, const char* json) {
    unsigned i = 0;
    for (; json != 0 && json[i] != 0 && i + 1 < sizeof(ev.measurement_json); ++i) {
        ev.measurement_json[i] = json[i];
    }
    ev.measurement_json[i] = 0;
}

}  // namespace

bool i2sStepStable(const I2sStep& step, uint32_t dma_buf_bytes, bool callback_used) {
    if (!step.ran || !step.write_ok || step.error_count != 0 || dma_buf_bytes == 0) {
        return false;
    }
    if (step.bytes_written <= dma_buf_bytes) {
        return false;
    }
    if (callback_used) {
        const uint32_t slack = dma_buf_bytes;
        if (step.dma_bytes_sent == 0 || step.dma_bytes_sent > step.bytes_written + slack) {
            return false;
        }
        if (step.dma_bytes_sent + dma_buf_bytes < step.bytes_written) {
            return false;
        }
    }
    return rateClose(measuredBps(step, dma_buf_bytes), step.configured_Bps);
}

Result classifyI2s(const I2sSample& sample, Evidence& evidence) {
    evidenceClear(evidence);
    static char measurement[960];
    unsigned n = 0;
    n += static_cast<unsigned>(snprintf(
        measurement + n, sizeof(measurement) - n,
        "{\"api\":\"i2s_channel\",\"port\":0,\"mode\":\"std_philips\",\"data_bits\":16,"
        "\"slots\":2,\"gpio\":\"unused\",\"loopback\":\"NOT_TESTED\",\"integrity\":\"NOT_TESTED\","
        "\"dma_desc\":%u,\"dma_frame\":%u,\"dma_bytes\":%u,\"dma_isr\":\"%s\",\"clk_src\":%u,\"sclk_hz\":%u,"
        "\"heap_before\":%u,\"heap_after\":%u,\"steps\":[",
        static_cast<unsigned>(sample.dma_desc_num), static_cast<unsigned>(sample.dma_frame_num),
        static_cast<unsigned>(sample.dma_buf_bytes), sample.callback_used ? "hooked" : "not_hooked",
        static_cast<unsigned>(sample.clk_src),
        static_cast<unsigned>(sample.driver_sclk_hz), static_cast<unsigned>(sample.heap_before),
        static_cast<unsigned>(sample.heap_after)));

    unsigned stable = 0;
    for (unsigned i = 0; i < sample.step_count && i < 3; ++i) {
        const I2sStep& step = sample.steps[i];
        const bool ok = i2sStepStable(step, sample.dma_buf_bytes, sample.callback_used);
        if (ok) {
            ++stable;
        }
        const int64_t meas = measuredBps(step, sample.dma_buf_bytes);
        n += static_cast<unsigned>(snprintf(
            measurement + n, sizeof(measurement) - n,
            "%s{\"hz\":%u,\"cfg_Bps\":%u,\"bclk_hz\":%u,\"bytes\":%u,\"dma_sent\":%u,"
            "\"us\":%lld,\"meas_Bps\":%lld,\"err\":%u}",
            i == 0 ? "" : ",", static_cast<unsigned>(step.configured_hz),
            static_cast<unsigned>(step.configured_Bps), static_cast<unsigned>(step.driver_bclk_hz),
            static_cast<unsigned>(step.bytes_written), static_cast<unsigned>(step.dma_bytes_sent),
            static_cast<long long>(step.duration_us), static_cast<long long>(meas),
            static_cast<unsigned>(step.error_count)));
        if (n >= sizeof(measurement)) {
            break;
        }
    }
    if (n < sizeof(measurement)) {
        snprintf(measurement + n, sizeof(measurement) - n, "]}");
    }

    const char* note =
        "I2S0 TX, GPIOs unused. DMA ISR not hooked. meas_Bps is paced bytes over write time. "
        "Not a pin or RF result. Integrity NOT_TESTED.";

    Result result = Result::Unknown;
    const char* classification = "UNKNOWN";
    const char* reason = sample.api_error[0] ? sample.api_error : "i2s_not_run";

    if (!sample.init_ok) {
        reason = sample.api_error[0] ? sample.api_error : "i2s_init_failed";
        note = "I2S init failed. Driver or config result, not a silicon limit.";
    } else if (sample.step_count == 0) {
        reason = sample.api_error[0] ? sample.api_error : "i2s_not_run";
    } else if (stable == 0) {
        if (sample.callback_used && sample.steps[0].dma_bytes_sent == 0 &&
            sample.steps[0].error_count == 0) {
            reason = "dma_callback_silent";
            note = "No on_sent bytes during the write. DMA use was not shown.";
        } else {
            result = Result::Fail;
            classification = "MEASURED";
            reason = sample.steps[0].error_count ? "i2s_write_error" : "rate_mismatch";
            note = "Write was not paced by the configured clock. Not a silicon maximum.";
        }
    } else if (stable < sample.step_count || !sample.stop_ok) {
        result = Result::Partial;
        classification = "PARTIAL";
        reason = sample.stop_ok ? "later_rate_unstable" : "stop_failed";
        note = "A lower rate was paced. The failure is not a hardware maximum. Integrity NOT_TESTED.";
    } else {
        result = Result::Pass;
        classification = "MEASURED";
        reason = "";
    }

    fillEvidence(evidence, "PERIPHERAL.I2S", "I2S", result, classification,
                 result == Result::Pass ? "MEDIUM" : "LOW", reason, "", note);
    copyMeas(evidence, measurement);
    return result;
}

}  // namespace cap

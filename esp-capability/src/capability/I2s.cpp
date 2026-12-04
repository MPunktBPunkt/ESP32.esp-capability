#include "I2s.h"

#include <stdio.h>
#include <string.h>

namespace cap {
namespace {

int64_t measuredBps(const I2sStep& step, uint32_t) {
    if (step.duration_us <= 0 || step.bytes_written == 0) {
        return 0;
    }
    return static_cast<int64_t>(step.bytes_written) * 1000000 / step.duration_us;
}

int64_t measuredBps(const I2sRxStep& step) {
    if (step.duration_us <= 0 || step.bytes_read == 0) {
        return 0;
    }
    return static_cast<int64_t>(step.bytes_read) * 1000000 / step.duration_us;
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
        "I2S0 TX, GPIOs unused. meas_Bps is bytes_written over write time. "
        "DMA pool is driver-allocated. Not a pin or RF result. Integrity NOT_TESTED.";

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

bool i2sRxStepStable(const I2sRxStep& step) {
    if (!step.ran || !step.read_ok || step.error_count != 0 || step.dma_ovf != 0) {
        return false;
    }
    if (step.dma_events == 0 || step.dma_bytes == 0 || step.bytes_read == 0) {
        return false;
    }
    const uint32_t slack = step.desc_bytes > 0 ? step.desc_bytes * 2 : 0;
    const uint32_t hi = step.dma_bytes > step.bytes_read ? step.dma_bytes : step.bytes_read;
    const uint32_t lo = step.dma_bytes > step.bytes_read ? step.bytes_read : step.dma_bytes;
    if (hi - lo > slack) {
        return false;
    }
    return rateClose(measuredBps(step), step.configured_Bps);
}

Result classifyI2sRx(const I2sRxSample& sample, Evidence& evidence) {
    evidenceClear(evidence);
    static char measurement[1270];
    unsigned n = 0;
    n += static_cast<unsigned>(snprintf(
        measurement + n, sizeof(measurement) - n,
        "{\"api\":\"i2s_channel\",\"port\":0,\"dir\":\"rx\",\"mode\":\"std_philips\","
        "\"gpio\":\"unused\",\"loopback\":\"NOT_TESTED\",\"integrity\":\"NOT_TESTED\","
        "\"dma_desc\":%u,\"dma_frame\":%u,\"dma_isr\":\"%s\",\"clk_src\":%u,\"sclk_hz\":%u,"
        "\"heap_before\":%u,\"heap_after\":%u,\"steps\":[",
        static_cast<unsigned>(sample.dma_desc_num), static_cast<unsigned>(sample.dma_frame_num),
        sample.callback_used ? "hooked" : "not_hooked", static_cast<unsigned>(sample.clk_src),
        static_cast<unsigned>(sample.driver_sclk_hz), static_cast<unsigned>(sample.heap_before),
        static_cast<unsigned>(sample.heap_after)));

    unsigned stable = 0;
    for (unsigned i = 0; i < sample.step_count && i < 6; ++i) {
        const I2sRxStep& step = sample.steps[i];
        if (i2sRxStepStable(step)) {
            ++stable;
        }
        if (n + 160 >= sizeof(measurement)) {
            break;
        }
        const int64_t meas = measuredBps(step);
        n += static_cast<unsigned>(snprintf(
            measurement + n, sizeof(measurement) - n,
            "%s{\"hz\":%u,\"bits\":%u,\"slots\":%u,\"cfg_Bps\":%u,\"bclk_hz\":%u,"
            "\"bytes\":%u,\"dma_recv\":%u,\"dma_ev\":%u,\"ovf\":%u,\"nz\":%u,"
            "\"us\":%lld,\"meas_Bps\":%lld,\"err\":%u}",
            i == 0 ? "" : ",", static_cast<unsigned>(step.configured_hz),
            static_cast<unsigned>(step.data_bits), static_cast<unsigned>(step.slots),
            static_cast<unsigned>(step.configured_Bps), static_cast<unsigned>(step.driver_bclk_hz),
            static_cast<unsigned>(step.bytes_read), static_cast<unsigned>(step.dma_bytes),
            static_cast<unsigned>(step.dma_events), static_cast<unsigned>(step.dma_ovf),
            static_cast<unsigned>(step.nonzero_bytes), static_cast<long long>(step.duration_us),
            static_cast<long long>(meas), static_cast<unsigned>(step.error_count)));
    }
    if (n < sizeof(measurement)) {
        snprintf(measurement + n, sizeof(measurement) - n, "]}");
    }

    const char* note =
        "I2S0 RX, GPIOs unused. on_recv counted. meas_Bps is bytes_read over read time. "
        "Integrity and loopback NOT_TESTED. Not a pin, IQ, or RF result.";

    Result result = Result::Unknown;
    const char* classification = "UNKNOWN";
    const char* reason = sample.api_error[0] ? sample.api_error : "i2s_rx_not_run";

    if (!sample.init_ok) {
        reason = sample.api_error[0] ? sample.api_error : "i2s_rx_init_failed";
        note = "I2S RX init failed. Driver or config result, not a silicon limit.";
    } else if (sample.step_count == 0) {
        reason = sample.api_error[0] ? sample.api_error : "i2s_rx_not_run";
    } else if (!sample.callback_used && sample.steps[0].dma_events == 0) {
        reason = "dma_not_hooked";
        note = "on_recv was not registered. A paced read would not prove the DMA ISR.";
    } else if (stable == 0) {
        if (sample.callback_used && sample.steps[0].dma_events == 0 &&
            sample.steps[0].error_count == 0) {
            reason = "dma_callback_silent";
            note = "on_recv counted no bytes. DMA use was not shown.";
        } else {
            result = Result::Fail;
            classification = "MEASURED";
            reason = sample.steps[0].error_count ? "i2s_read_error" : "rate_mismatch";
            note = "Read was not paced by the configured clock. Not a silicon maximum.";
        }
    } else if (stable < sample.step_count || !sample.stop_ok) {
        result = Result::Partial;
        classification = "PARTIAL";
        bool format = false;
        for (unsigned i = 1; i < sample.step_count && i < 6; ++i) {
            if (!i2sRxStepStable(sample.steps[i]) &&
                (sample.steps[i].data_bits != sample.steps[0].data_bits ||
                 sample.steps[i].slots != sample.steps[0].slots)) {
                format = true;
            }
        }
        reason = !sample.stop_ok ? "stop_failed" : format ? "format_step_failed" : "later_rate_unstable";
        note = "A lower step was paced. The failure is not a hardware maximum. Integrity NOT_TESTED.";
    } else {
        result = Result::Pass;
        classification = "MEASURED";
        reason = "";
    }

    fillEvidence(evidence, "PERIPHERAL.I2S.RX", "I2S", result, classification,
                 result == Result::Pass ? "MEDIUM" : "LOW", reason, "", note);
    copyMeas(evidence, measurement);
    return result;
}

bool i2sLoopStepOk(const I2sLoopStep& step) {
    return step.ran && step.marker_found && !step.slot_swapped && step.error_count == 0 &&
           step.dma_ovf == 0 && step.dma_events > 0 && step.mismatch_count == 0 &&
           step.compared_samples >= 64;
}

Result classifyI2sLoop(const I2sLoopSample& sample, Evidence& evidence) {
    evidenceClear(evidence);
    static char measurement[1270];
    unsigned n = 0;
    n += static_cast<unsigned>(snprintf(
        measurement + n, sizeof(measurement) - n,
        "{\"api\":\"i2s_channel\",\"port\":0,\"dir\":\"duplex\",\"mode\":\"std_philips\","
        "\"bits\":16,\"slots\":2,\"pin_tx\":%u,\"pin_rx\":%u,\"wire\":\"pad\","
        "\"pattern\":\"slot0_count,slot1_0000_FFFF_AAAA_5555\","
        "\"dma_desc\":%u,\"dma_frame\":%u,\"dma_isr\":\"%s\","
        "\"heap_before\":%u,\"heap_after\":%u,\"steps\":[",
        static_cast<unsigned>(sample.pin_tx), static_cast<unsigned>(sample.pin_rx),
        static_cast<unsigned>(sample.dma_desc_num), static_cast<unsigned>(sample.dma_frame_num),
        sample.callback_used ? "hooked" : "not_hooked", static_cast<unsigned>(sample.heap_before),
        static_cast<unsigned>(sample.heap_after)));

    unsigned ok = 0;
    for (unsigned i = 0; i < sample.step_count && i < 3; ++i) {
        const I2sLoopStep& step = sample.steps[i];
        if (i2sLoopStepOk(step)) {
            ++ok;
        }
        if (n + 220 >= sizeof(measurement)) {
            break;
        }
        const int64_t meas = step.duration_us > 0
                                 ? static_cast<int64_t>(step.recv_samples) * 2 * 1000000 / step.duration_us
                                 : 0;
        n += static_cast<unsigned>(snprintf(
            measurement + n, sizeof(measurement) - n,
            "%s{\"hz\":%u,\"sent\":%u,\"recv\":%u,\"cmp\":%u,\"mis\":%u,\"at\":%d,"
            "\"exp\":%u,\"got\":%u,\"align\":%u,\"ev\":%u,\"ovf\":%u,\"us\":%lld,"
            "\"meas_Bps\":%lld,\"swap\":%u,\"err\":%u}",
            i == 0 ? "" : ",", static_cast<unsigned>(step.configured_hz),
            static_cast<unsigned>(step.sent_samples), static_cast<unsigned>(step.recv_samples),
            static_cast<unsigned>(step.compared_samples), static_cast<unsigned>(step.mismatch_count),
            step.mismatch_count == 0 ? -1 : static_cast<int>(step.first_sample),
            static_cast<unsigned>(step.expected), static_cast<unsigned>(step.actual),
            static_cast<unsigned>(step.align_bytes), static_cast<unsigned>(step.dma_events),
            static_cast<unsigned>(step.dma_ovf), static_cast<long long>(step.duration_us),
            static_cast<long long>(meas), step.slot_swapped ? 1u : 0u,
            static_cast<unsigned>(step.error_count)));
    }
    if (n < sizeof(measurement)) {
        snprintf(measurement + n, sizeof(measurement) - n, "]}");
    }

    const char* note =
        "I2S0 dout and din are both GPIO4. No external wire. "
        "Slot0 is a counter, slot1 is 0000/FFFF/AAAA/5555. Not IQ or RF.";

    Result result = Result::Unknown;
    const char* classification = "UNKNOWN";
    const char* reason = sample.api_error[0] ? sample.api_error : "loop_not_run";

    if (!sample.init_ok) {
        reason = sample.api_error[0] ? sample.api_error : "loop_init_failed";
        note = "Loopback init failed. No pad was claimed. Not a silicon limit.";
    } else if (sample.step_count == 0) {
        reason = sample.api_error[0] ? sample.api_error : "loop_not_run";
    } else if (sample.steps[0].dma_events == 0 && sample.steps[0].error_count == 0) {
        reason = sample.callback_used ? "dma_callback_silent" : "dma_not_hooked";
        note = "on_recv counted no bytes. The pad compare was not run.";
    } else if (sample.steps[0].slot_swapped) {
        result = Result::Fail;
        classification = "MEASURED";
        reason = "slot_swapped";
        note = "The pad returned the two slots swapped. Direct compare did not pass.";
    } else if (!sample.steps[0].marker_found && sample.steps[0].error_count == 0) {
        result = Result::Fail;
        classification = "MEASURED";
        reason = "pattern_not_found";
        note = "RX bytes did not contain the known frame. Not an internal-loopback claim.";
    } else if (ok == 0) {
        result = Result::Fail;
        classification = "MEASURED";
        if (sample.steps[0].error_count != 0) {
            reason = "i2s_loop_error";
        } else if (sample.steps[0].dma_events == 0) {
            reason = "dma_callback_silent";
            result = Result::Unknown;
            classification = "UNKNOWN";
        } else {
            reason = "mismatch";
        }
        note = "Known pattern did not match on GPIO4. Not a hardware maximum.";
    } else if (ok < sample.step_count || !sample.stop_ok) {
        result = Result::Partial;
        classification = "PARTIAL";
        reason = sample.stop_ok ? "later_rate_mismatch" : "stop_failed";
        note = "A lower rate matched. The failure is not a hardware maximum.";
    } else {
        result = Result::Pass;
        classification = "MEASURED";
        reason = "";
    }

    fillEvidence(evidence, "PERIPHERAL.I2S.LOOPBACK", "I2S", result, classification,
                 result == Result::Pass ? "MEDIUM" : "LOW", reason, "", note);
    copyMeas(evidence, measurement);
    return result;
}

bool i2sCharStepOk(const I2sCharStep& step) {
    return step.ran && step.accepted && step.marker_found && !step.slot_swapped &&
           step.error_count == 0 && step.timeout_count == 0 && step.dma_ovf == 0 &&
           step.dma_events > 0 && step.mismatch_count == 0 && step.compared_samples >= 64;
}

namespace {

const char* charClass(const I2sCharStep& step) {
    if (!step.accepted) {
        return "r";
    }
    if (step.slot_swapped) {
        return "s";
    }
    if (step.timeout_count != 0 && !step.marker_found) {
        return "w";
    }
    if (i2sCharStepOk(step)) {
        return "p";
    }
    return "f";
}

void writeCharJson(const I2sCharSample& sample, char* measurement, unsigned cap) {
    unsigned n = 0;
    n += static_cast<unsigned>(snprintf(
        measurement + n, cap - n,
        "{\"api\":\"i2s_channel\",\"dir\":\"duplex\",\"pin\":%u,\"wire\":\"pad\","
        "\"dma\":[%u,%u],\"sclk\":%u,\"hi\":[%u,%u],\"ps\":[%u,%u],\"steps\":[",
        static_cast<unsigned>(sample.pin_tx), static_cast<unsigned>(sample.dma_desc_num),
        static_cast<unsigned>(sample.dma_frame_num), static_cast<unsigned>(sample.sclk_hz),
        static_cast<unsigned>(sample.heap_internal_before),
        static_cast<unsigned>(sample.heap_internal_after),
        static_cast<unsigned>(sample.psram_before), static_cast<unsigned>(sample.psram_after)));
    for (unsigned i = 0; i < sample.step_count && i < 8; ++i) {
        const I2sCharStep& step = sample.steps[i];
        const int64_t bytes = static_cast<int64_t>(step.recv_samples) * (step.data_bits / 8);
        const int64_t bps = step.duration_us > 0 ? bytes * 1000000 / step.duration_us : 0;
        char extra[96];
        extra[0] = 0;
        unsigned e = 0;
        if (step.mismatch_count != 0) {
            e += static_cast<unsigned>(snprintf(
                extra + e, sizeof(extra) - e, ",\"at\":%u,\"exp\":%u,\"got\":%u",
                static_cast<unsigned>(step.first_sample), static_cast<unsigned>(step.expected),
                static_cast<unsigned>(step.actual)));
        }
        if (step.mclk_multiple != 0 && step.mclk_multiple != 256) {
            e += static_cast<unsigned>(snprintf(extra + e, sizeof(extra) - e, ",\"mm\":%u",
                                                static_cast<unsigned>(step.mclk_multiple)));
        }
        if (!step.accepted && step.err_name[0] != 0) {
            snprintf(extra + e, sizeof(extra) - e, ",\"why\":\"%s\"", step.err_name);
        }
        char line[240];
        const int len = snprintf(
            line, sizeof(line),
            "%s{\"w\":%u,\"s\":%u,\"hz\":%u,\"tx\":%u,\"rx\":%u,\"c\":%u,\"m\":%u,"
            "\"e\":%u,\"o\":%u,\"t\":%u,\"er\":%u,\"us\":%lld,\"B\":%lld,\"k\":%u,\"z\":\"%s\"%s}",
            i == 0 ? "" : ",", static_cast<unsigned>(step.data_bits),
            static_cast<unsigned>(step.slots), static_cast<unsigned>(step.configured_hz),
            static_cast<unsigned>(step.sent_samples), static_cast<unsigned>(step.recv_samples),
            static_cast<unsigned>(step.compared_samples), static_cast<unsigned>(step.mismatch_count),
            static_cast<unsigned>(step.dma_events), static_cast<unsigned>(step.dma_ovf),
            static_cast<unsigned>(step.timeout_count), static_cast<unsigned>(step.error_count),
            static_cast<long long>(step.duration_us), static_cast<long long>(bps),
            static_cast<unsigned>(step.bclk_hz), charClass(step), extra);
        if (len < 0 || n + static_cast<unsigned>(len) + 2 >= cap) {
            break;
        }
        memcpy(measurement + n, line, static_cast<unsigned>(len));
        n += static_cast<unsigned>(len);
    }
    snprintf(measurement + n, cap - n, "]}");
}

bool isRef(const I2sCharStep& step) {
    return step.data_bits == 16 && step.slots == 2 && step.configured_hz == 48000;
}

Result finishRef(const I2sCharSample& sample, const char*& reason, const char*& note) {
    if (sample.step_count == 0 || !sample.steps[0].ran) {
        reason = sample.api_error[0] ? sample.api_error : "char_not_run";
        return Result::Unknown;
    }
    if (!i2sCharStepOk(sample.steps[0])) {
        if (!sample.steps[0].accepted) {
            reason = "ref_rejected";
            note = "48 kHz 16-bit stereo was rejected. No variant was run.";
            return Result::Unknown;
        }
        if (sample.steps[0].dma_events == 0 && sample.steps[0].error_count == 0 &&
            sample.steps[0].timeout_count == 0) {
            reason = "dma_callback_silent";
            note = "The reference produced no on_recv count.";
            return Result::Unknown;
        }
        reason = "ref_failed";
        note = "The Gate 3 reference did not match. Variants were not run.";
        return Result::Fail;
    }
    return Result::Pass;
}

}  // namespace

Result classifyI2sWidth(const I2sCharSample& sample, Evidence& evidence) {
    evidenceClear(evidence);
    static char measurement[1270];
    writeCharJson(sample, measurement, sizeof(measurement));

    const char* note =
        "GPIO4 pad. z=p pass, f fail, r rejected, s swapped, w timeout. "
        "s=1 is the left slot. Not a maximum and not IQ.";
    const char* reason = "";
    Result result = finishRef(sample, reason, note);
    if (result == Result::Pass && sample.step_count > 1) {
        const I2sCharStep& last = sample.steps[sample.step_count - 1];
        if (isRef(last) && !i2sCharStepOk(last)) {
            result = Result::Fail;
            reason = "ref_lost";
            note = "A later reference at 16-bit stereo 48 kHz did not match.";
        } else {
            const unsigned end = isRef(last) ? sample.step_count - 1 : sample.step_count;
            for (unsigned i = 1; i < end && i < 8; ++i) {
                if (sample.steps[i].accepted && !i2sCharStepOk(sample.steps[i])) {
                    result = Result::Partial;
                    reason = "format_integrity_fail";
                    note = "The 48 kHz reference matched. Another width or slot did not.";
                    break;
                }
            }
        }
    }
    const char* classification = result == Result::Unknown ? "UNKNOWN"
                                 : result == Result::Partial ? "PARTIAL"
                                                             : "MEASURED";
    fillEvidence(evidence, "PERIPHERAL.I2S.WIDTH", "I2S", result, classification,
                 result == Result::Pass ? "MEDIUM" : "LOW", reason, "", note);
    copyMeas(evidence, measurement);
    return result;
}

Result classifyI2sRate(const I2sCharSample& sample, Evidence& evidence) {
    evidenceClear(evidence);
    static char measurement[1270];
    writeCharJson(sample, measurement, sizeof(measurement));

    const char* note =
        "GPIO4 pad, 16-bit stereo. B is received bytes over the measured window. "
        "A rejected rate was not measured. Not a silicon maximum and not IQ.";
    const char* reason = "";
    Result result = finishRef(sample, reason, note);
    if (result == Result::Pass) {
        for (unsigned i = 1; i < sample.step_count && i < 8; ++i) {
            if (sample.steps[i].accepted && !i2sCharStepOk(sample.steps[i])) {
                result = Result::Partial;
                reason = "first_integrity_fail";
                note = "A higher rate was accepted and the pattern did not match. Not a silicon maximum.";
                break;
            }
        }
    }
    const char* classification = result == Result::Unknown ? "UNKNOWN"
                                 : result == Result::Partial ? "PARTIAL"
                                                             : "MEASURED";
    fillEvidence(evidence, "PERIPHERAL.I2S.RATE", "I2S", result, classification,
                 result == Result::Pass ? "MEDIUM" : "LOW", reason, "", note);
    copyMeas(evidence, measurement);
    return result;
}

}  // namespace cap

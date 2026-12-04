#include "Mem.h"

#include <stdio.h>
#include <string.h>

namespace cap {
namespace {

void copyMeas(Evidence& ev, const char* json) {
    unsigned i = 0;
    for (; json != 0 && json[i] != 0 && i + 1 < sizeof(ev.measurement_json); ++i) {
        ev.measurement_json[i] = json[i];
    }
    ev.measurement_json[i] = 0;
}

const char* stepMark(const MemStep& step) {
    if (step.rejected) {
        return "r";
    }
    if (!step.accepted) {
        return "s";
    }
    if (step.mismatches != 0 || step.timeouts != 0 || step.overruns != 0 || step.duplicates != 0 ||
        step.drops != 0 || step.copies == 0 || step.duration_us <= 0) {
        return "f";
    }
    return "p";
}

void writeMemJson(const MemSample& sample, char* measurement, unsigned cap) {
    unsigned n = 0;
    n += static_cast<unsigned>(snprintf(
        measurement + n, cap - n,
        "{\"eng\":\"%s\",\"api\":\"%s\",\"core\":%d,\"psram\":%u,\"hi\":[%u,%u],\"ps\":[%u,%u],\"steps\":[",
        sample.engine, sample.api, sample.core, static_cast<unsigned>(sample.psram_total),
        static_cast<unsigned>(sample.heap_internal_before),
        static_cast<unsigned>(sample.heap_internal_after), static_cast<unsigned>(sample.psram_before),
        static_cast<unsigned>(sample.psram_after)));
    if (n >= cap) {
        n = cap - 1;
    }

    for (unsigned i = 0; i < sample.step_count && i < kMemSteps; ++i) {
        const MemStep& step = sample.steps[i];
        char extra[80];
        extra[0] = 0;
        unsigned e = 0;
        if (step.sustain) {
            e += static_cast<unsigned>(snprintf(extra + e, sizeof(extra) - e, ",\"h\":1"));
        }
        if (step.timeouts != 0) {
            e += static_cast<unsigned>(
                snprintf(extra + e, sizeof(extra) - e, ",\"to\":%u", static_cast<unsigned>(step.timeouts)));
        }
        if (step.overruns != 0) {
            e += static_cast<unsigned>(
                snprintf(extra + e, sizeof(extra) - e, ",\"ov\":%u", static_cast<unsigned>(step.overruns)));
        }
        if (step.duplicates != 0) {
            e += static_cast<unsigned>(
                snprintf(extra + e, sizeof(extra) - e, ",\"dup\":%u", static_cast<unsigned>(step.duplicates)));
        }
        if (step.drops != 0) {
            e += static_cast<unsigned>(
                snprintf(extra + e, sizeof(extra) - e, ",\"drop\":%u", static_cast<unsigned>(step.drops)));
        }
        if (step.why[0] != 0) {
            snprintf(extra + e, sizeof(extra) - e, ",\"why\":\"%s\"", step.why);
        }
        char line[160];
        const int len = snprintf(line, sizeof(line),
                                 "%s{\"p\":\"%s\",\"b\":%u,\"c\":%u,\"us\":%lld,\"m\":%u%s,\"z\":\"%s\"}",
                                 i == 0 ? "" : ",", step.path, static_cast<unsigned>(step.block),
                                 static_cast<unsigned>(step.copies), static_cast<long long>(step.duration_us),
                                 static_cast<unsigned>(step.mismatches), extra, stepMark(step));
        if (len < 0 || n + static_cast<unsigned>(len) + 2 >= cap) {
            break;
        }
        memcpy(measurement + n, line, static_cast<unsigned>(len));
        n += static_cast<unsigned>(len);
    }
    snprintf(measurement + n, cap - n, "]}");
}

Result classifyMem(const MemSample& sample, Evidence& evidence, const char* testId, const char* passNote) {
    evidenceClear(evidence);
    static char measurement[1270];
    writeMemJson(sample, measurement, sizeof(measurement));

    const char* note = passNote;
    const char* reason = "";
    Result result = Result::Unknown;
    if (sample.step_count == 0) {
        reason = sample.api_error[0] != 0 ? sample.api_error : "mem_not_run";
        note = sample.api_error[0] != 0 ? "The DMA driver did not install. No copy was attempted."
                                        : "No memory step ran.";
    } else {
        bool anyAccepted = false;
        bool anyFail = false;
        bool anyReject = false;
        for (unsigned i = 0; i < sample.step_count && i < kMemSteps; ++i) {
            const MemStep& step = sample.steps[i];
            if (step.rejected) {
                anyReject = true;
            }
            if (!step.accepted) {
                continue;
            }
            anyAccepted = true;
            if (stepMark(step)[0] == 'f') {
                anyFail = true;
            }
        }
        if (anyFail) {
            result = Result::Fail;
            reason = "integrity";
            note = "A copied block missed the sequence or the IQ pattern.";
        } else if (anyAccepted) {
            result = Result::Pass;
        } else if (anyReject) {
            result = Result::Rejected;
            reason = "dma_rejected";
            note = "The DMA call was rejected. The bytes were not copied through another buffer.";
        } else {
            reason = "no_mem";
            note = "No buffer of the requested size fit while leaving RAM for the running firmware.";
        }
    }

    const char* classification = "UNKNOWN";
    if (result == Result::Pass || result == Result::Fail) {
        classification = "MEASURED";
    } else if (result == Result::Rejected) {
        classification = "NOT_SUPPORTED";
    }
    fillEvidence(evidence, testId, "MEM", result, classification, result == Result::Pass ? "MEDIUM" : "LOW",
                 reason, "", note);
    copyMeas(evidence, measurement);
    return result;
}

}  // namespace

Result classifyMemBurst(const MemSample& sample, Evidence& evidence) {
    return classifyMem(sample, evidence, "PERIPHERAL.MEM.BURST",
                       "Synthetic int8 IQ, 2 bytes per sample, 8-byte sequence header. "
                       "Burst window is 50 ms. z=p checked start, end, and the last buffer. "
                       "z=s was not allocated. TCP was not tested. Not CAP16 and not RF.");
}

Result classifyMemHold(const MemSample& sample, Evidence& evidence) {
    return classifyMem(sample, evidence, "PERIPHERAL.MEM.HOLD",
                       "Synthetic int8 IQ, 2 bytes per sample. Hold window is 3 s of memcpy, "
                       "with a 1 ms yield about every 400 ms. z=p checked start, end, and the last buffer. "
                       "TCP was not tested. Not CAP16 and not RF.");
}

Result classifyMemDma(const MemSample& sample, Evidence& evidence) {
    return classifyMem(sample, evidence, "PERIPHERAL.MEM.DMA",
                       "AHB-GDMA via esp_async_memcpy_install_gdma_ahb. PSRAM copies sync the cache. "
                       "A rejected call was not copied through RAM. TCP was not tested. Not CAP16 and not RF.");
}

}  // namespace cap

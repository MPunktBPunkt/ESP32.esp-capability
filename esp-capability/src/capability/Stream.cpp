#include "Stream.h"

#include <stdio.h>
#include <string.h>

namespace cap {
namespace {

const uint32_t kLadder[] = {8, 12, 16, 20, 24, 28, 32, 36, 40, 48, 56, 64, 72, 80, 96, 120, 160};

void copyMeas(Evidence& ev, const char* json) {
    unsigned i = 0;
    for (; json != 0 && json[i] != 0 && i + 1 < sizeof(ev.measurement_json); ++i) {
        ev.measurement_json[i] = json[i];
    }
    ev.measurement_json[i] = 0;
}

bool holdClean(const StreamStep& step, bool full) {
    return step.sustain && step.full_check == full && step.accepted && !step.rejected && step.copies > 0 &&
           step.duration_us >= 4900000 && step.mismatches == 0 && step.drops == 0 && step.duplicates == 0 &&
           step.overruns == 0 && step.timeouts == 0 && step.dma_errors == 0;
}

uint64_t stepBytes(const StreamStep& step) {
    return static_cast<uint64_t>(step.copies) * step.block;
}

bool meets(const StreamStep& step, uint32_t mbps, bool full) {
    if (!holdClean(step, full) || step.duration_us <= 0) {
        return false;
    }
    if (stepBytes(step) / static_cast<uint64_t>(step.duration_us) < mbps) {
        return false;
    }
    if (mbps >= 32 && step.late32 != 0) {
        return false;
    }
    if (mbps >= 80 && step.late80 != 0) {
        return false;
    }
    if (mbps >= 160 && step.late160 != 0) {
        return false;
    }
    return true;
}

bool anyMeets(const StreamSample& sample, uint32_t mbps, bool full) {
    for (unsigned i = 0; i < sample.step_count && i < kStreamSteps; ++i) {
        if (meets(sample.steps[i], mbps, full)) {
            return true;
        }
    }
    return false;
}

uint32_t peakCenti(const StreamSample& sample, bool full) {
    uint32_t best = 0;
    for (unsigned i = 0; i < sample.step_count && i < kStreamSteps; ++i) {
        const StreamStep& step = sample.steps[i];
        if (!holdClean(step, full)) {
            continue;
        }
        const uint64_t centi = stepBytes(step) * 100 / static_cast<uint64_t>(step.duration_us);
        if (centi > best && centi < 1000000) {
            best = static_cast<uint32_t>(centi);
        }
    }
    return best;
}

bool anyIntegrityFail(const StreamSample& sample) {
    for (unsigned i = 0; i < sample.step_count && i < kStreamSteps; ++i) {
        const StreamStep& step = sample.steps[i];
        if (!step.accepted) {
            continue;
        }
        if (step.mismatches != 0 || step.drops != 0 || step.duplicates != 0 || step.overruns != 0 ||
            step.timeouts != 0 || step.dma_errors != 0) {
            return true;
        }
    }
    return false;
}

void writeJson(const StreamSample& sample, char* measurement, unsigned cap) {
    const bool r32 = anyMeets(sample, 32, true);
    const bool r80 = anyMeets(sample, 80, true);
    const bool r160 = anyMeets(sample, 160, true);
    uint32_t up = 0;
    uint32_t down = 0;
    for (unsigned i = 0; i < sizeof(kLadder) / sizeof(kLadder[0]); ++i) {
        if (anyMeets(sample, kLadder[i], true)) {
            up = kLadder[i];
        } else if (down == 0) {
            down = kLadder[i];
        }
    }
    unsigned n = 0;
    n += static_cast<unsigned>(snprintf(
        measurement + n, cap - n,
        "{\"eng\":\"%s\",\"api\":\"%s\",\"path\":\"rp\",\"core\":%d,\"buf\":%d,\"mid\":0,"
        "\"psram\":%u,\"hi\":[%u,%u],\"ps\":[%u,%u],\"r32\":\"%s\",\"r80\":\"%s\",\"r160\":\"%s\","
        "\"tr32\":\"%s\",\"up\":%u,\"dn\":%u,\"peak100\":%u,\"tpeak100\":%u,\"steps\":[",
        sample.engine, sample.api, sample.core, sample.buffers, static_cast<unsigned>(sample.psram_total),
        static_cast<unsigned>(sample.heap_internal_before), static_cast<unsigned>(sample.heap_internal_after),
        static_cast<unsigned>(sample.psram_before), static_cast<unsigned>(sample.psram_after), r32 ? "p" : "f",
        r80 ? "p" : "f", r160 ? "p" : "f", anyMeets(sample, 32, false) ? "p" : "f", static_cast<unsigned>(up),
        static_cast<unsigned>(down), static_cast<unsigned>(peakCenti(sample, true)),
        static_cast<unsigned>(peakCenti(sample, false))));
    if (n >= cap) {
        n = cap - 1;
    }
    for (unsigned i = 0; i < sample.step_count && i < kStreamSteps; ++i) {
        const StreamStep& step = sample.steps[i];
        const char* mark = "s";
        if (step.rejected) {
            mark = "r";
        } else if (step.accepted && step.mismatches == 0 && step.drops == 0 && step.duplicates == 0 &&
                   step.overruns == 0 && step.timeouts == 0 && step.dma_errors == 0 && step.copies > 0) {
            mark = "p";
        } else if (step.accepted) {
            mark = "f";
        }
        char extra[128];
        extra[0] = 0;
        unsigned e = 0;
        if (step.sustain) {
            e += static_cast<unsigned>(snprintf(
                extra + e, sizeof(extra) - e, ",\"dw\":%lld,\"vw\":%lld,\"u32\":%u",
                static_cast<long long>(step.dma_wait_us), static_cast<long long>(step.verify_us),
                static_cast<unsigned>(step.late32)));
            if (step.late80 != step.late32) {
                e += static_cast<unsigned>(
                    snprintf(extra + e, sizeof(extra) - e, ",\"u80\":%u", static_cast<unsigned>(step.late80)));
            }
            if (step.late160 != step.late80) {
                e += static_cast<unsigned>(
                    snprintf(extra + e, sizeof(extra) - e, ",\"u160\":%u", static_cast<unsigned>(step.late160)));
            }
            if (step.last_seq != step.copies) {
                e += static_cast<unsigned>(
                    snprintf(extra + e, sizeof(extra) - e, ",\"seq\":%u", static_cast<unsigned>(step.last_seq)));
            }
        }
        if (step.drops != 0) {
            e += static_cast<unsigned>(snprintf(extra + e, sizeof(extra) - e, ",\"dr\":%u", step.drops));
        }
        if (step.overruns != 0) {
            e += static_cast<unsigned>(snprintf(extra + e, sizeof(extra) - e, ",\"ov\":%u", step.overruns));
        }
        if (step.timeouts != 0) {
            e += static_cast<unsigned>(snprintf(extra + e, sizeof(extra) - e, ",\"to\":%u", step.timeouts));
        }
        if (step.dma_errors != 0) {
            e += static_cast<unsigned>(snprintf(extra + e, sizeof(extra) - e, ",\"de\":%u", step.dma_errors));
        }
        if (step.mismatches != 0) {
            e += static_cast<unsigned>(snprintf(extra + e, sizeof(extra) - e, ",\"at\":%u", step.first_off));
        }
        if (step.why[0] != 0) {
            snprintf(extra + e, sizeof(extra) - e, ",\"why\":\"%s\"", step.why);
        }
        char line[220];
        const char* kind = "1";
        if (step.sustain && step.full_check) {
            kind = "h";
        } else if (step.sustain) {
            kind = "t";
        }
        const int len = snprintf(line, sizeof(line),
                                 "%s{\"k\":\"%s\",\"b\":%u,\"c\":%u,\"us\":%lld,\"m\":%u%s,\"z\":\"%s\"}",
                                 i == 0 ? "" : ",", kind, static_cast<unsigned>(step.block),
                                 static_cast<unsigned>(step.copies),
                                 static_cast<long long>(step.duration_us), static_cast<unsigned>(step.mismatches),
                                 extra, mark);
        if (len < 0 || n + static_cast<unsigned>(len) + 2 >= cap) {
            break;
        }
        memcpy(measurement + n, line, static_cast<unsigned>(len));
        n += static_cast<unsigned>(len);
    }
    snprintf(measurement + n, cap - n, "]}");
}

}  // namespace

Result classifyMemStream(const StreamSample& sample, Evidence& evidence) {
    evidenceClear(evidence);
    static char measurement[1270];
    writeJson(sample, measurement, sizeof(measurement));

    const char* note =
        "RAM to PSRAM AHB-GDMA ping-pong. Synthetic int8 IQ, full block check. "
        "r32 is the 5 s rate. Not CAP16 or RF.";
    const char* reason = "";
    Result result = Result::Unknown;
    if (sample.step_count == 0) {
        reason = sample.api_error[0] != 0 ? sample.api_error : "stream_not_run";
        note = "The DMA driver did not install. No stream was started.";
    } else if (anyIntegrityFail(sample)) {
        result = Result::Fail;
        reason = "integrity";
        note = "A sustained RAM to PSRAM block missed the sequence or the IQ pattern.";
    } else if (anyMeets(sample, 32, true)) {
        result = Result::Pass;
        reason = anyMeets(sample, 160, true) ? "r160" : anyMeets(sample, 80, true) ? "r80" : "r32";
    } else {
        bool anyHold = false;
        for (unsigned i = 0; i < sample.step_count && i < kStreamSteps; ++i) {
            if (sample.steps[i].sustain && sample.steps[i].accepted) {
                anyHold = true;
            }
        }
        if (anyHold) {
            result = Result::Fail;
            reason = "below_32";
            note = "The 5 s RAM to PSRAM stream stayed under 32 MB/s. Not CAP16 or RF.";
        } else {
            reason = "no_mem";
            note = "The RAM and PSRAM pair did not fit. No stream was started.";
        }
    }
    const char* classification = "UNKNOWN";
    if (result == Result::Pass || result == Result::Fail) {
        classification = "MEASURED";
    }
    fillEvidence(evidence, "PERIPHERAL.MEM.STREAM", "MEM", result, classification,
                 result == Result::Pass ? "MEDIUM" : "LOW", reason, "", note);
    copyMeas(evidence, measurement);
    return result;
}

}  // namespace cap

#include "Route.h"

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

const RouteProbe* findProbe(const RouteSample& sample, const char* name) {
    for (int i = 0; i < sample.count && i < kRouteProbes; ++i) {
        if (strcmp(sample.probes[i].name, name) == 0) {
            return &sample.probes[i];
        }
    }
    return 0;
}

bool levelHolds(const RouteProbe& probe, bool wantHigh) {
    if (!probe.ran || probe.samples < 1000 || probe.duration_us < 150000) {
        return false;
    }
    if (wantHigh) {
        return probe.high * 100 > probe.samples * 99;
    }
    return probe.high * 100 < probe.samples;
}

}  // namespace

Result classifyRoute(const RouteSample& sample, Evidence& evidence) {
    char measurement[1280];
    unsigned n = 0;
    n += static_cast<unsigned>(snprintf(measurement + n, sizeof(measurement) - n,
                                         "{\"eng\":\"route\",\"pin\":%d,\"rel\":%u,\"n\":%d,\"p\":[", sample.pin,
                                         sample.released ? 1u : 0u, sample.count));
    for (int i = 0; i < sample.count && i < kRouteProbes && n + 80 < sizeof(measurement); ++i) {
        const RouteProbe& probe = sample.probes[i];
        n += static_cast<unsigned>(snprintf(
            measurement + n, sizeof(measurement) - n,
            "%s{\"id\":\"%s\",\"idx\":%u,\"s\":%lu,\"e\":%lu,\"hi\":%lu,\"a\":%d,\"z\":%d}", i == 0 ? "" : ",",
            probe.name, probe.idx, static_cast<unsigned long>(probe.samples), static_cast<unsigned long>(probe.edges),
            static_cast<unsigned long>(probe.high), probe.first, probe.last));
    }
    if (n + 2 < sizeof(measurement)) {
        snprintf(measurement + n, sizeof(measurement) - n, "]}");
    }

    const RouteProbe* low = findProbe(sample, "low");
    const RouteProbe* high = findProbe(sample, "high");
    Result result = Result::NotTested;
    const char* reason = "route_api";
    const char* note = "The GPIO route sample did not run.";
    if (sample.api_error[0] != 0) {
        note = sample.api_error;
    } else if (sample.count == 0) {
        note = "The GPIO route sample did not run.";
    } else if (!sample.released || low == 0 || high == 0 || !levelHolds(*low, false) || !levelHolds(*high, true)) {
        result = Result::Fail;
        reason = "pin";
        note = "GPIO4 did not read back a driven low and a driven high.";
    } else {
        result = Result::Pass;
        reason = "sampled";
        note = "GPIO4 sampled matrix indices. A toggling pad is not an identified RF sample.";
    }
    const char* classification = (result == Result::Pass || result == Result::Fail) ? "MEASURED" : "UNKNOWN";
    fillEvidence(evidence, "RF.ROUTE", "RF", result, classification, result == Result::Pass ? "MEDIUM" : "LOW", reason,
                 "", note);
    copyMeas(evidence, measurement);
    return result;
}

}  // namespace cap

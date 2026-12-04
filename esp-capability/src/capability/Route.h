#pragma once

#include "Evidence.h"

#include <stdint.h>

namespace cap {

static const int kRouteProbes = 9;

/** One GPIO-matrix sample. The signal name is the header index, not a decoded RF node. */
struct RouteProbe {
    bool ran;
    uint16_t idx;
    char name[12];
    uint32_t samples;
    uint32_t edges;
    uint32_t high;
    int first;
    int last;
    int64_t duration_us;
};

struct RouteSample {
    int pin;
    bool released;
    int count;
    RouteProbe probes[kRouteProbes];
    char api_error[32];
};

Result classifyRoute(const RouteSample& sample, Evidence& evidence);

}  // namespace cap

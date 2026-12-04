#pragma once

#include <stdint.h>

namespace cap {

/**
 * Runtime identity handed into the engine by a runtime adapter.
 * The engine does not read chips, MAC, or hub state itself.
 */
struct Identity {
    char project_version[16];
    char git[48];
    char build_utc[32];
    char hub_base[16];
    char chip[32];
    char mac[18];
    uint32_t uptime_ms;
    uint32_t chip_revision_raw;
    uint32_t flash_bytes;
    uint32_t psram_bytes;
    unsigned char cores;
};

inline void identityClear(Identity& id) {
    id.project_version[0] = 0;
    id.git[0] = 0;
    id.build_utc[0] = 0;
    id.hub_base[0] = 0;
    id.chip[0] = 0;
    id.mac[0] = 0;
    id.uptime_ms = 0;
    id.chip_revision_raw = 0;
    id.flash_bytes = 0;
    id.psram_bytes = 0;
    id.cores = 0;
}

}  // namespace cap

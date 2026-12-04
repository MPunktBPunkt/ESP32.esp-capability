#pragma once

#include <stdint.h>

namespace cap {

/**
 * Runtime identity handed into the engine by a runtime adapter.
 * The engine does not read chips, MAC, clocks, or hub state itself.
 */
struct Identity {
    char project_version[16];
    char git[48];
    char build_utc[32];
    char hub_base[16];
    char idf_version[32];
    char chip[32];
    char mac[18];
    char package_name[24];
    char module_name[16];
    char flash_vendor[24];
    char psram_vendor[16];
    char psram_bus[8];
    char reset_reason[24];
    uint32_t uptime_ms;
    uint32_t chip_revision_raw;
    uint32_t flash_bytes;
    uint32_t psram_bytes;
    uint32_t heap_free;
    uint32_t heap_min;
    uint32_t heap_max_alloc;
    uint32_t idf_feature_mask;
    unsigned char cores;
};

inline void identityClear(Identity& id) {
    id.project_version[0] = 0;
    id.git[0] = 0;
    id.build_utc[0] = 0;
    id.hub_base[0] = 0;
    id.idf_version[0] = 0;
    id.chip[0] = 0;
    id.mac[0] = 0;
    id.package_name[0] = 0;
    id.module_name[0] = 0;
    id.flash_vendor[0] = 0;
    id.psram_vendor[0] = 0;
    id.psram_bus[0] = 0;
    id.reset_reason[0] = 0;
    id.uptime_ms = 0;
    id.chip_revision_raw = 0;
    id.flash_bytes = 0;
    id.psram_bytes = 0;
    id.heap_free = 0;
    id.heap_min = 0;
    id.heap_max_alloc = 0;
    id.idf_feature_mask = 0;
    id.cores = 0;
}

}  // namespace cap

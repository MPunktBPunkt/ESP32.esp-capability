#include "SystemInfo.h"

#include <stdio.h>

namespace cap {
namespace {

void copyMeas(Evidence& ev, const char* json) {
    if (json == 0 || json[0] != '{') {
        ev.measurement_json[0] = 0;
        return;
    }
    unsigned i = 0;
    for (; json[i] != 0 && i + 1 < sizeof(ev.measurement_json); ++i) {
        ev.measurement_json[i] = json[i];
    }
    ev.measurement_json[i] = 0;
}

}  // namespace

Result SystemInfoTest::run(const Identity& identity, Evidence& evidence) const {
    evidenceClear(evidence);
    const char* audit = "A-2026-137";
    char measurement[900];
    snprintf(measurement, sizeof(measurement),
             "{\"chip_revision_raw\":%u,\"cores\":%u,\"flash_bytes\":%u,\"flash_vendor\":\"%s\","
             "\"psram_bytes\":%u,\"psram_vendor\":\"%s\",\"psram_bus\":\"%s\","
             "\"heap_free\":%u,\"heap_min\":%u,\"heap_max_alloc\":%u,"
             "\"module\":\"%s\",\"package\":\"%s\",\"reset_reason\":\"%s\","
             "\"idf_feature_mask\":%u,\"uptime_ms\":%u}",
             static_cast<unsigned>(identity.chip_revision_raw),
             static_cast<unsigned>(identity.cores), static_cast<unsigned>(identity.flash_bytes),
             identity.flash_vendor, static_cast<unsigned>(identity.psram_bytes),
             identity.psram_vendor, identity.psram_bus, static_cast<unsigned>(identity.heap_free),
             static_cast<unsigned>(identity.heap_min), static_cast<unsigned>(identity.heap_max_alloc),
             identity.module_name, identity.package_name, identity.reset_reason,
             static_cast<unsigned>(identity.idf_feature_mask),
             static_cast<unsigned>(identity.uptime_ms));

    if (identity.project_version[0] == 0) {
        fillEvidence(evidence, id(), capability(), Result::Fail, "UNKNOWN", "LOW", "version_missing",
                     audit, "Project version was not supplied. Not an RF result.");
        copyMeas(evidence, measurement);
        return Result::Fail;
    }
    if (identity.chip[0] == 0) {
        fillEvidence(evidence, id(), capability(), Result::Unknown, "UNKNOWN", "LOW", "chip_unread",
                     audit, "Chip identity was not supplied. Not a hardware capability claim.");
        copyMeas(evidence, measurement);
        return Result::Unknown;
    }
    if (identity.mac[0] == 0 || identity.cores == 0 || identity.flash_bytes == 0) {
        fillEvidence(evidence, id(), capability(), Result::Partial, "PARTIAL", "LOW",
                     "identity_incomplete", audit,
                     "Chip was read. MAC, core count, or flash size is missing.");
        copyMeas(evidence, measurement);
        return Result::Partial;
    }
    fillEvidence(evidence, id(), capability(), Result::Pass, "MEASURED", "MEDIUM", "", audit,
                 "Identity fields were read on this boot. chip_revision_raw is the Arduino "
                 "chipRev encoding, not a silicon version (A-2026-137 C-INV-007). "
                 "idf_feature_mask is the IDF chip descriptor, not a measured radio test. "
                 "package is empty unless the adapter could read it without a second eFuse path. "
                 "original_firmware is null here; the campaign record supplies it.");
    copyMeas(evidence, measurement);
    return Result::Pass;
}

}  // namespace cap

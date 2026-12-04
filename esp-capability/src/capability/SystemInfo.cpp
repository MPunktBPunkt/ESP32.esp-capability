#include "SystemInfo.h"

namespace cap {

void fillHeader(Evidence& ev, const char* testId, const char* capability, Result result,
                 const char* confidence, const char* reason, const char* auditRefs,
                 const char* note);

Result SystemInfoTest::run(const Identity& identity, Evidence& evidence) const {
    evidenceClear(evidence);
    const char* audit = "A-2026-137";
    if (identity.project_version[0] == 0) {
        fillHeader(evidence, id(), capability(), Result::Fail, "LOW", "version_missing", audit,
                   "Project version was not supplied. Not an RF result.");
        return Result::Fail;
    }
    if (identity.chip[0] == 0) {
        fillHeader(evidence, id(), capability(), Result::Unknown, "LOW", "chip_unread", audit,
                   "Chip identity was not supplied. Not a hardware capability claim.");
        return Result::Unknown;
    }
    if (identity.mac[0] == 0 || identity.cores == 0) {
        fillHeader(evidence, id(), capability(), Result::Partial, "LOW", "identity_incomplete",
                   audit, "Chip was read; MAC or core count is missing.");
        return Result::Partial;
    }
    fillHeader(evidence, id(), capability(), Result::Pass, "MEDIUM", "", audit,
               "Identity fields were supplied. chip_revision_raw is the Arduino "
               "chipRev encoding, not a silicon version (see A-2026-137 C-INV-007). "
               "Not an RF capability.");
    return Result::Pass;
}

}  // namespace cap

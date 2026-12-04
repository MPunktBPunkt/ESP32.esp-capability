#pragma once

#include "Result.h"

namespace cap {

/** One test execution. Serialized as a single JSON object (JSONL on serial). */
struct Evidence {
    char schema[40];
    char test_id[32];
    char capability[24];
    char result[16];
    char confidence[8];
    char classification[16];
    char reason[64];
    char audit_refs[80];
    char note[220];
    /** Raw JSON object, including braces. Empty means {}. */
    char measurement_json[1280];
};

inline void evidenceClear(Evidence& ev) {
    ev.schema[0] = 0;
    ev.test_id[0] = 0;
    ev.capability[0] = 0;
    ev.result[0] = 0;
    ev.confidence[0] = 0;
    ev.classification[0] = 0;
    ev.reason[0] = 0;
    ev.audit_refs[0] = 0;
    ev.note[0] = 0;
    ev.measurement_json[0] = 0;
}

void fillEvidence(Evidence& ev, const char* testId, const char* capability, Result result,
                  const char* classification, const char* confidence, const char* reason,
                  const char* auditRefs, const char* note);

/**
 * Write one JSON object, no trailing newline.
 * Returns bytes written, excluding the NUL, or 0 if the buffer is too small.
 */
unsigned writeEvidenceJson(const Evidence& ev, const struct Identity& id, char* out, unsigned cap);

}  // namespace cap

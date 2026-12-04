#pragma once

/**
 * Capability-engine result vocabulary.
 * These names match the technology-audit epistemic set used by this lab,
 * plus PASS/FAIL for a single test execution. They are not hardware facts
 * until a run produces evidence.
 */

namespace cap {

enum class Result : unsigned char {
    Pass = 0,
    Fail,
    Partial,
    Unknown,
    NotTested,
    Rejected,
};

inline const char* resultName(Result result) {
    switch (result) {
    case Result::Pass:
        return "PASS";
    case Result::Fail:
        return "FAIL";
    case Result::Partial:
        return "PARTIAL";
    case Result::Unknown:
        return "UNKNOWN";
    case Result::NotTested:
        return "NOT_TESTED";
    case Result::Rejected:
        return "REJECTED";
    }
    return "UNKNOWN";
}

}  // namespace cap

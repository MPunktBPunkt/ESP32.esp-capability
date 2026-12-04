#include "Registry.h"

#include <string.h>

namespace cap {
namespace {

bool sameId(const char* a, const char* b) {
    if (a == 0 || b == 0) {
        return false;
    }
    return strcmp(a, b) == 0;
}

}  // namespace

void fillHeader(Evidence& ev, const char* testId, const char* capability, Result result,
                 const char* confidence, const char* reason, const char* auditRefs,
                 const char* note);

Registry::Registry() : count_(0) {
    for (int i = 0; i < kMaxTests; ++i) {
        tests_[i] = 0;
    }
}

bool Registry::add(const Test* test) {
    if (test == 0 || test->id() == 0 || test->id()[0] == 0) {
        return false;
    }
    if (find(test->id()) != 0) {
        return false;
    }
    if (count_ >= kMaxTests) {
        return false;
    }
    tests_[count_++] = test;
    return true;
}

const Test* Registry::find(const char* id) const {
    if (id == 0 || id[0] == 0) {
        return 0;
    }
    for (int i = 0; i < count_; ++i) {
        if (sameId(tests_[i]->id(), id)) {
            return tests_[i];
        }
    }
    return 0;
}

const Test* Registry::at(int index) const {
    if (index < 0 || index >= count_) {
        return 0;
    }
    return tests_[index];
}

Result Registry::run(const char* id, const Identity& identity, Evidence& evidence) const {
    evidenceClear(evidence);
    if (id == 0 || id[0] == 0) {
        fillHeader(evidence, "", "", Result::Unknown, "NONE", "test_id_missing", "",
                   "No test id. This is not a hardware rejection.");
        return Result::Unknown;
    }
    const Test* test = find(id);
    if (test == 0) {
        fillHeader(evidence, id, "", Result::Unknown, "NONE", "test_not_registered", "",
                   "Test is not registered. Absence is not REJECTED.");
        return Result::Unknown;
    }
    return test->run(identity, evidence);
}

}  // namespace cap

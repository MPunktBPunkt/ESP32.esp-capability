#pragma once

#include "Test.h"

namespace cap {

class Registry {
public:
    static const int kMaxTests = 17;

    Registry();

    /** @return false if full, null, or the id is already registered. */
    bool add(const Test* test);
    const Test* find(const char* id) const;
    int count() const { return count_; }
    const Test* at(int index) const;

    /**
     * Run one test.
     * An unknown id is UNKNOWN with reason test_not_registered.
     * It is not REJECTED: absence is not a refutation.
     */
    Result run(const char* id, const Identity& identity, Evidence& evidence) const;

private:
    const Test* tests_[kMaxTests];
    int count_;
};

}  // namespace cap

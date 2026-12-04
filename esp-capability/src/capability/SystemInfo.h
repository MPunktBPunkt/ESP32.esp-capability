#pragma once

#include "Test.h"

namespace cap {

/**
 * Gate-0 identity read. PASS means the adapter supplied version, chip, MAC,
 * and a core count. It does not claim RF, calibration, or a logged boot.
 */
class SystemInfoTest : public Test {
public:
    const char* id() const override { return "SYSTEM.INFO"; }
    const char* capability() const override { return "SYSTEM"; }
    Result run(const Identity& identity, Evidence& evidence) const override;
};

}  // namespace cap

#pragma once

#include "Evidence.h"
#include "Identity.h"

namespace cap {

class Test {
public:
    virtual ~Test() = default;
    virtual const char* id() const = 0;
    virtual const char* capability() const = 0;
    virtual Result run(const Identity& identity, Evidence& evidence) const = 0;
};

}  // namespace cap

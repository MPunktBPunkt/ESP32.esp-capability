#pragma once

#include "../capability/Rf.h"

namespace caphw {

/**
 * CSI callback copies into a small internal ring. The caller drains that ring
 * into PSRAM. No transmit, no scan, and no register write.
 */
void measureRfCsi(cap::RfSample& out, uint32_t durationMs);

/**
 * Home channel, one bandwidth attempt, then two other 2.4 GHz channels.
 * The original channel and bandwidth are written back with the public
 * Wi-Fi configuration calls. PLL and PHY registers are only read.
 */
void measureRfMatrix(cap::RfSample& out);

}  // namespace caphw

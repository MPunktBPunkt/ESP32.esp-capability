#pragma once

#include "../capability/Rf.h"

namespace caphw {

/**
 * CSI callback copies into a small internal ring. The caller drains that ring
 * into PSRAM. No transmit, no scan, and no register write.
 */
void measureRfCsi(cap::RfSample& out, uint32_t durationMs);

/** Associated STA only. Does not call esp_wifi_set_channel or set_bandwidth. */
void measureRfSnap(cap::RfSample& out, uint32_t durationMs);

/**
 * One CSI window and a one-line summary of the callback payload.
 * Reads the known register bytes. Does not write them and does not transmit.
 */
void printCsiHold(uint32_t durationMs);

/** Current public STA reading. Does not change the channel. */
void readSta(cap::RfConfig& cfg);

/**
 * Home channel, one bandwidth attempt, then two other 2.4 GHz channels.
 * The original channel and bandwidth are written back with the public
 * Wi-Fi configuration calls. PLL and PHY registers are only read.
 */
void measureRfMatrix(cap::RfSample& out);

}  // namespace caphw

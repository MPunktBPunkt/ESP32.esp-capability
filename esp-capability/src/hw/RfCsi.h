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
 * One whitelisted RX-gain step, or a read of the current state.
 * Accepted force pairs are (0,0) and (1,0). STEP samples the register
 * before any restore. RESTORE writes back the bits this command saved.
 * It does not call set_channel and it does not write regi2c blocks
 * 0x62, 0x63, 0x65, or 0x67.
 */
const char* handleRxGain(const char* args);

/**
 * Home channel, one bandwidth attempt, then two other 2.4 GHz channels.
 * The original channel and bandwidth are written back with the public
 * Wi-Fi configuration calls. PLL and PHY registers are only read.
 */
void measureRfMatrix(cap::RfSample& out);

}  // namespace caphw

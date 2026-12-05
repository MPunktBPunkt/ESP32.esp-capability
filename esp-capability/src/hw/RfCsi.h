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
 * PSQ, PSM, PSN, PSW, and PSR only change the Wi-Fi power-save mode and
 * this register. They do not call set_channel, the AGC functions, or
 * regi2c stores. PSM and PSN set the mode, wait, then call
 * phy_force_rx_gain(1, 0) and read the word on one schedule. PSL does
 * that once under WIFI_PS_NONE and reads the word through 2 s. AGCR
 * forces the two known field pairs under WIFI_PS_NONE and only reads
 * the gain word, the three AGC words, phy_get_rx_gain, and RSSI. PSW repeats
 * that window without setting the mode again. (0, 0) runs only when bit
 * 23 is still 1 at the end of the window.
 */
const char* handleRxGain(const char* args);

/**
 * Home channel, one bandwidth attempt, then two other 2.4 GHz channels.
 * The original channel and bandwidth are written back with the public
 * Wi-Fi configuration calls. PLL and PHY registers are only read.
 */
void measureRfMatrix(cap::RfSample& out);

}  // namespace caphw

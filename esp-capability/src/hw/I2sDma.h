#pragma once

#include "../capability/I2s.h"

namespace caphw {

/**
 * I2S0 standard-mode TX, Philips 16-bit stereo, GPIOs left unused.
 * Runs 8 kHz, then 16 kHz, then 48 kHz, and stops when a step is not stable.
 * Deletes the channel before returning. No pin is driven and nothing is read back.
 */
void measureI2sDma(cap::I2sSample& out);

/**
 * I2S0 standard-mode RX, GPIOs left unused.
 * 16-bit stereo at 48, 96, then 192 kHz, then one 48 kHz step each for
 * 24-bit stereo, 32-bit stereo, and 16-bit mono when the first step is stable.
 * Deletes the channel before returning. No pin is driven and no pattern is checked.
 */
void measureI2sRx(cap::I2sRxSample& out);

/**
 * I2S0 full duplex, Philips 16-bit stereo.
 * dout and din are both GPIO4. BCLK and WS stay off the header.
 * Rates are 8 kHz, then 16 kHz, then 48 kHz. Stops when a compare fails.
 */
void measureI2sLoop(cap::I2sLoopSample& out);

/**
 * GPIO4 pad, same clocks as the 16-bit stereo loopback.
 * 48 kHz reference, then 24-bit, 32-bit, mono, then the reference again.
 * Stops before the variants if the reference does not match.
 */
void measureI2sWidth(cap::I2sCharSample& out);

/**
 * GPIO4 pad, 16-bit stereo only.
 * Reference at 48 kHz, then the rate ladder. Stops at the first reject or
 * integrity failure and probes once between the last pass and that rate.
 */
void measureI2sRate(cap::I2sCharSample& out);

}  // namespace caphw

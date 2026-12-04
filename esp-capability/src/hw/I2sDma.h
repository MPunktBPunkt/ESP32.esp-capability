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

}  // namespace caphw

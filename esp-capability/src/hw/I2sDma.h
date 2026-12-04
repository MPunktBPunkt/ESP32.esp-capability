#pragma once

#include "../capability/I2s.h"

namespace caphw {

/**
 * I2S0 standard-mode TX, Philips 16-bit stereo, GPIOs left unused.
 * Runs 8 kHz, then 16 kHz, then 48 kHz, and stops when a step is not stable.
 * Deletes the channel before returning. No pin is driven and nothing is read back.
 */
void measureI2sDma(cap::I2sSample& out);

}  // namespace caphw

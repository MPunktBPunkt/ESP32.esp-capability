#pragma once

#include "../capability/Stream.h"

namespace caphw {

/**
 * Ping-pong AHB-GDMA from internal RAM to PSRAM.
 * Synthetic int8 IQ. Direct DMA, no internal bounce buffer.
 * One short block series and one 5 s stream per block size.
 */
void measureMemStream(cap::StreamSample& out);

}  // namespace caphw

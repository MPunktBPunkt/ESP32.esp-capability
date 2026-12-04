#pragma once

#include "../capability/Mem.h"

namespace caphw {

/**
 * CPU memcpy of a synthetic int8 IQ buffer.
 * Paths are internal RAM and PSRAM, both directions, for about 50 ms per size.
 * Sizes that do not fit are recorded and skipped. No radio and no I2S.
 */
void measureMemBurst(cap::MemSample& out);

/**
 * Same copies held for about 3 seconds.
 * The loop yields about once every 400 ms so the network task can run.
 */
void measureMemHold(cap::MemSample& out);

/**
 * AHB-GDMA async memcpy on the same IQ buffers.
 * A call the driver rejects is not retried through a CPU copy.
 */
void measureMemDma(cap::MemSample& out);

}  // namespace caphw

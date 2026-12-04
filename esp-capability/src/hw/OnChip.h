#pragma once

#include "../capability/Clock.h"
#include "../capability/Timer.h"

namespace caphw {

/** Read XTAL, APB, and CPU through esp_clk_tree. No external reference. */
void readClock(cap::ClockSample& out);

/**
 * Run one 1 MHz GPTimer for about 100 ms and compare it with esp_timer.
 * Deletes the timer before returning.
 */
void measureTimer(cap::TimerSample& out);

}  // namespace caphw

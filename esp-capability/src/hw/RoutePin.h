#pragma once

#include "../capability/Route.h"

namespace caphw {

/**
 * Sample GPIO4 while named GPIO-matrix outputs are connected, then release the pin.
 * No RF, PLL, or PHY register is written. The index name is not treated as the signal.
 */
void measureRoute(cap::RouteSample& out);

}  // namespace caphw

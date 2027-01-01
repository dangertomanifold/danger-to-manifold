#pragma once
// Ours: what parts cost follows the class of the car. The parts in the disc's tables are priced by
// the tables with the same formula; here it prices what no table has (Fuel, Ignition, the service).
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace gt2::prices {

// 1 for a 57,000 Cr car (BMW 330Ci), .5 for the cheapest, 2.5 for race cars and the like.
inline double Factor(uint32_t carPrice) { return std::clamp(std::pow(carPrice / 57000.0, .4), .5, 2.5); }
inline int ForCar(int base, uint32_t carPrice) { return base > 0 ? std::max(50, int(base * Factor(carPrice) / 50 + .5) * 50) : 0; } // never free: the Workshop reads 0 as "nothing to do"

// A visit of the hired tuner, $199 to $499 in steps of $50: up to $200 for the class of the car, $100 for a turbo.
inline int Tuner(uint32_t carPrice, bool turbo) { return 199 + 50 * (int(std::lround(std::clamp((Factor(carPrice) - .5) / 1.2, 0.0, 1.0) * 4)) + (turbo ? 2 : 0)); }

} // namespace gt2::prices

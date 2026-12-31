#pragma once
// Ours: what the cars cost in the years of GT4, in US dollars. A new one costs what it did when it was new (a classic what a good
// one did in 2004), a used one what a typical one did at the end of 2004. The disc's tables keep their own prices, which are the
// class of the car for the price of its parts (part_prices.h) and stand in for a car that has none here.
#include <cstdint>
#include <optional>

namespace gt2::prices {
struct CarPrice {
    int fresh = 0, used = 0;
};
std::optional<CarPrice> OfCar(uint32_t carId);
// The value on the used market, for a car whose price in the tables is `tablePrice`.
inline int Used(uint32_t carId, int tablePrice) {
    const auto p = OfCar(carId);
    return p ? p->used : tablePrice / 2;
}
inline int Fresh(uint32_t carId, int tablePrice) {
    const auto p = OfCar(carId);
    return p ? p->fresh : tablePrice;
}
} // namespace gt2::prices

#include "gt2formats/car_prices.h"

#include <algorithm>
#include <iterator>

namespace gt2::prices {
namespace {
consteval uint32_t Id(const char (&id)[6]) { // PackCarId
    uint32_t v = 0;
    for (int i = 0; i < 5; i++) {
        const char c = id[i];
        v = v << 6 | uint32_t(c == '-' ? 0 : c <= '9' ? c - '0' + 1 : c - 'a' + 11);
    }
    return v;
}
struct Row {
    uint32_t id;
    int fresh, used;
};
constexpr Row kRows[] = {
#include "gt2formats/car_prices.inc"
};
static_assert(std::is_sorted(std::begin(kRows), std::end(kRows), [](const Row& a, const Row& b) { return a.id < b.id; }));
} // namespace

std::optional<CarPrice> OfCar(uint32_t carId) {
    const Row* at = std::lower_bound(std::begin(kRows), std::end(kRows), carId, [](const Row& r, uint32_t id) { return r.id < id; });
    if (at == std::end(kRows) || at->id != carId) return std::nullopt;
    return CarPrice{at->fresh, at->used};
}
} // namespace gt2::prices

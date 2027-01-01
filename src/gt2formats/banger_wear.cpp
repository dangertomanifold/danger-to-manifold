#include "gt2formats/banger_wear.h"

#include <algorithm>
#include <cmath>

namespace gt2::banger {
namespace {
double Uniform(uint32_t& state) { // splitmix32
    uint32_t z = state += 0x9E3779B9u;
    z = (z ^ z >> 16) * 0x85EBCA6Bu, z = (z ^ z >> 13) * 0xC2B2AE35u, z ^= z >> 16;
    return (z + .5) / 4294967296.0;
}
// A whole race takes `easy` of a part whatever one does, and `hard` more for the worst one can do all the way.
struct Life { double start, easy, hard; };
constexpr Life kLife[kParts] = {
    {.20, .18, .90}, // engine
    {.20, .16, .60}, // gearbox
    {.20, .20, 3.60}, // brakes: nobody brakes all the way round
    {.20, .25, 2.80}, // tyres, neither do they slide
    {.15, .60, 0},    // exhaust: rust
};
} // namespace

Car::Car(const Lot& lot, uint32_t seed) : strain_(std::clamp(1 + (lot.strain - 1) * .25, 1.0, 1.35)) {
    for (size_t i = 0; i < kParts; i++) {
        start_[i] = used_[i] = kLife[i].start + .30 * std::clamp(lot.worn[i], 0.0, 1.0);
        luck_[i] = .78 + .44 * Uniform(seed);
        if (used_[i] >= kTired) told_[i] = 1;
    }
}

int Car::Step(const Driving& d) {
    if (d.shifted) shift_ = d.revs;
    if (d.share <= 0) return -1;
    const double high = std::clamp((d.revs - .70) / .28, 0.0, 1.0);
    const double use[kParts] = {d.throttle * d.throttle * (.31 + .69 * high), std::clamp((shift_ - .70) / .25, 0.0, 1.0), d.brake, d.slide, 0};
    int news = -1;
    for (int i = 0; i < kParts; i++) {
        const auto p = size_t(i);
        used_[p] = std::min(1.0, used_[p] + d.share * luck_[p] * (kLife[i].easy + kLife[i].hard * use[i]) * (i == kEngine ? strain_ : 1));
        if (const int stage = Broken(i) ? 2 : Tired(i) ? 1 : 0; stage > told_[p]) told_[p] = stage, news = news < 0 ? i : news; // the worst first: the engine is part 0
    }
    return news;
}

double IgnitionDies(uint32_t seed, bool rival) {
    const double lot = Uniform(seed), when = Uniform(seed);
    return lot < (rival ? .25 : .35) ? .25 + .7 * when : 2;
}

double Kept(double before, const Car& car, int part) {
    const double after = std::min(1.0, before + std::max(0.0, car.Gained(part)) * .4);
    return car.Broken(part) ? std::max(after, .98) : after;
}
} // namespace gt2::banger

#include "gt2formats/race_faults.h"

#include <cmath>

namespace gt2::wear {
double RoadTrouble::Uniform() { // splitmix32
    uint32_t z = state_ += 0x9E3779B9u;
    z = (z ^ z >> 16) * 0x85EBCA6Bu, z = (z ^ z >> 13) * 0xC2B2AE35u, z ^= z >> 16;
    return (z + .5) / 4294967296.0;
}
void RoadTrouble::Lot(Part& p, double km) { p.diesAt = -std::log(Uniform()) * km / (p.worn * p.worn); } // the odds of 1 in `km` for every km with one all but dead
RoadTrouble::RoadTrouble(const Wear& wear, const dyno::Parts& parts, uint32_t seed, double diesAt)
    : spark_(!parts.diesel && !parts.pump), ecu_(!parts.carburettor && !parts.pump), jets_(parts.carburettor), parts_(parts), state_(seed) {
    Mended(wear);
    drops_ = injector_.dead ? wear.drops : !jets_ && Uniform() < .4;
    const bool coil = !coil_.dead && coil_.worn >= kWorn, injector = !injector_.dead && injector_.worn >= kWorn;
    if (coil) Lot(coil_, 80);
    if (injector) Lot(injector_, 100);
    if (diesAt >= 0 && (coil || injector)) (coil && (!injector || coil_.worn >= injector_.worn) ? coil_ : injector_).diesAt = diesAt;
}
void RoadTrouble::Mended(const Wear& w) {
    const auto keep = [](Part& p, double worn) { p.worn = worn, p.dead = worn >= 1; if (p.dead || worn < kWorn) p.diesAt = 1e9; };
    keep(coil_, spark_ ? w.coils : 0), keep(injector_, w.injectors);
    turbo_ = parts_.Turbo() ? w.turbo : 0, surge_ = wear::Surge(w, parts_), falls_ = 0;
    code_ = ecu_ && !w.cleared && (w.code || Dead()), burst_ = 0;
    grace_ = ecu_ && !code_ && Dead() ? 600 : 0;
    culprit_ = coil_.dead ? kCoil : injector_.dead ? kInjector : !code_ ? kNone : turbo_ >= kSurges && turbo_ >= coil_.worn && turbo_ >= injector_.worn ? kTurbo : coil_.worn >= injector_.worn ? kCoil : kInjector;
}
RoadTrouble::Now RoadTrouble::Step(double km, bool pulling) {
    Now now;
    const auto stores = [&](What what) { code_ = true, culprit_ = what, burst_ = falls_ = 0, now.changed = true, now.what = what; };
    for (Part* p : {&coil_, &injector_})
        if (!p->dead && km >= p->diesAt) return p->dead = true, stores(p == &coil_ ? kCoil : kInjector), code_ = ecu_, now;
    if (grace_ > 0 && --grace_ == 0) return stores(coil_.dead ? kCoil : kInjector), now;
    const bool comesAndGoes = injector_.dead && drops_; // in limp mode too
    if (burst_ > 0) {
        now.cut = burst_ % 5 >= 2, now.what = culprit_; // it stutters
        if (--burst_ == 0 && hard_ && ecu_ && !code_) stores(culprit_);
        return now;
    }
    const auto starts = [&](What what, bool hard, int least, int more) { culprit_ = now.what = what, hard_ = hard, burst_ = int(least + Uniform() * more), now.began = true; };
    if (comesAndGoes && pulling && Uniform() < 1 / (30 * 5.)) return starts(kInjector, false, 12, 25), now;
    if (code_) return now;
    if (falls_ > 0) {
        if (--falls_ == 0 && hard_ && ecu_) stores(kTurbo);
        return now;
    }
    if (!pulling) return now;
    for (const Part* p : {&coil_, &injector_}) {
        const bool coil = p == &coil_;
        if (Dead() || p->worn < kWorn) continue;
        const double bad = (p->worn - kWorn) / (1 - kWorn);
        if (Uniform() >= 1 / (30 * ((coil ? 110 : 150) - (coil ? 95 : 120) * bad))) continue;
        const bool hard = Uniform() < .02 + .5 * bad;
        return starts(coil ? kCoil : kInjector, hard, hard ? 22 : 7, hard ? 14 : 8), now;
    }
    if (surge_) {
        const double bad = std::min(1.0, (turbo_ - kSurges) / (1 - kSurges));
        if (Uniform() < 1 / (30 * (160 - 120 * bad))) hard_ = Uniform() < .05 + .6 * bad, falls_ = int(40 + Uniform() * 40), culprit_ = now.what = kTurbo, now.began = true;
    }
    return now;
}
bool RoadTrouble::Clear() {
    if (!code_) return false;
    code_ = false;
    if (Dead()) grace_ = int(30 * (5 + 55 * Uniform() * Uniform())); // more often soon than late
    return true;
}
Wear RoadTrouble::On(Wear w) const {
    const auto put = [](double& v, const Part& p) { if (p.dead) v = 1; else if (v >= 1) v = p.worn; };
    if (spark_) put(w.coils, coil_);
    put(w.injectors, injector_);
    w.drops = injector_.dead && drops_, w.code = code_, w.cleared = !code_ && Dead();
    return w;
}
} // namespace gt2::wear

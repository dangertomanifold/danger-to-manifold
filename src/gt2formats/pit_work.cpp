#include "gt2formats/pit_work.h"

#include "gt2formats/engine_heat.h"

#include <algorithm>
#include <cmath>

namespace gt2::wear {
namespace {
constexpr int kSeconds[kRepairs] = {4, 9, 10, 14, 3, 6}; // oil, clutch, turbo, engine, coils, injectors
constexpr double kHeavy = .7, kWorth[kRepairs] = {.3, .25, kTurboSound, .15, 1, kClogged}; // the wear from which a part is worth touching
double Left(const Wear& w, const PitCar& car) { // of the power a race uses: the upper half of the revs
    double sum = 0;
    for (int z = 2; z < dyno::kZones; z++) sum += PowerLeft(w, car.parts, car.map, car.parts.ZoneRpm(z)) / (dyno::kZones - 2);
    return sum;
}
Wear Fixed(Wear w, unsigned parts) {
    for (int k = 0; k < kRepairs; k++) if (parts >> k & 1) Part(w, kService + k) = 0;
    if (parts && !Dead(w)) w.code = w.cleared = false; // the crew has a scanner
    return w;
}
int Cost(int k, const PitCar& car, const Wear& now) {
    return k < kServices ? ServicePrice(kService + k, car.price, car.parts, now, car.partPrice[k]) : NewPrice(kService + k, car.price, car.parts);
}
} // namespace

Wear PitCrew::At(double km, Causes* causes) const {
    const double driven = std::max(0.0, km - from_);
    double peak = 0;
    for (int z = 0; z < dyno::kZones; z++) peak = std::max(peak, dyno::TrimPower(car_.parts, car_.map, trim_, car_.parts.ZoneRpm(z)));
    const dyno::Map map = dyno::Trimmed(car_.map, car_.parts, trim_);
    Causes now;
    const Wear w = After(wear_, car_.parts, &map, {driven, car_.peakNm * peak, from_ == 0}, &now);
    if (causes) {
        *causes = causes_;
        if (driven > .1 || causes_.egt == 0) { // a moment on another setting wears nothing worth a word
            for (const auto flag : {&Causes::heat, &Causes::knock, &Causes::lean, &Causes::rods, &Causes::antilag, &Causes::clutch, &Causes::smoke}) causes->*flag = causes->*flag || now.*flag;
            causes->egt = std::max(causes->egt, now.egt);
        }
        causes->oil = now.oil, causes->heat = causes_.heat;
    }
    return w;
}

void PitCrew::Trim(const dyno::Trim& trim, double km) {
    if (km > from_) {
        Causes causes;
        const Wear now = At(km, &causes);
        if (km - from_ > .1) causes_ = causes;
        wear_ = now, from_ = km;
    }
    trim_ = trim;
}

void PitCrew::Overheated(double seconds, double km) {
    if (seconds <= 0) return;
    Trim(trim_, km); // what was driven before it
    wear_.engine = std::min(1.0, wear_.engine + seconds * EngineHeat::kHarm);
    if (Turbo()) wear_.turbo = std::min(1.0, wear_.turbo + seconds * EngineHeat::kHarm);
    causes_.heat = true;
}

std::vector<PitChoice> PitCrew::Choices(double km) const {
    std::vector<PitChoice> out = {{"TYRES", 0, kTyreSeconds, 0}};
    const Wear now = At(km);
    const auto add = [&](std::string name, unsigned wanted) {
        PitChoice c{std::move(name), 0, kTyreSeconds, 0};
        for (int k = 0; k < kRepairs; k++) {
            Wear copy = now;
            if (!(wanted >> k & 1) || Part(copy, kService + k) < kWorth[k] || (k == 2 && !car_.parts.Turbo()) || (k == 4 && car_.parts.diesel)) continue;
            c.parts |= 1u << k, c.seconds += kSeconds[k], c.cost += wear::Cost(k, car_, now);
        }
        if (c.parts && c.parts != out.back().parts && cost_ + c.cost <= car_.money) out.push_back(std::move(c));
    };
    add("TYRES + OIL", 1);
    unsigned heavy = 0; // what may not last, or holds the car up
    for (int k = 0; k < kRepairs; k++) {
        Wear copy = now;
        if (Part(copy, kService + k) >= std::min(kHeavy, kWorth[k] + .4) || (k == 5 && now.injectors >= kClogged)) heavy |= 1u << k;
    }
    add("TYRES + WORN PARTS", heavy);
    add("FULL REPAIR", (1u << kRepairs) - 1);
    return out;
}

int PitCrew::Advised(double km, double kmLeft) const { return Best(km, kmLeft).first; }
bool PitCrew::WorthStop(double km, double kmLeft) const { return Best(km, kmLeft).second > kLaneSeconds + kTyreSeconds; }

std::pair<int, double> PitCrew::Best(double km, double kmLeft) const {
    const auto choices = Choices(km);
    const Wear now = At(km);
    int best = 0;
    double most = 0;
    for (size_t i = 1; i < choices.size(); i++) {
        // The lap time goes with about the cube root of the power; 40 m/s is a race's usual average.
        const double seconds = kmLeft * 1000 / 40, gain = Gains(choices[i].parts).power;
        double won = seconds * (1 - std::cbrt(1 / gain)) - (choices[i].seconds - kTyreSeconds);
        if ((choices[i].parts & 1) && now.oil > .6) won += 10;                          // old oil eats the engine
        if ((choices[i].parts & 2) && Gains(choices[i].parts).clutch > 1.2) won += 10;  // it slips
        if (won > most) most = won, best = int(i);
    }
    return {best, most};
}

PitCrew::Gain PitCrew::Gains(unsigned parts) const {
    const Wear then = Fixed(raced_, parts);
    return {Left(then, car_) / Left(raced_, car_), ClutchHold(then) / ClutchHold(raced_), (TurboLag100(raced_, car_.parts) - TurboLag100(then, car_.parts)) * 100, LimpMode(then, car_.parts) ? 0 : TurboBoost(then), LimpMode(raced_, car_.parts) && !LimpMode(then, car_.parts)};
}

double PitCrew::PowerGain(unsigned parts, double rpm) const {
    return PowerLeft(Fixed(raced_, parts), car_.parts, car_.map, rpm) / PowerLeft(raced_, car_.parts, car_.map, rpm);
}

PitCrew::Gain PitCrew::Changed(const PitCar& car, const Wear& was, const Wear& now) {
    const bool limps = LimpMode(was, car.parts), limp = LimpMode(now, car.parts);
    return {Left(now, car) / Left(was, car), 1, 0, limp ? 0 : TurboBoost(now), limps && !limp};
}

double PitCrew::Power() const { return Left(raced_, car_); }

void PitCrew::Change(const Wear& now) {
    for (Wear* w : {&wear_, &raced_}) w->coils = now.coils >= 1 ? 1 : std::min(w->coils, .93), w->injectors = now.injectors >= 1 ? 1 : std::min(w->injectors, .93), w->drops = now.drops, w->code = now.code, w->cleared = now.cleared;
}

void PitCrew::Repair(unsigned parts, double km) {
    const Wear now = At(km);
    for (int k = 0; k < kRepairs; k++) if (parts >> k & 1) cost_ += wear::Cost(k, car_, now);
    wear_ = Fixed(now, parts), raced_ = Fixed(raced_, parts), from_ = km;
}

} // namespace gt2::wear

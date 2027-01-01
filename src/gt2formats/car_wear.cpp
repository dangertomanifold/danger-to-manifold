#include "gt2formats/car_wear.h"
#include "gt2formats/backyard_mods.h"
#include "gt2formats/engine_extras.h"
#include "gt2formats/part_prices.h"

#include <algorithm>
#include <cmath>

#include "game/sim/car_body.h"
#include "game/sim/car_setup.h"
#include "gt2formats/car_params.h"

namespace gt2::wear {
namespace {
constexpr double kStep = 250;
double From(int byte) { return std::min(byte / kStep, 1.0); }
int To(double v) { return int(std::lround(std::clamp(v, 0.0, 1.0) * kStep)); }
constexpr double kLevels = 15; // of the coils and the injectors
int Level(double v) { return int(std::lround(std::clamp(v, 0.0, 1.0) * kLevels)); }
// A share of the life per km of racing.
constexpr double kOilLife = 250, kEngineLife = 6000, kTurboLife = 4000, kClutchLife = 1500, kCoilLife = 1500, kInjectorLife = 2500;
} // namespace

Wear Of(const CarConfig& c) {
    Wear w{From(c.word80 & 0xFF), From(c.word7C & 0xFF), From(c.word7C >> 8), From(c.word80 >> 8), (c.steering & 15) / kLevels, (c.steering >> 4 & 15) / kLevels, (c.steering & 0x100) != 0};
    if (w.injectors >= 1) w.drops = !w.code, w.code = true;
    return w;
}
void Put(CarConfig& c, const Wear& w) {
    c.word7C = uint16_t(To(w.engine) | To(w.turbo) << 8);
    c.word80 = uint16_t(To(w.oil) | To(w.clutch) << 8);
    c.steering = uint16_t((c.steering & 0xFE00) | Level(w.coils) | Level(w.injectors) << 4 | ((Level(w.injectors) == 15 ? !w.drops : w.code || Dead(w)) ? 0x100 : 0));
}

Wear After(Wear w, const dyno::Parts& fitted, const dyno::Map* map, const Use& use, Causes* causes) {
    dyno::Parts parts = fitted;
    parts.backyard = 0; // what those do to the engine is in StrainOf, all together
    double engine = 1 / kEngineLife, turbo = 1 / kTurboLife, clutch = 1 / kClutchLife, knock = 0, lean = 0, heat = 0, boost = 0;
    if (map) {
        dyno::Map m = *map;
        dyno::Clamp(m, parts);
        const dyno::Map own = dyno::WithoutSmoke(m);
        for (int z = 1; z < dyno::kZones; z++) { // a race stays above 3000 rpm
            const auto r = dyno::Read(parts, m, parts.ZoneRpm(z), dyno::RaceHeat(m));
            knock = std::max(knock, r.knock - .5), boost = std::max(boost, r.boost), heat = std::max(heat, r.exhaustTemp - 950);
            // Petrol burns the pistons lean, a diesel does it rich.
            lean = std::max(lean, parts.diesel ? (16.2 - dyno::Read(parts, own, parts.ZoneRpm(z), dyno::RaceHeat(m)).afr) / 1.4 : r.afr - 13.3);
        }
        const double rods = parts.forged || !parts.Turbo() ? 0 : std::max(0.0, boost - (parts.diesel ? 1.9 : 1.05)); // what stock rods take
        engine += .0012 * std::max(knock, 0.0) + .004 * std::max(lean, 0.0) + .02 * rods;
        turbo += .00002 * std::max(heat, 0.0) + (map->antilag == 2 ? .004 : map->antilag == 1 ? .0015 : 0);
        // The smoke map's soot scours the bores and the turbine; its heat is in `heat` already.
        engine += m.smoke == 2 ? .0015 : m.smoke == 1 ? .0004 : 0;
        turbo += m.smoke == 2 ? .003 : m.smoke == 1 ? .0008 : 0;
        // What burns behind the valves off the throttle beats on the turbine and on the exhaust valves. The two old settings wore nothing.
        if (const double late = std::max(0, dyno::Overrun(m) - dyno::kLightOverrun) / 25.; late > 0 && m.overrun) turbo += .0025 * late * late, engine += .0004 * late * late; // a diesel's post-injection too
        if (m.flatShift && parts.Turbo()) turbo += .0004; // it is never let go
        engine *= dyno::Wearing(m), turbo *= dyno::Wearing(m);
        if (causes) causes->smoke = m.smoke != 0;
        if (causes) causes->knock = knock > .1, causes->lean = lean > .1, causes->rods = rods > .05, causes->antilag = map->antilag != 0, causes->egt = heat + 950;
    }
    if (parts.clutchNm > 0 && use.peakNm > parts.clutchNm * ClutchHold(w)) clutch += .012 * std::min(3.0, use.peakNm / (parts.clutchNm * ClutchHold(w)) * 2 - 1);
    if (const auto strain = backyard::StrainOf(fitted); fitted.backyard) {
        engine *= strain.engine, turbo *= strain.turbo;
        if (causes && (strain.engine > 1 || strain.turbo > 1 || strain.injectors > 1)) causes->backyard = fitted.backyard;
    }
    engine *= extras::WearShare(parts, parts.ZoneRpm(dyno::kZones - 1)), turbo *= extras::TurboWearShare(parts);
    if (w.injectors > kClogged) engine += .003 * (w.injectors - kClogged) / (1 - kClogged); // it runs lean, a diesel's nozzle dribbles
    if (causes) causes->clutch = clutch > .005, causes->oil = w.oil > .8;
    const double old = 1 + 5 * std::pow(std::max(0.0, w.oil - .6) / .4, 2); // used oil
    const double was = w.engine;
    w.engine += use.km * engine * old, w.oil += use.km / kOilLife * (parts.Turbo() ? 1.3 : 1), w.clutch += use.km * clutch;
    if (map && map->launch && use.start && use.km > .1) w.clutch += .002 * std::pow(map->launch100 / 40., 2); // the higher it is let go, the longer it slips
    if (parts.Turbo()) w.turbo += use.km * turbo * old;
    if (!parts.diesel) w.coils += w.coils >= 1 ? 0 : use.km / kCoilLife * (parts.WeakSpark() ? 3 : parts.plugs >= 2 ? .6 : 1);
    w.injectors += use.km / kInjectorLife * backyard::StrainOf(fitted).injectors * (parts.carburettor && !parts.Turbo() && parts.fuel ? .5 : 1); // a filter in front of the jets
    if (parts.diesel && parts.plugs) w.engine = std::max(was, w.engine - (w.engine - was) * .15); // glow plugs: no more rough cold starts
    for (double* v : {&w.oil, &w.engine, &w.turbo, &w.clutch, &w.coils, &w.injectors}) *v = std::clamp(*v, 0.0, 1.0);
    if (was <= kWornOut) w.engine = std::min(w.engine, kWornOut);
    return w;
}

double EnginePower(const Wear& w) { return 1 - .35 * std::pow(w.engine, 1.4); }
namespace {
double Spark(const Wear& w, const dyno::Parts& parts) { return parts.diesel || w.coils < 1 ? 1 : parts.carburettor ? .6 : .75; } // a cylinder short
double Fuelled(const Wear& w) { return 1 - .25 * std::pow(std::clamp((w.injectors - .3) / .7, 0.0, 1.0), 1.3); }
constexpr double kLimpPower = .8; // of the torque without boost
double Uniform(uint32_t seed, uint32_t salt) {
    uint32_t h = (seed ^ salt * 0x9E3779B9u) * 0x85EBCA6Bu;
    h = (h ^ h >> 15) * 0xC2B2AE35u, h ^= h >> 13, h *= 0x27D4EB2Fu, h ^= h >> 16;
    return h / 4294967296.0;
}
double TurboTired(const Wear& w) { return std::clamp((w.turbo - kTurboSound) / (1 - kTurboSound), 0.0, 1.0); }
}
double TurboBoost(const Wear& w) { return 1 - std::pow(TurboTired(w), 1.4); }
double PowerLeft(const Wear& w, const dyno::Parts& parts, const dyno::Map& map, double rpm) {
    const bool limp = LimpMode(w, parts);
    return EnginePower(w) * dyno::BoostPower(parts, map, rpm, limp && parts.Turbo() ? 0 : TurboBoost(w)) * Spark(w, parts) * Fuelled(w) * (limp ? kLimpPower : 1);
}
bool LimpMode(const Wear& w, const dyno::Parts& parts) { return !w.cleared && !parts.carburettor && !parts.pump && ((!parts.diesel && w.coils >= 1) || w.injectors >= 1 || w.code); }

namespace {
std::string Note(const char* start, double left, const char* of, bool rebuild) {
    const int percent = int(left * 100 + .5);
    return percent >= int(kNoticed * 100 + .5) ? std::string() : start + std::to_string(percent) + of + (rebuild ? " The Workshop rebuilds it." : "");
}
} // namespace
std::string EngineNote(const Wear& w) { return Note("The engine is worn and makes ", EnginePower(w), "% of its power.", w.engine > kLowOilPressure); }
std::string TurboNote(const Wear& w) { return Note("The turbo is worn and makes ", TurboBoost(w), "% of its boost.", w.turbo >= kTurboWorn); }
std::vector<Fault> FaultsOf(const Wear& w, const dyno::Parts& parts) {
    std::vector<Fault> out;
    if (NoStart(w)) out.push_back({kService + 3, 2, "Engine does not start", "ENGINE DEAD", "It will not race until the engine has been rebuilt.", "The Workshop rebuilds the engine."});
    else if (w.engine > kLowOilPressure) out.push_back({kService + 3, 2, "Low oil pressure", "LOW OIL PRESSURE", "Worn bearings. The engine is down on power and gets worse with every race.", "The Workshop rebuilds the engine."});
    if (!parts.diesel && w.coils >= 1) out.push_back({kService + 4, 1, "Ignition coil dead", "COIL DEAD",
        parts.carburettor ? "It runs on one cylinder less, rough and weak." : "A cylinder misfires. The ECU is in limp mode: few revs, little power.", "The Workshop fits a new one."});
    if (w.injectors >= kClogged) {
        const bool cuts = w.injectors >= 1 && w.drops && !parts.carburettor, leaks = w.injectors >= 1 && parts.diesel && !cuts, limp = w.injectors >= 1 && LimpMode(w, parts);
        out.push_back({kService + 5, 1, parts.carburettor ? "Carburettor jets clogged" : cuts ? "Injector cuts out" : leaks ? "Injector leaks" : parts.diesel ? "Injectors worn" : "Injectors clogged",
            parts.carburettor ? "JETS CLOGGED" : cuts ? "INJECTOR CUTS OUT" : leaks ? "INJECTOR LEAKS" : parts.diesel ? "INJECTORS WORN" : "INJECTORS CLOGGED",
            cuts ? limp ? "A cylinder comes and goes. The ECU is in limp mode: few revs, little power." : "A cylinder comes and goes."
            : parts.diesel ? limp ? "Too much fuel: black smoke, a hot exhaust, and limp mode." : "Too much fuel. Black smoke, a hot exhaust, and it wears the engine."
            : limp ? "The mixture is lean and hot. The ECU is in limp mode." : "The mixture is lean, the exhaust hot. Less power, and it wears the engine.", "The Workshop cleans or replaces them."});
    }
    if (parts.Turbo() && w.turbo >= kTurboWorn) out.push_back({kService + 2, 1, "Turbo worn", "TURBO WORN", "It burns oil and cannot hold its boost.", "The Workshop rebuilds or replaces it."});
    if (w.code && !Dead(w) && LimpMode(w, parts)) { // worn is enough for one: the worst of them
        const double coils = parts.diesel ? 0 : w.coils, turbo = parts.Turbo() ? w.turbo : 0, most = std::max({coils, w.injectors, turbo});
        const bool good = most < kSurges;
        out.push_back({kScanner, 1, good ? "Limp mode, code stored" : most == turbo ? "Boost deviation" : most == coils ? "Misfire code stored" : "Mixture code stored", good || most != turbo ? "LIMP MODE" : "BOOST DEVIATION",
            good ? "The part is good again, but the ECU remembers. It holds the engine back until the code is cleared."
            : most == turbo ? "The worn turbo cannot hold its boost. The ECU is in limp mode until the code is cleared."
            : "A worn part has set a code. The ECU is in limp mode until it is cleared.", "Clear the code with the scanner in the Workshop."});
    }
    if (parts.backyard & backyard::Bit(backyard::kEgr) && parts.luck != backyard::kGood) // not every ECU notices
        out.push_back({kBlanked, 1, "EGR flow too low", "EGR CODE", "Somebody has blanked the EGR valve and the ECU has noticed. It is only the lamp.", "Take the beer can out, or live with the lamp."});
    return out;
}
int Lamp(const Wear& w, const dyno::Parts& parts, double power) {
    int lamp = LimpMode(w, parts) ? 1 : EngineLamp(power / (Spark(w, parts) * Fuelled(w)));
    for (const Fault& f : FaultsOf(w, parts)) lamp = std::max(lamp, f.lamp);
    return lamp;
}
Wear Settled(const Wear& before, const Wear& after, const dyno::Parts& parts, double km, uint32_t seed) {
    Wear out = after;
    const Wear was{0, 0, 0, 0, std::min(before.coils, after.coils), std::min(before.injectors, after.injectors)}; // the pits may have mended them
    const auto step = [&](double v, double from, uint32_t salt) { return std::max(from, std::min(1.0, std::floor(v * kLevels + Uniform(seed, salt)) / kLevels)); };
    out.coils = std::min(step(after.coils, was.coils, 1), was.coils >= 1 ? 1 : (kLevels - 1) / kLevels), out.injectors = step(after.injectors, was.injectors, 2);
    if (!parts.diesel && Uniform(seed, 3) < was.coils * was.coils * km / 150) out.coils = 1;
    return out;
}
Wear Settled(const Wear& before, const Wear& after, const RoadEnd& end, uint32_t seed) {
    Wear out = Settled(before, after, {.diesel = true}, 0, seed);
    constexpr double kAlive = (kLevels - 1) / kLevels;
    out.coils = end.coil ? 1 : std::min(out.coils, kAlive), out.injectors = end.injectors ? 1 : std::min(out.injectors, kAlive), out.drops = end.injectors && end.drops;
    out.code = end.code || Dead(out), out.cleared = false;
    return out;
}
double MixtureOff(const Wear& w, const dyno::Parts& parts) {
    const double bad = std::clamp((w.injectors - .3) / .7, 0.0, 1.0);
    return bad * (w.drops && w.injectors >= 1 ? 1 : parts.diesel ? -4 : 2.4); // air that has not burnt reads lean
}
double ExhaustHotter(const Wear& w) { return w.drops ? 0 : 90 * std::clamp((w.injectors - .3) / .7, 0.0, 1.0); }
int Surge(const Wear& w, const dyno::Parts& parts) { return !parts.Turbo() || w.turbo < kSurges ? 0 : int(std::lround(12 + 38 * std::min(1.0, (w.turbo - kSurges) / (.95 - kSurges)))); }
int LimpRevs(int limit, bool diesel) {
    if (!limit) limit = diesel ? 45 : 60;
    return std::min(limit, diesel ? std::clamp(limit * 60 / 100, 25, 30) : std::max(35, limit * 55 / 100));
}
double ClutchHold(const Wear& w) { return 1 - .5 * std::pow(w.clutch, 1.6); }
int TurboLag100(const Wear& w, const dyno::Parts& parts) { return parts.turboStage ? int(std::lround(8 * TurboTired(w))) : 0; }

void Apply(sim::CarParams& p, const Wear& w, const dyno::Parts& parts, const dyno::Map& map) {
    if (w.engine <= 0 && w.turbo <= 0 && w.clutch <= 0 && w.coils < 1 && w.injectors <= 0) return;
    const bool limp = LimpMode(w, parts);
    if (limp) {
        p.reserved1B2[0] = uint8_t(LimpRevs(p.revLimitRpm100, parts.diesel)), p.reserved1B2[1] = sim::kLimpMark;
    }
    for (int i = 0; i < p.torquePointCount && i < 16; i++) p.torque[i] = uint16_t(std::max(1L, std::lround(p.torque[i] * PowerLeft(w, parts, map, p.torqueRpm100[i] * 100.0))));
    if (const int share = limp ? 0 : int(std::lround(TurboBoost(w) * 0x1000)); parts.Turbo() && share < 0x1000)
        p.reserved15E[5] = uint8_t(share), p.reserved15E[6] = uint8_t(share >> 8), p.reserved15E[7] = sim::kBoostMark;
    p.turboSpoolRpm100 = uint8_t(std::min(250, p.turboSpoolRpm100 + TurboLag100(w, parts)));
    if (p.reserved15E[4] == sim::kClutchMark) { // dyno::ApplyClutch's figure
        const int holds = int((p.reserved15E[2] | p.reserved15E[3] << 8) * ClutchHold(w));
        p.reserved15E[2] = uint8_t(holds), p.reserved15E[3] = uint8_t(holds >> 8);
    }
}

double& Part(Wear& w, int kind) { return kind == kService ? w.oil : kind == kService + 1 ? w.clutch : kind == kService + 2 ? w.turbo : kind == kService + 4 ? w.coils : kind == kService + 5 ? w.injectors : w.engine; }

int ServicePrice(int kind, uint32_t carPrice, const dyno::Parts& parts, const Wear& wear, int partPrice) {
    const double car = std::clamp(double(carPrice), 8000.0, 300000.0);
    Wear w = wear;
    const auto round = [](double v) { return int(std::lround(v / 50) * 50); };
    const auto below = [&](int v) { return partPrice > 0 ? std::min(v, std::max(50, int(partPrice * .8 / 50) * 50)) : v; };
    switch (kind - kService) {
    case 0: return round(std::clamp(car * .003, 150.0, 900.0));
    // Always below a new part of the same stage (part_prices.py).
    case 1: return below(prices::ForCar(400 + 200 * parts.clutchStage, carPrice));
    case 2: return below(round(prices::Factor(carPrice) * (900 + 400 * parts.turboStage) * (.4 + .6 * Part(w, kind))));
    default: return round((1200 + car * .05 + (parts.forged ? 2500 : 0)) * (.3 + .7 * Part(w, kind)));
    }
}

int RebuildPrice(int kind, uint32_t carPrice, const dyno::Parts& parts, const Wear& wear, int partPrice) {
    Wear w = wear;
    const double used = Part(w, kind);
    if (kind == kService || kind == kService + 4 || used <= kRebuilt + .035 || /* the save rounds it: injectors come back as .067 */ (used > 1 - kBeyond && kind != kService + 3)) return 0;
    const double whole = kind == kService + 5 ? prices::ForCar(200, carPrice) : ServicePrice(kind, carPrice, parts, wear, partPrice) * (kind == kService + 3 ? .7 : .5);
    return std::max(50, int(std::lround(whole / 50)) * 50);
}
int NewPrice(int kind, uint32_t carPrice, const dyno::Parts& parts, int partPrice) {
    if (kind == kService + 4) return prices::ForCar(parts.plugs >= 2 ? 200 : 100, carPrice);
    if (kind == kService + 5) return prices::ForCar(450 + 250 * parts.fuel, carPrice);
    const Wear dead{1, 1, 1, 1};
    return ServicePrice(kind, carPrice, parts, dead, partPrice) * (kind == kService + 3 ? 2 : 1);
}

void FreshPart(CarConfig& config, int kind) {
    Wear w = Of(config);
    if (kind >= 3 && kind <= 5) w.clutch = 0;
    else if (kind >= 0x2E && kind <= 0x31) w.turbo = 0;
    else if (kind == 9) w.engine = 0, w.oil = 0; // a rebuilt engine
    else return;
    Put(config, w);
}

} // namespace gt2::wear

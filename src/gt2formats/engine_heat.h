#pragma once
// The coolant of the race's gauge: a reading only, the engine's power does not depend on it.
//
// A car on a circuit starts warm and settles over about ten minutes, not within a straight: the water and the block hold a
// lot of heat, so only the average load of a lap counts. Stock engines stay at the thermostat; boost, antilag, knock and a
// wrong mixture bring more heat than the radiator takes away, an intercooler keeps some of it out.
//
// The Aggressive one of a car's maps (dyno::Mode) is only for two minutes of hard driving, the same in every car: the manifold
// soaks heat, after 90 s the warning comes, after 120 s the engine and the turbo wear by it for as long as they are driven on like
// that. Lifting for a bend is part of hard driving; another map or an easy foot gives the seconds back, one for one.
#include <algorithm>
#include <cmath>

#include "gt2formats/backyard_mods.h"
#include "gt2formats/dyno_tune.h"
#include "gt2formats/engine_extras.h"

namespace gt2 {

struct EngineHeat {
    static constexpr double kStart = 82, kMost = 124, kSeconds = 240; // the time to get 63 % of the way
    static constexpr double kHotCoolant = 106, kHotManifold = 955, kLongKnock = 20; // degrees, degrees, seconds: the warning
    static constexpr double kGrace = 30;      // seconds from the warning to the first harm
    static constexpr double kHarm = 1 / 3600.; // of an engine's or a turbo's life in a second of it
    static constexpr double kPushWarning = 90, kPushHarm = 120, kPushMost = 150, kBend = 6; // seconds, on Aggressive
    double coolant = kStart, manifold = 640;
    double pushed = 0, lifted = kBend; // seconds of hard driving on Aggressive, and since the throttle was last open
    double knocking = 0, warned = 0; // seconds
    double harm = 0;                 // seconds of real overheating, all the race

    struct Now {
        double load = 0, revs = 0, kmh = 0; // throttle and revs 0..1
        double boost = 0, afr = 14.7;       // bar; the gauge's mixture
        bool knock = false;
        double exhaust = 0;                 // the model's, of the engine at full load
        bool mapped = false;                // by the ECU's tables: `exhaust` is that of this load
    };
    static double Hard(const dyno::Map* map) { return map ? dyno::Hardness(*map) : 0; } // 0..1
    bool Overheated() const { return coolant > kHotCoolant || manifold > kHotManifold || knocking > kLongKnock; }
    bool Danger() const { return Overheated() || pushed >= kPushWarning; }
    bool Rested() const { return coolant < 100 && manifold < 880 && knocking < 1 && pushed < 10; }

    // Where the temperature would end if the engine ran like this forever.
    static double Target(const Now& n, const dyno::Parts* parts, const dyno::Map* map) {
        double t = 84 + 13 * n.load * n.revs + 4 * std::clamp(1 - n.kmh / 64, 0.0, 1.0); // little air at low speed
        if (!parts || !map) return t;
        static constexpr double kBoostHeat[] = {11, 6, 4, 7}; // per bar, by Parts::intercooler: none, front mount, race core, as sold
        t += (parts->original ? 6 : kBoostHeat[std::clamp(parts->intercooler, 0, 3)]) * std::max(0.0, n.boost) * n.load;
        t -= extras::Cooling(*parts, n.boost) * n.load * n.revs; // the uprated pump moves more water the harder it runs
        t += 26 * (dyno::RaceHeat(*map) - 1) + (n.knock ? 14 : 0);
        if (parts->backyard & backyard::Bit(backyard::kSwitch)) t -= 5; // the fan never stops
        t += 42 * Hard(map) * n.load * n.revs;
        if (n.load > .8) t += 7 * (parts->diesel ? std::clamp((17 - n.afr) / 1.4, 0.0, 1.5) : std::clamp(n.afr - 12.8, 0.0, 1.5));
        return std::min(t, kMost + 12 * Hard(map));
    }
    void Step(double seconds, const Now& n, const dyno::Parts* parts, const dyno::Map* map) {
        const double target = Target(n, parts, map);
        coolant += (target - coolant) * (1 - std::exp(-seconds / (target < coolant && coolant > 100 ? kSeconds / 2 : target > coolant ? kSeconds * (1 - .15 * Hard(map)) : kSeconds)));
        const double gas = n.mapped && n.load > .15 && n.load <= .8 && n.exhaust > 0 ? std::max(700.0, n.exhaust) + 180 * Hard(map) * n.load : n.load > .8 && n.exhaust > 0 ? n.exhaust + 180 * Hard(map) : 700 + (map && parts && n.load < .1 && n.revs > .35 ? 7 * dyno::Overrun(*map) : 0); // fuel that burns in the exhaust
        manifold += (gas - manifold) * (1 - std::exp(-seconds / 130));
        knocking = std::clamp(knocking + (n.knock ? seconds : -seconds / 4), 0.0, kLongKnock + 5); // the throttle is lifted for every bend
        warned = Overheated() ? warned + seconds : 0;
        lifted = Hard(map) > 0 && n.load > .5 ? 0 : std::min(kBend, lifted + seconds);
        const bool pushing = Hard(map) > 0 && lifted < kBend;
        pushed = std::clamp(pushed + (pushing ? seconds : -seconds), 0.0, kPushMost);
        if (warned > kGrace || (pushing && pushed > kPushHarm)) harm += seconds;
    }
};

} // namespace gt2

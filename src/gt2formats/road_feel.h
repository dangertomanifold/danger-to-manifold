#pragma once
// What a worn or badly fitted part does to the drive, told to the player the moment he can feel it: what happens, and what to do about it. Each once a race, one at a time.
// Without the race around it: race_view.cpp fills Now in, once a step (1/30 s).
#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

#include "gt2formats/chassis_wear.h"

namespace gt2::feel {

struct Say { const char *title, *text; };
// On the test drive of an advert the car only shows what is wrong with it; which part it is costs a look.
inline constexpr const char* kAsk = "The scanner or the mechanic finds out why";

struct Now {
    double speed = 0, throttle = 0, brake = 0, revs = 0; // m/s, the pedals 0..1, of the red line
    std::array<double, 4> slip{}, load{};                // slip ratio; the weight on each wheel, any unit
    std::array<bool, 4> skids{}; // sideways
    double coolant = 0, manifold = 0, knocking = 0, pushed = 0; // EngineHeat
    bool hotCoolant = false, hotManifold = false, longKnock = false, longPush = false;
    bool lowOil = false;     // wear::FaultsOf has the engine
    bool boost = false;      // it makes some
};

class Road {
public:
    enum What : int { kFrontTyres, kRearTyres, kOldTyres, kPadsThin, kDiscsWarped, kDiffOpen, kHops, kBlows, kLeaks, kNoGlow, kOil, kLoosePower, kLooseBrakes, kCoolant, kManifold, kKnock, kPush, kWhats };

    // `quiet`: another board is up. Gives what is felt now and has not been said yet.
    std::optional<Say> Step(const Now& n, const chassis::Wear& w, const chassis::Kit& kit, bool quiet, bool testDrive) {
        const auto s = chassis::SymptomsOf(w, kit);
        const bool full = n.throttle > .85 && n.speed > 14;
        if (n.throttle > .4 && warm_ < 450) warm_++;
        double shifted = 0, all = 0;
        for (size_t i = 0; i < 4; i++) shifted += std::abs(n.load[i] - load_[i]), all += n.load[i];
        load_ = n.load;
        hops_ = std::clamp(hops_ + (n.speed > 12 && known_ && all > 0 && shifted > all * .25 ? 3 : -1), 0, 60), known_ = true;
        const auto spins = [&](size_t a) { return std::abs(n.slip[a] - n.slip[a + 1]) > .06; }; // one wheel of the axle runs away
        const bool wheel = n.throttle > .5 && n.speed > 4 && ((kit.drive != 1 && spins(2)) || (kit.drive != 0 && spins(0)));
        const bool front = n.speed > 8 && (n.skids[0] || n.skids[1]), rear = n.speed > 8 && (n.skids[2] || n.skids[3]);
        const bool stops = n.brake > .4 && n.speed > 9;
        hold(kFrontTyres, w.front >= chassis::kBald && front, 4), hold(kRearTyres, w.rear >= chassis::kBald && rear, 4);
        hold(kOldTyres, w.old && std::max(w.front, w.rear) < chassis::kBald && (front || rear), 4);
        hold(kPadsThin, w.pads >= chassis::kThinPads && stops, 6), hold(kDiscsWarped, w.discs >= chassis::kWarped && n.brake > .3 && n.speed > 8, 5);
        hold(kDiffOpen, s.lock >= 25 && wheel, 4), hold(kHops, s.dampers >= 40 && hops_ >= 6, 1);
        hold(kBlows, kit.Has(chassis::kExhaust) && w.more[chassis::kExhaust] >= chassis::kTired && full, 60);
        hold(kLeaks, s.leak >= 12 && n.boost && full && n.revs > .5, 45);
        hold(kNoGlow, s.cold >= 8 && n.throttle > .4 && warm_ < 300, 20);
        hold(kOil, n.lowOil && n.revs > .8, 45);
        hold(kLoosePower, kit.odd.power > 0 && full, 90), hold(kLooseBrakes, kit.odd.brakes > 0 && stops, 6);
        hold(kCoolant, n.hotCoolant, 15), hold(kManifold, n.hotManifold, 15), hold(kKnock, n.longKnock, 1), hold(kPush, n.longPush, 1);
        rest_ = std::max(0, rest_ - 1);
        if (quiet) { rest_ = std::max(rest_, kRest); return {}; }
        // What breaks the engine does not wait for its turn.
        for (int i : {kCoolant, kManifold, kKnock, kPush, kOil})
            if (ready(i)) return tell(i, kit.diesel, testDrive);
        if (rest_) return {};
        for (int i = 0; i < kCoolant; i++)
            if (ready(i)) return tell(i, kit.diesel, testDrive);
        return {};
    }
    bool Told(int what) const { return told_ >> what & 1; }

    static Say Words(int what, bool diesel, bool testDrive) {
        static constexpr struct { Say own; const char* symptom; } kWords[kWhats] = {
            {{"IT PUSHES WIDE     Worn front tyres", "Turn in slower. The Workshop fits a new set"}, "IT PUSHES WIDE     Little grip at the front"},
            {{"THE TAIL SLIDES     Worn rear tyres", "Easy on the throttle. The Workshop fits a new set"}, "THE TAIL SLIDES     Little grip at the back"},
            {{"IT SLIDES EARLY     Expired tyres", "The rubber is hard. The Workshop fits a new set"}, "IT SLIDES EARLY     Little grip"},
            {{"LONG STOPS     Worn brake pads", "Brake earlier. The Workshop fits new ones"}, "LONG STOPS     The brakes are weak"},
            {{"BRAKES JUDDER     Warped discs", "Brake gently. The Workshop turns or replaces them"}, "BRAKES JUDDER     It shakes when it stops"},
            {{"ONE WHEEL SPINS     Worn differential", "Less throttle out of the bend. The Workshop mends it"}, "ONE WHEEL SPINS     The power goes up in smoke"},
            {{"THE CAR HOPS     Worn dampers", "Keep off the kerbs. The Workshop fits new ones"}, "THE CAR HOPS     It floats over the bumps"},
            {{"DOWN ON POWER     Leaking exhaust", "It blows at the joints. The Workshop mends it"}, "DOWN ON POWER     It blows somewhere below"},
            {{"CHECK ENGINE     Boost leak, intercooler", "Some of the boost gets lost. The Workshop mends it"}, "DOWN ON POWER     Air hisses under the bonnet"},
            {{"WEAK WHEN COLD     Dead glow plugs", "It gets better as it warms up. The Workshop fits new ones"}, "WEAK WHEN COLD     It runs rough"},
            {{"STOP ENGINE     Low oil pressure", "Worn bearings. Keep the revs down, then rebuild it"}, "STOP ENGINE     Low oil pressure"},
            {{"DOWN ON POWER     A backyard job", "Badly fitted. Put it right in Backyard Mods"}, "DOWN ON POWER     Somebody has been at it"},
            {{"WEAK BRAKES     A backyard job", "Brake earlier. Put it right in Backyard Mods"}, "WEAK BRAKES     Somebody has been at them"},
            {{"ENGINE HOT     The coolant is over the limit", "Lift off for a while, or it wears the engine"}, "ENGINE HOT     The coolant is over the limit"},
            {{"EXHAUST TOO HOT     The manifold glows", "Lift off for a while, or it wears the engine"}, "EXHAUST TOO HOT     The manifold glows"},
            {{"KNOCK     It has gone on for too long", "Lift off. Less ignition or boost on the dyno"}, "KNOCK     It has gone on for too long"},
            {{"ENGINE HOT     Too long on a hard map", "Lift off or choose the Normal map, or it wears"}, "ENGINE HOT     Too long on a hard map"},
        };
        const auto& k = kWords[what];
        if (testDrive) return {k.symptom, what >= kCoolant ? k.own.text : kAsk};
        if (what == kLeaks && diesel) return {k.own.title, "Boost gets lost, so it smokes black. The Workshop mends it"};
        return k.own;
    }

private:
    static constexpr int kRest = 240; // steps after any other board: 8 s
    void hold(int what, bool now, int steps) { held_[size_t(what)] = now ? std::min(held_[size_t(what)] + 1, 1000) : 0, due_ |= unsigned(held_[size_t(what)] >= steps) << what; if (!now && what >= kCoolant) due_ &= ~(1u << what); }
    bool ready(int what) const { return due_ >> what & 1 && !Told(what); } // felt a moment ago is soon enough for a part that stays worn
    Say tell(int what, bool diesel, bool testDrive) { return told_ |= 1u << what, rest_ = kRest, Words(what, diesel, testDrive); }
    std::array<int, kWhats> held_{};
    std::array<double, 4> load_{};
    unsigned due_ = 0, told_ = 0;
    int warm_ = 0, hops_ = 0, rest_ = kRest;
    bool known_ = false;
};

} // namespace gt2::feel

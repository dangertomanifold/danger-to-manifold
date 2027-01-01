#pragma once
// Tyres, brakes and the other parts beside the engine that wear for good. What a car has on belongs to its history (career::history::ChassisOf), one state for each kind of tyre
// and for each set of brakes, so what lies in the garage keeps its tread. Races wear them by distance; a race with tyre wear of its own still does that on top.
// The lives and the losses are estimates: about 25 races for a set of road tyres.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace gt2::chassis {

// The others: only what the shops sell for the car (Kit::has) wears.
enum More : int { kGearbox, kDiff, kShaft, kDampers, kExhaust, kCooler, kPump, kPlugs, kMore };
struct Wear { // 0 = new, 1 = worn out
    double front = 0, rear = 0; // the tread
    double pads = 0, discs = 0;
    bool old = false;           // part worn, years past its date: hard rubber
    std::array<double, kMore> more{};
    bool operator==(const Wear&) const = default;
};
struct Kit { // what the car has on
    int tyres = 0;      // the sheet's stage: 0 road, 1 sports, 2..5 slicks from hard to super soft, 6 simulation, 7 dirt
    bool sportsBrakes = false;
    int drive = 0;      // the wheels that pull: 0 rear, 1 front, 2 all
    double power = 150; // PS
    uint32_t has = 0;   // 1 << More
    bool diesel = false;
    struct Odd { int power = 0, shake = 0, brakes = 0; } odd; // from the backyard, on the road only: badly fitted (backyard_events.h)
    bool Has(int part) const { return has >> part & 1; }
};
constexpr int kTyres = 0x90, kPads = 0x91, kDiscs = 0x92, kFirstMore = 0x93; // in the Workshop's numbering, the others from kFirstMore on
constexpr double kBald = .8, kThinPads = .75, kWarped = .7; // from here on the player is told
constexpr double kMoneyShift = 1, kReverse = .5; // of the gearbox, for a downshift far over the rev limit and for reverse on the move (tools/gt2game/gear_guard.h)
constexpr double kTired = .7; // the same for the others

constexpr const char* MoreName(int part, bool diesel) {
    constexpr const char* kNames[] = {"Gearbox", "Differential", "Driveshaft", "Dampers", "Exhaust", "Intercooler", "Fuel pump", "Spark plugs"};
    return part == kPlugs && diesel ? "Glow plugs" : kNames[part];
}
constexpr double kMoreLife[kMore] = {1100, 1200, 1300, 650, 850, 900, 750, 280}; // km

inline double TyreLife(int stage) { // km
    static constexpr double kLife[] = {420, 320, 260, 200, 150, 100, 420, 300};
    return kLife[std::clamp(stage, 0, 7)];
}
// `tyreKm` = since the crew last changed them, in a race with pit stops; `slide` = how much harder than a race it was on the driven tyres.
inline Wear After(Wear w, const Kit& kit, double km, double tyreKm, bool changed = false, double slide = 1) {
    const double hard = std::clamp(std::pow(std::max(kit.power, 1.0) / 200, .4), .75, 1.6);
    if (changed) w.front = w.rear = 0, w.old = false;
    const double each = tyreKm / TyreLife(kit.tyres) * hard * (w.old ? 1.3 : 1);
    w.front += each * (kit.drive == 1 ? 1.25 * slide : kit.drive == 2 ? 1.05 * slide : .9), w.rear += each * (kit.drive == 0 ? 1.15 * slide : kit.drive == 2 ? 1.0 * slide : .7);
    w.discs += km / (kit.sportsBrakes ? 1300 : 1000) * hard * (w.pads > .95 ? 5 : 1); // iron on iron
    w.pads += km / (kit.sportsBrakes ? 420 : 360) * hard;
    for (int i = 0; i < kMore; i++)
        if (kit.Has(i)) w.more[size_t(i)] = std::clamp(w.more[size_t(i)] + km / (kMoreLife[i] * (i == kPlugs && kit.diesel ? 2.5 : 1)) * (i == kDampers || i == kExhaust ? 1 : hard) * (i == kGearbox || i == kDiff || i == kShaft ? std::sqrt(slide) : 1), 0.0, 1.0);
    for (double* v : {&w.front, &w.rear, &w.pads, &w.discs}) *v = std::clamp(*v, 0.0, 1.0);
    return w;
}
// Per cent of the grip gone: hardly any until the tread is, then quickly more.
inline int GripLoss(double worn, bool old) { return int(std::lround(4 * std::min(worn / .7, 1.0) + 16 * std::pow(std::clamp((worn - .7) / .3, 0.0, 1.0), 1.4) + (old ? 9 : 0))); }
// Per cent of the brakes gone while they are cold. They have a third to spare over the grip of road tyres, so less than that is hardly felt.
inline int BrakeLoss(const Wear& w) { return int(std::lround(10 * std::min(w.pads / .7, 1.0) + 45 * std::pow(std::clamp((w.pads - .7) / .3, 0.0, 1.0), 1.3) + 6 * std::clamp((w.discs - .5) / .5, 0.0, 1.0))); }
inline int Judder(const Wear& w) { return w.discs < kWarped - .1 ? 0 : int(std::lround(6 + 22 * (w.discs - kWarped + .1) / (1.1 - kWarped))); } // warped discs, per cent up and down
inline int FadeAt(const Wear& w, const Kit& kit) { return int((kit.sportsBrakes ? 170 : 125) - 65 * w.pads); } // degrees over the air

// What the others do to the drive, in per cent; 0 = nothing yet.
struct Symptoms {
    int dampers = 0; // of the damping gone: it hops and floats
    int lock = 0;    // of the lock of the differential gone
    int drag = 0;    // of the power gone: friction and a leaking exhaust
    int grind = 0;   // of the shifts grind and take longer
    int shake = 0;   // the driveshaft at high speed
    int leak = 0;    // of the boost gone
    int pump = 0;    // of the torque gone at the red line at full throttle
    int plugs = 0;   // of the time without a spark at full throttle
    int cold = 0;    // of the torque gone for the first seconds: no glow
    int miss = 0;    // of the shifts do not go in at all
    bool operator==(const Symptoms&) const = default;
};
inline Symptoms SymptomsOf(const Wear& w, const Kit& kit) {
    const auto bad = [&](int part, double from, double most) { return kit.Has(part) ? int(std::lround(most * std::pow(std::clamp((w.more[size_t(part)] - from) / (1 - from), 0.0, 1.0), 1.3))) : 0; };
    Symptoms s;
    s.dampers = bad(kDampers, .2, 88), s.lock = bad(kDiff, .4, 90), s.grind = bad(kGearbox, .5, 60), s.miss = bad(kGearbox, .78, 30), s.shake = bad(kShaft, .5, 100);
    if (const double ruin = kit.Has(kGearbox) ? std::clamp((w.more[kGearbox] - .9) / .1, 0.0, 1.0) : 0; ruin > 0) s.grind += int(std::lround(35 * ruin)), s.miss += int(std::lround(45 * ruin)); // a wrecked one hardly takes a gear
    s.drag = bad(kGearbox, .5, 3) + bad(kDiff, .5, 3) + bad(kShaft, .5, 4) + bad(kExhaust, .4, 9);
    s.leak = bad(kCooler, .4, 60), s.pump = bad(kPump, .4, 55), s.plugs = kit.diesel ? 0 : bad(kPlugs, .5, 22), s.cold = kit.diesel ? bad(kPlugs, .5, 45) : 0;
    s.drag += kit.odd.power, s.shake = std::max(s.shake, kit.odd.shake);
    return s;
}

// The worn driveshaft as the player gets it, 0..1 of CarBody::shake: the pad and the picture take the same number, so they come and go together.
inline double ShakeLevel(int shake) { return std::clamp(std::abs(shake) / 22.0, 0.0, 1.0); }
inline int ShakeMotor(int shake) { return std::abs(shake) < 2 ? 0 : int(std::lround(80 + 140 * ShakeLevel(shake))); }

struct Note { int kind; std::string title, text, cure; };
inline std::vector<Note> NotesOf(const Wear& w, bool diesel = false) {
    std::vector<Note> out;
    if (const double worst = std::max(w.front, w.rear); worst >= kBald) {
        const std::string which = std::min(w.front, w.rear) >= kBald ? "Tyres" : w.front > w.rear ? "Front tyres" : "Rear tyres";
        out.push_back({kTyres, which + (worst >= .97 ? " bald" : " worn"), w.front > w.rear + .1 ? "Less grip at the front: it pushes wide." : w.rear > w.front + .1 ? "Less grip at the back: the tail steps out." : "Less grip in every corner.", "The Workshop fits a new set."});
    } else if (w.old) out.push_back({kTyres, "Expired tyres", "The rubber is as old as the car. It slides early.", "The Workshop fits a new set."});
    if (w.pads >= kThinPads) out.push_back({kPads, w.pads >= .97 ? "Brake pads gone" : "Brake pads worn", w.pads >= .97 ? "Iron on iron: it hardly stops, and the discs go too." : "Longer stops, and they fade sooner.", "The Workshop fits new ones."});
    if (w.discs >= kWarped) out.push_back({kDiscs, "Brake discs warped", "The brakes judder and bite unevenly.", "The Workshop turns or replaces them."});
    static constexpr const char* kTexts[kMore] = {"It grinds into gear, so the shifts take longer. A bad one may not go in at all.", "The inside wheel spins out of corners.", "It vibrates at high speed.", "The car hops and floats over bumps.", "It blows at the joints. Some power is gone.",
        "Boost leaks out on the way to the engine.", "It runs out of fuel at the top of the revs.", "Misfires under load."};
    static constexpr const char* kTitles[kMore] = {"Gearbox worn", "Differential worn", "Driveshaft worn", "Dampers worn", "Exhaust leaks", "Boost leak, intercooler", "Fuel pump weak", "Spark plugs worn"};
    std::vector<Note> others;
    for (int i = 0; i < kMore; i++)
        if (w.more[size_t(i)] >= kTired) others.push_back({kFirstMore + i, i == kPlugs && diesel ? "Glow plugs dead" : kTitles[i], i == kPlugs && diesel ? "No glow: a rough, weak start until it is warm." : i == kCooler && diesel ? "Boost leaks out, so it smokes black." : kTexts[i], "The Workshop mends it."});
    std::ranges::stable_sort(others, [&](const Note& a, const Note& b) { return w.more[size_t(a.kind - kFirstMore)] > w.more[size_t(b.kind - kFirstMore)]; });
    out.insert(out.end(), others.begin(), others.end());
    return out;
}
constexpr bool CheckEngine(int kind) { return kind == kFirstMore + kPlugs || kind == kFirstMore + kPump || kind == kFirstMore + kCooler; } // the ECU sees these

} // namespace gt2::chassis

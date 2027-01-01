#include "game/career/racing_licence.h"

#include <algorithm>
#include <cmath>

#include "game/career/career_state.h"
#include "game/career/results.h"

namespace gt2::career::racing_licence {
namespace {
constexpr Grade kGrade[kGrades] = {
    {"B", "Standard B", "Learn the car", 5}, {"A", "Standard A", "Learn what drives it", 4}, {"IC", "International C", "Old school", 3},
    {"IB", "International B", "Loose and low on fuel", 2}, {"IA", "International A", "Big power", 1}, {"S", "Super Licence", "No mistakes", 0},
};
constexpr Limits kLimits[kGrades][kTests] = {
#include "racing_licence_times.inc"
};
constexpr Test T(int grade, int number, const char* name, const char* track, const char* course, const char* car, const char* kind, unsigned rules, const char* chip, const char* what) {
    const Limits& l = kLimits[grade][number];
    return {grade, number, name, track, course, car, kind, rules, chip, what, l.times, l.splits, l.amount};
}
constexpr Test kTest[] = {
    T(0, 0, "First Lap", "mini", "Autumn Ring Mini", "t2vzn", "Small FWD", kStayOn, "Stay on track", "All four wheels off the road and the lap is over."),
    T(0, 1, "Do It Yourself", "testline", "High Speed Ring", "gvlun", "Small FWD", kManual, "Manual gearbox", "You change the gears. Nobody does it for you."),
    T(0, 2, "Zero Contact", "shortway", "Clubman Stage Route 5", "fp1rn", "Small FWD", kNoContact, "No contact", "Touch a wall and the lap is over."),
    T(0, 3, "Easy on the Tyres", "parma", "Midfield", "vch2n", "V8, RWD", kNoSpin, "Save the tyres", "Every wheelspin eats the tyres. Use them up and it is over."),
    T(0, 4, "B Exam", "test_in2", "Deep Forest", "hcvrn", "Hot hatch", kStayOn | kNoContact | kManual, "Clean + manual", "On the road, off the walls, gears by hand."),
    T(1, 0, "Front Pulls", "short", "Grand Valley East", "hiarn", "FWD", kStayOn, "Stay on track", "Too fast in and it runs wide. Slow in, then pull."),
    T(1, 1, "Rear Pushes", "autumn", "Autumn Ring", "ns14n", "RWD", kNoTurn, "No spin", "The rear wants to lead. If the car turns round, it is over."),
    T(1, 2, "Engine Behind You", "mountain", "Trial Mountain", "t2m2n", "Mid engine", kNoTurn, "No spin", "Lift in a bend and it turns round. Then the lap is over."),
    T(1, 3, "All Four", "sprint2", "Red Rock Valley", "sipan", "4WD", kNoContact, "No contact", "Grip on every wheel. The walls do not care."),
    T(1, 4, "A Exam", "tahiti_t", "Tahiti Road", "n2skn", "RWD", kStayOn | kNoContact | kManual, "Clean + manual", "On the road, off the walls, gears by hand."),
    T(2, 0, "No ABS", "laguna", "Laguna Seca", "ns13n", "1980s RWD", kNoAbs, "No locked wheels", "Brake too hard and a wheel locks. Hold it and it is over."),
    T(2, 1, "Part Worn", "roma_short", "Rome Short", "ia45n", "Hot hatch", kWorn | kStayOn, "Worn tyres", "The tyres are nearly done. Stay on the road with them."),
    T(2, 2, "Lights On", "highway", "Special Stage Route 5", "iag4n", "Coupe", kNight | kNoContact, "Night, no contact", "It is dark and the walls are close. Zero contact."),
    T(2, 3, "Stuck in Third", "grindel", "Grindelwald", "ttron", "Light RWD", kThird, "3rd gear only", "The lever stays in third. Keep the revs up in the bends."),
    T(2, 4, "IC Exam", "mountain", "Trial Mountain", "n231n", "1980s RWD", kStayOn | kNoContact | kNoAbs, "Clean, no ABS", "On the road, off the walls, no wheel locked."),
    T(3, 0, "Gravel Lap", "no_name_dirt", "Smokey Mountain North", "mlnon", "4WD", kStayOn, "Stay on track", "The bank is the edge of the road. Do not lean on it."),
    T(3, 1, "Tail Out", "tahiti_d_new", "Tahiti Dirt Route 3", "a222n", "RWD", kNoContact, "No contact", "It will slide. Let it, but touch nothing."),
    T(3, 2, "Drift Lap", "autumn", "Autumn Ring", "n-18n", "RWD turbo", kDrift, "Score the points", "Long, fast slides score. A spin or the grass loses the slide."),
    T(3, 3, "Running on Fumes", "short", "Grand Valley East", "gbc8n", "Coupe", kFuel, "Fuel for one lap", "Not enough for full throttle all the way. Lift early, roll in."),
    T(3, 4, "IB Exam", "nn_dirt_2", "Smokey Mountain South", "sipxr", "Rally car", kStayOn | kNoContact | kManual, "Clean + manual", "Off the banks, gears by hand."),
    T(4, 0, "Launch", "s_speed", "Super Speedway", "n24vn", "4WD turbo", kLaunch, "Launch control", "Hold the throttle before the green light. Then let it go."),
    T(4, 1, "Keep It Cool", "sprint2", "Red Rock Valley", "t2ssn", "Big turbo", kCool, "Do not overheat", "Full power is heat. Change up early, lift where it is free."),
    T(4, 2, "Same Again", "testline", "High Speed Ring", "czr1n", "RWD", kPair, "2 laps within 0.5 s", "The second lap like the first. The first sector is free."),
    T(4, 3, "Traffic", "seattle", "Seattle", "hnasn", "Sports car", kTraffic | kNoContact, "Pass 5, no contact", "Five cars ahead, one lap. Pass them all, touch nobody."),
    T(4, 4, "IA Exam", "laguna", "Laguna Seca", "dvpgn", "Supercar", kStayOn | kNoContact | kManual, "Clean + manual", "On the road, off the walls, gears by hand."),
    T(5, 0, "City Walls", "roma", "Rome", "h2cnr", "Race car", kNoContact, "No contact", "A race car between houses. Zero contact."),
    T(5, 1, "Lost in the Maze", "tahiti_test7", "Tahiti Maze", "m2w6r", "Rally car", kStayOn, "Stay on track", "The bank is the edge of the road. Do not lean on it."),
    T(5, 2, "Flat Out", "new_parmaS", "Apricot Hill", "d-pgr", "Race car", kStayOn | kNoContact, "Clean", "700 horsepower. On the road, off the walls."),
    T(5, 3, "Night Shift", "highway", "Special Stage Route 5", "a-a7r", "Race car", kNight | kNoContact, "Night, no contact", "It is dark and the walls come fast. Zero contact."),
    T(5, 4, "Super Exam", "circuit", "Grand Valley Speedway", "t2g8r", "Race car", kStayOn | kNoContact | kManual, "Clean + manual", "Everything you have learnt. One lap."),
};
#include "racing_licence_laps.inc"
constexpr RuleName kRuleNames[] = {
    {kStayOn, "Stay on track", Judge::Why::kOff}, {kTraffic, "Pass all five", Judge::Why::kBehind}, {kNoContact, "No contact", Judge::Why::kContact},
    {kNoSpin, "Save the tyres", Judge::Why::kSpin}, {kNoTurn, "No spin", Judge::Why::kTurned}, {kNoAbs, "No locked wheels", Judge::Why::kLocked},
    {kWorn, "Worn tyres", Judge::Why::kNone}, {kNight, "Night", Judge::Why::kNone}, {kThird, "3rd gear only", Judge::Why::kNone}, {kDrift, "Score the points", Judge::Why::kNone},
    {kFuel, "Fuel for one lap", Judge::Why::kDry}, {kLaunch, "Launch control", Judge::Why::kLaunch}, {kCool, "Do not overheat", Judge::Why::kHot},
    {kPair, "2 laps within 0.5 s", Judge::Why::kApart}, {kManual, "Manual gearbox", Judge::Why::kNone},
};
// Kept in two bytes of the classic test's record which the original leaves at zero: the medal of lap n in record n, its best time
// in the first bytes of n and n + 5 and in the other byte of n + 5.
constexpr uint8_t kSeal = 0xA0;
LicenceTestRecord* Records(CareerState& s, int grade) { return s.licences[GradeOf(grade).licence]; }
void Write(CareerState& s, int grade, int number, const Mark& m) {
    LicenceTestRecord *a = Records(s, grade) + number, *b = a + kTests;
    a->byte3 = uint8_t(kSeal | (m.clean ? 4 : 0) | (m.medal & 3));
    a->byte0 = uint8_t(m.best), b->byte0 = uint8_t(m.best >> 8), b->byte3 = uint8_t(m.best >> 16);
}
void Award(CareerState& s, int grade, int least = 1) { // the licence itself: the original's tests count as passed, what they had is never lowered
    for (int i = 0; i < int(kLicenceTests); i++)
        if (auto& passed = Records(s, grade)[i].passed; int8_t(passed) < least) passed = uint8_t(least);
}
bool All(const CareerState& s, int grade, int medal) {
    for (int i = 0; i < kTests; i++) if (MarkOf(s, grade, i).medal < medal) return false;
    return true;
}
} // namespace

const char* const kRivalCars[kRivals] = {"hcvrn", "fp36n", "nq14n", "amivn", "ia45n"};
std::span<const RuleName> RuleNames() { return kRuleNames; }
const Grade& GradeOf(int grade) { return kGrade[std::clamp(grade, 0, kGrades - 1)]; }
std::span<const GoldLap> GoldLaps() { return kGoldLaps; }
const GoldLap* GoldLapOf(const Test& t) {
    for (const GoldLap& lap : kGoldLaps) if (lap.grade == t.grade && lap.number == t.number) return &lap;
    return nullptr;
}
std::span<const Test> Tests() { return kTest; }
const Test* TestOf(int grade, int number) {
    for (const Test& t : kTest) if (t.grade == grade && t.number == number) return &t;
    return nullptr;
}

Mark MarkOf(const CareerState& s, int grade, int number) {
    const LicenceTestRecord *a = s.licences[GradeOf(grade).licence] + number, *b = a + kTests;
    if ((a->byte3 & 0xF8) != kSeal) return {};
    return {a->byte3 & 3, (a->byte3 & 4) != 0, a->byte0 | b->byte0 << 8 | b->byte3 << 16};
}
int MedalFor(const Test& t, int ms) {
    if (t.Points()) return ms <= 0 ? 0 : ms >= t.times[0] ? 3 : ms >= t.times[1] ? 2 : ms >= t.times[2] ? 1 : 0;
    return ms <= 0 ? 0 : ms <= t.times[0] ? 3 : ms <= t.times[1] ? 2 : ms <= t.times[2] ? 1 : 0;
}

Kept Keep(CareerState& s, const Test& t, int ms, bool clean) {
    const Mark before = MarkOf(s, t.grade, t.number);
    Kept k;
    k.medal = MedalFor(t, ms), k.better = k.medal > before.medal, k.quicker = before.best == 0 || (t.Points() ? ms > before.best : ms < before.best);
    Write(s, t.grade, t.number, {std::max(k.medal, before.medal), clean || before.clean, k.quicker ? std::min(ms, 0xFFFFFF) : before.best});
    if (All(s, t.grade, 1) && !Held(s, t.grade)) Award(s, t.grade), k.won = true;
    return k;
}
void AllGold(CareerState& s) {
    for (const Test& t : kTest) {
        const Mark m = MarkOf(s, t.grade, t.number);
        Write(s, t.grade, t.number, {3, m.clean, m.best});
    }
}
bool Held(const CareerState& s, int grade) { return LicenceHeld(s, GradeOf(grade).licence); }
bool PrizeDue(const CareerState& s, int grade) { return All(s, grade, 3) && !LicenceAllGold(s, GradeOf(grade).licence); }
void PrizeGiven(CareerState& s, int grade) { Award(s, grade, 4); }
bool Open(const CareerState& s, int grade) { return grade == 0 || Held(s, grade - 1); }

void Judge::Step(const Sample& at, double dt) {
    if (state_ != State::kRunning) return;
    if (at.off || at.wall || at.rival) clean_ = false;
    // Two steps in a row: a wheel over a kerb's edge at one moment is not the grass.
    off_ = at.off ? off_ + 1 : 0;
    if ((rules_ & kStayOn) && off_ >= 2) return Over(Why::kOff);
    lean_ = at.wall ? lean_ + dt : std::max(0.0, lean_ - dt / 4);
    if ((rules_ & kNoContact) && (at.wall || at.rival)) return Over(Why::kContact);
    if (loose_ && (rules_ & kStayOn) && lean_ > kLeanLimit) return Over(Why::kOff);
    lost_ = at.off ? lost_ + dt : 0;
    if (lost_ > kLostLimit) return Over(Why::kLost); // no short cuts on any test
    if ((rules_ & kNoTurn) && at.angle > kTurnAngle && at.kmh > kTurnFrom) return Over(Why::kTurned);
    if (rules_ & kNoAbs) {
        locked_ = at.locked && at.kmh > kLockFrom ? locked_ + dt : std::max(0.0, locked_ - dt / 2);
        if (locked_ > kLockLimit) return Over(Why::kLocked);
    }
    if (rules_ & kFuel) {
        fuel_ = std::max(0.0, fuel_ - at.litres);
        if (fuel_ <= 0 && at.kmh < 8) return Over(Why::kDry); // until it stands it may still roll over the line
    }
    if (rules_ & kCool) {
        heat_ += (kCold + amount_ * at.power - heat_) * (1 - std::exp(-dt / kHeatSeconds));
        if (heat_ >= kHottest) return Over(Why::kHot);
    }
    rolling_ = rolling_ || at.kmh >= kSpinFrom;      // the start itself is free
    if (rolling_ && (rules_ & kNoSpin)) { // what is gone stays gone
        if (at.spin > kSpinRatio) spin_ += dt;
        if (spin_ > kSpinLimit) return Over(Why::kSpin);
    }
}

const char* Verdict(Judge::Why why) {
    switch (why) {
    case Judge::Why::kOff: return "OFF THE TRACK";
    case Judge::Why::kContact: return "CONTACT";
    case Judge::Why::kSpin: return "TYRES USED UP";
    case Judge::Why::kLost: return "OFF THE TRACK TOO LONG";
    case Judge::Why::kTurned: return "SPUN ROUND";
    case Judge::Why::kLocked: return "WHEELS LOCKED";
    case Judge::Why::kDry: return "OUT OF FUEL";
    case Judge::Why::kLaunch: return "NO LAUNCH";
    case Judge::Why::kHot: return "OVERHEATED";
    case Judge::Why::kApart: return "LAPS TOO FAR APART";
    case Judge::Why::kBehind: return "NOT ALL PASSED";
    default: return "";
    }
}

std::string Comment(const Test& t, Judge::Why why, int medal, bool clean, std::span<const int> sectors, int tries) {
    const auto pick = [&](std::initializer_list<const char*> lines) { return std::string(lines.begin()[size_t(tries) % lines.size()]); };
    switch (why) {
    case Judge::Why::kOff: return pick({"The grass is not part of the lesson.", "Brake earlier. The road will still be there.", "All four wheels. That is a hobby, not a line."});
    case Judge::Why::kContact:
        if (t.rules & kTraffic) return pick({"Passing means going around.", "Leave a metre. Paint is expensive.", "They were there first. Use the other side."});
        return pick({"The wall was there yesterday, too.", "Leave a metre. Paint is expensive.", "You looked at the wall. Look at the exit."});
    case Judge::Why::kSpin: return pick({"Smoke is not speed.", "Half the pedal, twice the grip.", "Wait until the wheel is straight."});
    case Judge::Why::kLost: return "That was a different race.";
    case Judge::Why::kTurned: return pick({"The scenery is behind you now. So is the lap.", "Feed the throttle in. Do not drop it.", "Lift gently, or not at all."});
    case Judge::Why::kLocked: return pick({"A locked wheel does not steer.", "Squeeze, then ease off as it slows.", "Brake earlier and softer. It is a pedal, not a switch."});
    case Judge::Why::kDry: return pick({"The needle was right.", "Lift before the bend and let it roll.", "Change up early. Revs drink."});
    case Judge::Why::kLaunch: return pick({"Throttle down before the green light, not after.", "The lights are a countdown, not a surprise."});
    case Judge::Why::kHot: return pick({"That smell was the lesson.", "One gear higher, a few degrees cooler.", "Lift early. The turbo needs a breath, too."});
    case Judge::Why::kApart: return pick({"Two different drivers, it seems.", "The first lap sets the pace. Set one you can repeat."});
    case Judge::Why::kBehind: return pick({"You left one for later.", "Brake later than they do. Not much later."});
    default: break;
    }
    if (t.Points() && medal < 3) return medal == 0 ? "One long slide beats three short ones." : "Link the bends. The longer it slides, the more it counts.";
    if (medal == 3) return clean ? pick({"Nothing to add. Next.", "That is how it is done."}) : pick({"Quick, but not tidy.", "Gold. The kerbs send their regards."});
    if (t.grade == 0 && t.number == 1 && medal == 0) return "Change up before the limiter, not on it.";
    if (!sectors.empty()) {
        const auto worst = std::ranges::max_element(sectors);
        if (*worst > 0) return (t.Laps() > 1 ? "Lap " : "Sector ") + std::to_string(worst - sectors.begin() + 1) + (medal == 0 ? ". Start there." : ". That is where the gold went.");
    }
    return medal == 0 ? "Clean enough. Now quicker." : "Close. Once more.";
}
} // namespace gt2::career::racing_licence

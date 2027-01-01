#include "game/career/racing_licence.h"

#include <algorithm>

#include "game/career/career_state.h"
#include "game/career/results.h"

namespace gt2::career::racing_licence {
namespace {
constexpr Grade kGrade[kGrades] = {
    {"B", "Standard B", "Learn the car", 5}, {"A", "Standard A", "Learn what drives it", 4}, {"IC", "International C", "Old school", 3},
    {"IB", "International B", "Loose and low on fuel", 2}, {"IA", "International A", "Big power", 1}, {"S", "Super Licence", "No mistakes", 0},
};
// Gold is two per cent quicker than the game's own driver from a standing start, silver one slower, bronze seven (tests/racing_licence_checks.cpp).
constexpr Test kTest[] = {
    {0, 0, "First Lap", "mini", "Autumn Ring Mini", "t2vzn", "Small FWD", kStayOn, "Stay on track", "All four wheels off the road and the lap is over.", {51600, 53200, 56400}, {17360, 31430, 42080}},
    {0, 1, "Do It Yourself", "testline", "High Speed Ring", "gvlun", "Small FWD", kManual, "Manual gearbox", "You change the gears. Nobody does it for you.", {90000, 92700, 98000}, {30810, 47290, 67970}},
    {0, 2, "Touch Nothing", "shortway", "Clubman Stage Route 5", "fp1rn", "Small FWD", kNoContact, "No contact", "Touch a wall and the lap is over.", {75000, 77300, 82000}, {26200, 41600, 57810}},
    {0, 3, "Easy on the Tyres", "parma", "Midfield", "an16n", "Light RWD", kNoSpin, "No wheelspin", "Spin the wheels for too long and the lap is over.", {101000, 104000, 110000}, {32200, 51160, 77890}},
    {0, 4, "B Exam", "test_in2", "Deep Forest", "hcvrn", "Hot hatch", kStayOn | kNoContact | kManual, "Clean + manual", "On the road, off the walls, gears by hand.", {98700, 101700, 107500}, {31100, 55510, 81530}},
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
void Award(CareerState& s, int grade) { // the licence itself: the classic tests count as passed, their medals are left alone
    for (int i = 0; i < int(kLicenceTests); i++)
        if (auto& passed = Records(s, grade)[i].passed; passed == 0) passed = 1;
}
} // namespace

const Grade& GradeOf(int grade) { return kGrade[std::clamp(grade, 0, kGrades - 1)]; }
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
int MedalFor(const Test& t, int ms) { return ms <= 0 ? 0 : ms <= t.times[0] ? 3 : ms <= t.times[1] ? 2 : ms <= t.times[2] ? 1 : 0; }

Kept Keep(CareerState& s, const Test& t, int ms, bool clean) {
    const Mark before = MarkOf(s, t.grade, t.number);
    Kept k;
    k.medal = MedalFor(t, ms), k.better = k.medal > before.medal, k.quicker = before.best == 0 || ms < before.best;
    Write(s, t.grade, t.number, {std::max(k.medal, before.medal), clean || before.clean, k.quicker ? std::min(ms, 0xFFFFFF) : before.best});
    bool all = true;
    for (int i = 0; i < kTests; i++) all = all && MarkOf(s, t.grade, i).medal > 0;
    if (all && !Held(s, t.grade)) Award(s, t.grade), k.won = true;
    return k;
}
void AllGold(CareerState& s) {
    for (const Test& t : kTest) {
        const Mark m = MarkOf(s, t.grade, t.number);
        Write(s, t.grade, t.number, {3, m.clean, m.best});
    }
}
bool Held(const CareerState& s, int grade) { return LicenceHeld(s, GradeOf(grade).licence); }
bool Open(const CareerState& s, int grade) { return grade == 0 || Held(s, grade - 1); }

void Judge::Step(const Sample& at, double dt) {
    if (state_ != State::kRunning) return;
    if (at.off || at.wall) clean_ = false;
    // Two steps in a row: a wheel over a kerb's edge at one moment is not the grass.
    off_ = at.off ? off_ + 1 : 0;
    if ((rules_ & kStayOn) && off_ >= 2) return Over(Why::kOff);
    if ((rules_ & kNoContact) && at.wall) return Over(Why::kContact);
    lost_ = at.off ? lost_ + dt : 0;
    if (lost_ > kLostLimit) return Over(Why::kLost); // no short cuts on any test
    rolling_ = rolling_ || at.kmh >= kSpinFrom;      // the start itself is free
    if (rolling_ && (rules_ & kNoSpin)) {
        spin_ = at.spin > kSpinRatio ? spin_ + dt : std::max(0.0, spin_ - dt);
        if (spin_ > kSpinLimit) return Over(Why::kSpin);
    }
}

const char* Verdict(Judge::Why why) {
    switch (why) {
    case Judge::Why::kOff: return "OFF THE TRACK";
    case Judge::Why::kContact: return "CONTACT";
    case Judge::Why::kSpin: return "TOO MUCH WHEELSPIN";
    case Judge::Why::kLost: return "OFF THE TRACK TOO LONG";
    default: return "";
    }
}

std::string Comment(const Test& t, Judge::Why why, int medal, bool clean, std::span<const int> sectors, int tries) {
    const auto pick = [&](std::initializer_list<const char*> lines) { return std::string(lines.begin()[size_t(tries) % lines.size()]); };
    switch (why) {
    case Judge::Why::kOff: return pick({"The grass is not part of the lesson.", "Brake earlier. The road will still be there.", "All four wheels. That is a hobby, not a line."});
    case Judge::Why::kContact: return pick({"The wall was there yesterday, too.", "Leave a metre. Paint is expensive.", "You looked at the wall. Look at the exit."});
    case Judge::Why::kSpin: return pick({"Smoke is not speed.", "Half the pedal, twice the grip.", "Wait until the wheel is straight."});
    case Judge::Why::kLost: return "That was a different race.";
    default: break;
    }
    if (medal == 3) return clean ? pick({"Nothing to add. Next.", "That is how it is done."}) : pick({"Quick, but not tidy.", "Gold. The kerbs send their regards."});
    if (t.grade == 0 && t.number == 1 && medal == 0) return "Change up before the limiter, not on it.";
    if (!sectors.empty()) {
        const auto worst = std::ranges::max_element(sectors);
        if (*worst > 0) return "Sector " + std::to_string(worst - sectors.begin() + 1) + (medal == 0 ? ". Start there." : ". That is where the gold went.");
    }
    return medal == 0 ? "Clean enough. Now quicker." : "Close. Once more.";
}
} // namespace gt2::career::racing_licence

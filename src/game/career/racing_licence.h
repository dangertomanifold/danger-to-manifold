#pragma once
// The Racing Licence: six grades of five laps, each lap under a rule of its own. They stand in the place of
// the original's sixty tests; a licence earned in those counts, and so does a prize car. The medal times stand in racing_licence_times.inc.
#include <array>
#include <cstdint>
#include <span>
#include <string>

namespace gt2::career {
struct CareerState;
namespace racing_licence {

enum Rule : unsigned {
    kStayOn = 1, kNoContact = 2, kManual = 4, kNoSpin = 8, // wheelspin eats the tyres, and they have to last the lap
    kNoTurn = 16,    // the car may not go round
    kNoAbs = 32,     // ... and a wheel may not stay locked
    kWorn = 64,      // worn tyres
    kNight = 128,    // the lamps are on
    kThird = 256,    // the gearbox stays in third
    kDrift = 512,    // points instead of a time
    kFuel = 1024,    // Limits::amount litres
    kLaunch = 2048,  // away with the launch control
    kCool = 4096,    // Limits::amount degrees over the start at full power
    kPair = 8192,    // two laps, half a second apart at most
    kTraffic = 16384 // five cars to pass
};
struct Limits {                   // racing_licence_times.inc
    std::array<int, 3> times;     // ms, or points: gold, silver, bronze
    std::array<int, 3> splits;    // ms: the gold lap at the sector lines, 0 = no line; of a pair the first lap
    double amount = 0;            // of what the rule counts
};
struct Test {
    int grade, number;            // 0 B, 1 A, 2 IC, 3 IB, 4 IA, 5 S; 0 .. 4
    const char* name;
    const char* track;            // the course's name on the disc
    const char* course;
    const char* car;              // of the catalogue, as it leaves the factory
    const char* kind;             // ... in two words
    unsigned rules;
    const char* chip;             // the rule on the list
    const char* what;             // ... and as the instructor puts it
    std::array<int, 3> times, splits; // Limits
    double amount;
    bool Points() const { return (rules & kDrift) != 0; }
    int Laps() const { return rules & kPair ? 2 : 1; }
};
inline constexpr int kGrades = 6, kTests = 5;
struct Grade { const char* mark; const char* name; const char* theme; int licence; }; // licence: the career's number, 5 B .. 0 S
const Grade& GradeOf(int grade);
std::span<const Test> Tests();
const Test* TestOf(int grade, int number); // null: not ready yet

// A lap that earns the gold, to watch before one's own: the pads of it (gt2formats/replay.h ReplayStream), driven in the test's own car by tests/gold_lap.cpp.
// It is raced again from them, so whatever changes how that car drives asks for new ones; tests/racing_licence_checks.cpp drives them all.
struct GoldLap { int grade, number, ms, hold; std::span<const uint8_t> pads; }; // hold: the fields before the green light it was driven with
std::span<const GoldLap> GoldLaps();
const GoldLap* GoldLapOf(const Test& t); // null: none yet

struct Mark { int medal = 0; bool clean = false; int best = 0; }; // medal 0 none, 1 bronze, 2 silver, 3 gold; best: ms or points, 0 = no lap yet
Mark MarkOf(const CareerState& s, int grade, int number);
struct Kept { int medal = 0; bool better = false, quicker = false, won = false; }; // better: than the medal before; won: it completed the grade
int MedalFor(const Test& t, int result); // ms, or points
Kept Keep(CareerState& s, const Test& t, int result, bool clean);
void AllGold(CareerState& s); // the cheat
bool Open(const CareerState& s, int grade); // the grade before is held
bool Held(const CareerState& s, int grade);
bool PrizeDue(const CareerState& s, int grade); // five golds, and the grade's prize car not given yet
void PrizeGiven(CareerState& s, int grade);

// One lap and its rules. Step after every step of the race; dt in seconds.
class Judge {
public:
    enum class State { kRunning, kDone, kOver };
    enum class Why { kNone, kOff, kContact, kSpin, kLost, kTurned, kLocked, kDry, kLaunch, kHot, kApart, kBehind };
    struct Sample {
        double kmh = 0;
        bool off = false, wall = false; // all four wheels off the road; against a wall
        double spin = 0;                // of a driven wheel, 1 = at the tyre's best
        double angle = 0;               // degrees between where the car points and where it goes
        bool locked = false, rival = false; // a wheel stands still; against another car
        double litres = 0;              // burnt in this step
        double power = 0;               // throttle x revs, 0..1
    };
    explicit Judge(unsigned rules, double amount = 0) : rules_(rules), amount_(amount), fuel_(amount) {}
    void Loose() { loose_ = true; }   // a dirt course: its banks are the edge of the road
    void Step(const Sample& at, double dt);
    void Finish(int result) { if (state_ == State::kRunning) state_ = State::kDone, time_ = result; }
    void Fail(Why why) { if (state_ == State::kRunning) Over(why); }
    State Now() const { return state_; }
    Why Reason() const { return why_; }
    bool Clean() const { return clean_; }
    int Time() const { return time_; }
    double Spin() const { return spin_ / kSpinLimit; }     // 1 = the lap is over
    double Locked() const { return locked_ / kLockLimit; } // the same
    double Fuel() const { return fuel_; }                  // litres left
    double Heat() const { return heat_; }                  // degrees
    static constexpr double kSpinLimit = 4 /* s of the whole lap */, kLostLimit = 4, kSpinRatio = 1.2, kSpinFrom = 40;
    static constexpr double kTurnAngle = 60, kTurnFrom = 20, kLockLimit = .5, kLockFrom = 30, kLeanLimit = .3;
    static constexpr double kCold = 80, kHottest = 115, kHeatSeconds = 14; // the time to get 63 % of the way
private:
    void Over(Why why) { state_ = State::kOver, why_ = why; }
    unsigned rules_;
    bool loose_ = false;
    double amount_ = 0, fuel_ = 0, heat_ = kCold;
    State state_ = State::kRunning;
    Why why_ = Why::kNone;
    bool clean_ = true, rolling_ = false;
    int time_ = 0, off_ = 0;
    double spin_ = 0, lost_ = 0, locked_ = 0, lean_ = 0;
};
inline constexpr int kApartLimit = 500;                    // ms between the laps of a pair
inline constexpr int kRivals = 5;
extern const char* const kRivalCars[kRivals];              // of the traffic, the first on the grid first
struct RuleName { unsigned bit; const char* name; Judge::Why broken; };
std::span<const RuleName> RuleNames();
const char* Verdict(Judge::Why why);  // "OFF THE TRACK"
// What the instructor says. `sectors`: the difference to the gold lap in ms, `count` of them.
std::string Comment(const Test& t, Judge::Why why, int medal, bool clean, std::span<const int> sectors, int tries);
} // namespace racing_licence
} // namespace gt2::career

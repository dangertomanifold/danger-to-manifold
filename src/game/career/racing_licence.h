#pragma once
// The Racing Licence: six grades of five laps, each lap under a rule of its own. The original's sixty licence tests stay as
// "Classic Tests" and so does what was won in them. So far the first grade is ready; the others are the classic tests.
#include <array>
#include <cstdint>
#include <span>
#include <string>

namespace gt2::career {
struct CareerState;
namespace racing_licence {

enum Rule : unsigned { kStayOn = 1, kNoContact = 2, kManual = 4, kNoSpin = 8 };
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
    std::array<int, 3> times;     // ms: gold, silver, bronze
    std::array<int, 3> splits;    // ms: the gold lap at the sector lines, 0 = no line
};
inline constexpr int kGrades = 6, kTests = 5;
struct Grade { const char* mark; const char* name; const char* theme; int licence; }; // licence: the career's number, 5 B .. 0 S
const Grade& GradeOf(int grade);
std::span<const Test> Tests();
const Test* TestOf(int grade, int number); // null: not ready yet

struct Mark { int medal = 0; bool clean = false; int best = 0; }; // medal 0 none, 1 bronze, 2 silver, 3 gold; best: ms, 0 = no lap yet
Mark MarkOf(const CareerState& s, int grade, int number);
struct Kept { int medal = 0; bool better = false, quicker = false, won = false; }; // better: than the medal before; won: it completed the grade
int MedalFor(const Test& t, int ms);
Kept Keep(CareerState& s, const Test& t, int ms, bool clean);
void AllGold(CareerState& s); // the cheat
bool Open(const CareerState& s, int grade); // the grade before is held
bool Held(const CareerState& s, int grade);

// One lap and its rules. Step after every step of the race; dt in seconds.
class Judge {
public:
    enum class State { kRunning, kDone, kOver };
    enum class Why { kNone, kOff, kContact, kSpin, kLost };
    struct Sample {
        double kmh = 0;
        bool off = false, wall = false; // all four wheels off the road; against a wall
        double spin = 0;                // of a driven wheel, 1 = at the tyre's best
    };
    explicit Judge(unsigned rules) : rules_(rules) {}
    void Step(const Sample& at, double dt);
    void Finish(int ms) { if (state_ == State::kRunning) state_ = State::kDone, time_ = ms; }
    State Now() const { return state_; }
    Why Reason() const { return why_; }
    bool Clean() const { return clean_; }
    int Time() const { return time_; }
    double Spin() const { return spin_ / kSpinLimit; } // 1 = the lap is over
    static constexpr double kSpinLimit = .6, kLostLimit = 4, kSpinRatio = 1.6, kSpinFrom = 40;
private:
    void Over(Why why) { state_ = State::kOver, why_ = why; }
    unsigned rules_;
    State state_ = State::kRunning;
    Why why_ = Why::kNone;
    bool clean_ = true, rolling_ = false;
    int time_ = 0, off_ = 0;
    double spin_ = 0, lost_ = 0;
};
const char* Verdict(Judge::Why why);  // "OFF THE TRACK"
// What the instructor says. `sectors`: the difference to the gold lap in ms, `count` of them.
std::string Comment(const Test& t, Judge::Why why, int medal, bool clean, std::span<const int> sectors, int tries);
} // namespace racing_licence
} // namespace gt2::career

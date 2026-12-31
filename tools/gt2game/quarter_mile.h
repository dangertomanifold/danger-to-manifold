#pragma once
// The quarter mile (it took the machine test's place). Its perfect run is driven by the game itself: it is tried many times
// without a picture, with another launch and other gear changes each time, and the quickest plan is then driven for real. The
// player can drive as well, or let the B-Spec driver do it, who gets closer to the perfect run with every try.
// The physics are the race's own, nothing is helped.
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "game/sim/race_sim.h"
#include "gt2formats/replay.h"

namespace gt2game {
struct RaceData;
struct RaceOptions;
class GameWindow;
inline constexpr const char* kQuarterMileRace = "QUARTER MILE"; // what the map starts
inline constexpr const char* kQuarterMileEvent = "G400";         // the original event it is run on

namespace quarter {
inline constexpr double kMetres = 402.336;
inline constexpr std::array<double, 5> kMarks{18.288, 100.584, 201.168, 304.8, kMetres}; // 60 ft, 330 ft, 1/8 mile, 1000 ft, 1/4 mile

enum class Who { kPerfect, kYou, kDriver }; // at the wheel
const char* NameOf(Who who);                 // on the pages
std::string NoteOf(Who who);                 // in the car's history (Entry::text); a perfect run has none
Who WhoOf(const std::string& note);

// How a run is driven.
struct Plan {
    int launchRpm = 3000;                       // held until the green light
    double spin = 1;                            // the wheelspin the throttle allows, in slips of the most grip
    std::array<double, 8> shift{1, 1, 1, 1, 1, 1, 1, 1}; // up from gear 1.. at this share of the rev limit
};
struct Driven { // by a plan, and so many steps after the green light
    Plan plan;
    int reaction = 0;
};
// The perfect plan in the hands of a driver of this skill (0..1, bspec::Skill::total): the revs at the start are off, the
// wheels spin too much, the gears change early and the green light is seen late. At 1 nothing of it is left but the reaction.
Driven DriveLike(const Plan& perfect, double skill, uint32_t seed);

struct Run {
    Plan plan;
    bool finished = false;
    std::array<int32_t, 5> ms{};                // at kMarks, from the green light
    std::array<double, 5> kmh{};
    int32_t to100 = -1;                         // 0-100 km/h, ms; -1 = never reached
    struct Shift { int32_t ms; int gear, rpm; };
    std::vector<Shift> shifts;
    int gear = 0;                               // at the end
    double drift = 0;                           // the most it left its line, metres
    int32_t Time() const { return ms.back(); }
    double Speed() const { return kmh.back(); }
};

// Drives car 0 of a race by a plan and takes its times: Pad before every step, After when it is done.
class Pilot {
public:
    explicit Pilot(const Plan& plan, size_t car = 0) : car_(car) { run_.plan = plan; }
    gt2::LogicalPad Pad(const gt2::sim::RaceSim& race);
    void Watch(const gt2::sim::RaceSim& race);      // in Pad's place when someone else drives: the revs and gear changes are theirs
    void After(const gt2::sim::RaceSim& race);
    void Hold(bool on) { wait_ = on; }              // held on its own (RaceSim::HoldCars)
    const Run& Result() const { return run_; }
    double Covered() const { return at_ - start_; } // metres since the green light
private:
    size_t car_;
    Run run_;
    double start_ = 0, at_ = 0, startX_ = 0, startZ_ = 0, kmh_ = 0;
    uint32_t clock_ = 0; // the race's before the step
    int heading_ = 0, sinceShift_ = 100, gear_ = 0, rpm_ = 0;
    size_t mark_ = 0;
    bool held_ = true, wait_ = false, watched_ = false;
};

// The drag duel: car 0 is the player's, car 1 is driven by a plan, side by side (RaceData::lanes). The lights wait until the
// player holds the brake. The brake then holds the car while the engine revs, and letting it go starts the car: after the
// green light the time until then is the reaction, before it the light is red and the race is lost.
// The time test is the same without a car 1, and car 0 can be driven by a plan as well.
class Duel {
public:
    static constexpr int kSteps = 30; // a second
    enum class Light { kStage, kReady, kAmber1, kAmber2, kAmber3, kGreen };
    Duel(const Plan& rival, int reactionSteps, uint32_t seed, const std::array<uint16_t, 16>& pedals);
    explicit Duel(const std::array<uint16_t, 16>& pedals, uint32_t seed); // nobody in the other lane
    void Drive(Who who, const Driven& driven = {}); // who drives car 0, from the next Reset on; `driven` for all but the player
    void Reset();                             // the same rival once more, the lights take another time
    // Before a step: the player's pad (left alone while driving, idle behind the finish) and the rival's.
    gt2::sim::PadRecord Before(gt2::sim::RaceSim& race, gt2::LogicalPad& player);
    void After(gt2::sim::RaceSim& race);
    Who Driver() const { return who_; }
    bool Alone() const { return alone_; }
    Light Lights() const { return light_; }
    bool Red() const { return red_; }
    bool Away(int car) const { return away_[car]; }
    bool Finished() const { return cars_[0].Result().finished; }
    bool Settled() const { return Finished() && (alone_ || cars_[1].Result().finished); }
    int SinceGreen() const { return light_ == Light::kGreen ? int(step_ - green_) : -1; }
    int32_t Reaction(int car) const { return int32_t(std::lround((away_[car] ? at_[car] - green_ : 0) * 1000.0 / kSteps)); } // ms, < 0 = too early
    Run Result(int car) const;                // the times from the moment the car was let go
private:
    std::array<Pilot, 2> cars_;
    Plan plan_;
    Who who_ = Who::kYou;
    Driven driven_;
    bool alone_ = false;
    int reaction_, still_ = 0, wait_ = 0;
    uint32_t seed_;
    std::array<uint16_t, 16> pedals_;
    Light light_ = Light::kStage;
    bool red_ = false, open_ = false;
    std::array<bool, 2> away_{};
    std::array<int, 2> at_{};
    std::array<int32_t, 2> clock_{};
    int step_ = 0, tree_ = 0, green_ = 0;
};
struct DuelSlip {
    Who who = Who::kYou;                        // drove the first car
    std::string cars[2];
    Run runs[2];
    int32_t reaction[2]{};
    int power[2]{}, kg[2]{};
    bool red = false, estimated = false;        // the rival had not finished: its time is the one its plan makes
    int won = 0, lost = 0;                      // since the game was started
    int32_t Total(int car) const { return reaction[car] + runs[car].Time(); }
    bool Won() const { return !red && Total(0) <= Total(1); }
};
std::vector<uint32_t> DrawDuelSlip(const DuelSlip& slip);
std::vector<uint32_t> DrawTree(const Duel& duel); // kTreeW x kTreeH, for the race's display
inline constexpr int kTreeW = 260, kTreeH = 420;
// Who stands in the other lane: line 0 is nobody, the time test.
struct Rival {
    std::string car, level;
    int power = 0, kg = 0;
    int32_t ms = 0;                             // about, 0 = not known
};
struct Field {
    std::string own;                            // the player's car, and what its perfect run takes
    int32_t ownMs = 0;
    std::vector<Rival> rivals;
    std::string driver;                         // the B-Spec driver's skill in words
};
struct Choice { // of the page
    int rival = 0;                              // the line
    Who alone = Who::kPerfect, race = Who::kYou; // who drives: the time test, and against a rival
    Who& Drives() { return rival ? race : alone; }
    Who Drives() const { return rival ? race : alone; }
};
std::vector<uint32_t> DrawRivals(const Field& field, const Choice& choice);
inline constexpr int kRivalRows = 9;
bool ShowDuelSlip(GameWindow& window, const DuelSlip& slip); // true = the same two once more
enum class Asked { kStart, kBack, kOthers };
Asked ChooseRival(GameWindow& window, const Field& field, Choice& choice);

// `data` = a race of one car with a standing start.
Run Drive(const RaceData& data, const RaceOptions& options, const std::array<uint16_t, 16>& pedals, const Plan& plan);
// A few launches only, for a time to go by.
Run Quick(const RaceData& data, const RaceOptions& options, const std::array<uint16_t, 16>& pedals);
Run Best(const RaceData& data, const RaceOptions& options, const std::array<uint16_t, 16>& pedals);
// Where the race has to end for the quarter mile: the start's course distance and 402.336 m (sim::RaceShellOptions::mark).
int32_t FinishMark(const RaceData& data, const RaceOptions& options);

std::string Seconds(int32_t ms); // "14.213 s"

// The slip after a run (quarter_mile_page.cpp).
struct Slip {
    std::string car;
    Run run;
    Who who = Who::kPerfect;
    int32_t reaction = 0;                       // ms, < 0 = a red light: the time does not count
    int power = 0, kg = 0;                      // of the car as it ran, hp as shown
    struct Old { int32_t ms; double kmh; uint32_t day; int power; Who who = Who::kPerfect; };
    std::vector<Old> before;                    // its earlier runs by whoever drove, oldest first
    std::vector<std::string> trouble;           // what is wrong with the car
    struct Place { std::string car; int32_t ms; double kmh; int32_t to100; uint32_t day; int power; Who who = Who::kPerfect; };
    std::vector<Place> board;                   // the quickest runs of all cars, at most kBoard
    int place = -1;                             // this run's in the board
};
inline constexpr size_t kBoard = 100;
inline constexpr int kBoardRows = 12;           // seen at once
std::vector<uint32_t> DrawBoard(const Slip& slip, int first);
std::vector<uint32_t> DrawSlip(const Slip& slip); // 1280 x 720
bool ShowSlip(GameWindow& window, const Slip& slip); // true = run again
} // namespace quarter
} // namespace gt2game

#pragma once
// The Racing Licence's screens (game/career/racing_licence.h): the centre with the driver's card and the six grades, a grade's five
// tests, the page before a lap and the one after it. The lap itself runs in the race view under Lap's eyes.
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "drift_contest.h"
#include "event_card.h"
#include "game/career/racing_licence.h"

namespace gt2 { class DiscImage; class GtfsVolume; struct CarParamTables; }
namespace gt2::sim { class RaceSim; struct PadRecord; }
namespace gt2::career { struct CareerData; }

namespace gt2game {
struct MenuRaceContext;
struct RaceData;
inline constexpr const char* kRacingLicenceRace = "RACING LICENCE"; // what the map's sign starts, as a race
void RunRacingLicence(const gt2::DiscImage& disc, const gt2::GtfsVolume& vol, gt2::career::CareerState& s, const gt2::career::CareerData& data, MenuRaceContext& ctx);

namespace licence {
namespace rl = gt2::career::racing_licence;

// The race data of a lap: the course and the car as it left the factory, with what the rule changes about it.
void LoadLap(const gt2::DiscImage& disc, const gt2::GtfsVolume& vol, const gt2::CarParamTables& tables, const rl::Test& t, RaceData& rd);
inline size_t CarsOf(const rl::Test& t) { return t.rules & rl::kTraffic ? 1 + rl::kRivals : 1; }

// The car of the disc for a grade all in gold, once: into the garage. Its name; empty = not due, or the garage is full.
std::string WinPrizeCar(const gt2::GtfsVolume& vol, gt2::career::CareerState& s, const gt2::career::CareerData& data, int grade, uint32_t seed);

// The cheat: the grades' cars that are not in the garage, whatever was given before. `left`: there was no room for them.
struct PrizeCars { int added = 0, left = 0; };
PrizeCars MissingPrizeCars(const gt2::GtfsVolume& vol, gt2::career::CareerState& s, const gt2::career::CareerData& data, uint32_t seed);

// The judge of car 0's lap, and what the display says about it.
class Lap {
public:
    explicit Lap(const rl::Test& test, int32_t courseLength = 0 /* 16.16 m */, bool dirt = false);
    void Before(gt2::sim::RaceSim& race, gt2::sim::PadRecord& pad); // every step: keeps the car as the rule wants it
    void After(const gt2::sim::RaceSim& race);
    bool Over() const { return after_ > (judge.Now() == rl::Judge::State::kDone ? 45 : 60); } // the player has seen how it ended
    bool Night() const { return (test_->rules & rl::kNight) != 0; }
    bool Street() const { return test_->Points(); } // slides need the Street physics
    std::vector<uint32_t> Board() const;
    std::string BoardKey() const;
    std::vector<int> Splits() const { return splits_; } // ms from the start at the sector lines; of a pair the first lap
    int LapMs() const { return lapMs_; }
    int LapGap() const { return gap_; }                 // of a pair, ms
    rl::Judge judge;
    drift::Judge slides;
private:
    int Passed(const gt2::sim::RaceSim& race) const;
    const rl::Test* test_;
    std::vector<int> splits_;
    int ms_ = 0, after_ = 0, lines_ = 0, lap_ = 1, lapAt_ = 0, lapMs_ = 0, first_ = 0, gap_ = 0, passed_ = 0;
    int parts_[1]{}, line_[3]{};
    bool started_ = false, fitted_ = false, loose_ = false, dry_ = false;
    int32_t length_ = 0;
    double course_ = 0; // the share of the lap that is done
};

struct Centre {
    std::string driver, number, issued;
    int races = 0, wins = 0, money = 0;
    int grade = -1;                              // the highest held, -1 = none
    int medals[3]{}, clean = 0;                  // gold, silver, bronze of the new tests
    struct Row { int medals[rl::kTests]{}; bool held = false, open = false, ready = false;} rows[rl::kGrades];
    std::string next, nextInfo;
    int selected = 0;
};
struct Tests {
    int grade = 0, selected = 0, money = 0;
    bool held = false;
    rl::Mark marks[rl::kTests];
};
struct Before {
    const rl::Test* test = nullptr;
    EventCardInfo course;                        // its line
    std::string car;
    int power = 0, kg = 0, drive = 0;
    rl::Mark mark;
    bool manual = false;
    int Buttons() const { return rl::GoldLapOf(*test) ? 4 : 3; }
    int selected = 0;                            // 0 start, 1 gearbox, 2 the gold lap if there is one, the last one: exit
    std::string trouble;
};
struct After {
    const rl::Test* test = nullptr;
    rl::Judge::Why why = rl::Judge::Why::kNone;
    int ms = 0, best = 0, lapMs = 0;             // ms: the result, points on a drift lap
    rl::Kept kept;
    bool clean = false, hasNext = false, falling = false;
    std::vector<int> sectors, gaps;              // ms, the last one ends at the line; gaps to the gold lap
    std::string comment;
    std::string prize;                           // the car won with the fifth gold
    int selected = 0;                            // 0 again, 1 next, 2 exit
};
const char* MedalName(int medal);
uint32_t MedalColour(int medal);
std::vector<uint32_t> Draw(const Centre& page); // 1280 x 720
std::vector<uint32_t> Draw(const Tests& page);
std::vector<uint32_t> Draw(const Before& page);
std::vector<uint32_t> Draw(const After& page);
struct Sprite { int w = 0, h = 0; std::vector<uint32_t> px; }; // straight alpha
Sprite CardSprite(const Centre& page);   // the filled-in card alone
// The gold lap's sectors and the driven ones: what After shows. `splits` as Lap::Splits.
void SetSectors(After& page, const std::vector<int>& splits);
} // namespace licence
} // namespace gt2game

#pragma once
// The Racing Licence's screens (game/career/racing_licence.h): the centre with the driver's card and the six grades, a grade's five
// tests, the page before a lap and the one after it. The lap itself runs in the race view under Lap's eyes.
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "event_card.h"
#include "game/career/racing_licence.h"

namespace gt2 { class DiscImage; class GtfsVolume; }
namespace gt2::sim { class RaceSim; }
namespace gt2::career { struct CareerData; }

namespace gt2game {
struct MenuRaceContext;
inline constexpr const char* kRacingLicenceRace = "RACING LICENCE"; // what the map's sign starts, as a race
void RunRacingLicence(const gt2::DiscImage& disc, const gt2::GtfsVolume& vol, gt2::career::CareerState& s, const gt2::career::CareerData& data, MenuRaceContext& ctx);
bool TakeClassicTests(); // true once: the player asked for the original's sixty tests, whose pages are the menus'

namespace licence {
namespace rl = gt2::career::racing_licence;

// The judge of car 0's lap, and what the display says about it.
class Lap {
public:
    explicit Lap(const rl::Test& test) : judge(test.rules), test_(&test) {}
    void After(const gt2::sim::RaceSim& race);
    bool Over() const { return after_ > (judge.Now() == rl::Judge::State::kDone ? 45 : 60); } // the player has seen how it ended
    std::vector<uint32_t> Board() const;
    std::string BoardKey() const;
    std::vector<int> Splits() const { return splits_; } // ms from the start at the sector lines
    rl::Judge judge;
private:
    const rl::Test* test_;
    std::vector<int> splits_;
    int ms_ = 0, after_ = 0, lines_ = 0;
};

struct Centre {
    std::string driver, number, issued;
    int races = 0, wins = 0, money = 0;
    int grade = -1;                              // the highest held, -1 = none
    int medals[3]{}, clean = 0;                  // gold, silver, bronze of the new tests
    struct Row { int medals[rl::kTests]{}; bool held = false, open = false, ready = false; int classic = 0; } rows[rl::kGrades];
    std::string next, nextInfo;
    int selected = 0;                            // kGrades = the classic tests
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
    int selected = 0;                            // 0 start, 1 gearbox, 2 exit
    std::string trouble;
};
struct After {
    const rl::Test* test = nullptr;
    rl::Judge::Why why = rl::Judge::Why::kNone;
    int ms = 0, best = 0;
    rl::Kept kept;
    bool clean = false, hasNext = false;
    std::vector<int> sectors, gaps;              // ms, the last one ends at the line; gaps to the gold lap
    std::string comment;
    int selected = 0;                            // 0 again, 1 next, 2 exit
};
std::vector<uint32_t> Draw(const Centre& page); // 1280 x 720
std::vector<uint32_t> Draw(const Tests& page);
std::vector<uint32_t> Draw(const Before& page);
std::vector<uint32_t> Draw(const After& page);
// The gold lap's sectors and the driven ones: what After shows. `splits` as Lap::Splits.
void SetSectors(After& page, const std::vector<int>& splits);
} // namespace licence
} // namespace gt2game

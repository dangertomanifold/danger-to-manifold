#pragma once
// Draws our pages of the races to choose from (gt2formats/race_pages.h): each race with its course, laps, limits, prizes and the
// best place so far, and whether the current car may enter.
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "event_card.h"
#include "gt2formats/city_map.h"
#include "gt2formats/course_data.h"
#include "gt2formats/race_pages.h"

namespace gt2 {
class GtfsVolume;
class MenuPages;
struct MenuAssets;
struct MenuPage;
namespace menu { struct MenuData; }
} // namespace gt2
namespace gt2game {
struct RaceFacts {
    struct Leg { std::string course, file; int laps = 0; };
    std::vector<Leg> legs;            // one, or the races of a championship; file empty = a course drawn by lot
    int licence = -1;                 // needed: 5 B, 4 A, 3 IC, 2 IB, 1 IA, 0 S; -1 none
    int powerLimit = 0, bonus = 0;    // PS; money
    std::array<int, 6> prizes{};
    std::string cars, opponent;       // who may enter by the rules; the ghost's car
    std::string title, about;         // of a race of ours (game/career/special_events.h), empty = the disc's
};
struct RaceStanding {
    int place = 0;      // the best so far, 0 none
    int entry = 1;      // career::EntryCheck
    bool operator==(const RaceStanding&) const = default;
};
class RaceBoard {
public:
    RaceBoard(const gt2::GtfsVolume& vol, const gt2::MenuPages& pages, const gt2::MenuAssets& assets, const gt2::menu::MenuData& data);
    // The page's picture; drawn again when the page, the item under the arrow or a standing changes. Valid until the next call.
    // `gateOpen`: the way that asks for a licence is open.
    const gt2::city_map::Image& Picture(const gt2::MenuPage& page, int lit, const std::function<RaceStanding(const std::string&)>& standing, bool gateOpen = true);
    int Number() const { return 1000 + number_; } // another one for every picture (MenuFrame::cityMap)
    const RaceFacts& Facts(const std::string& event);

private:
    struct Part { int w = 0, h = 0; std::vector<uint32_t> px; };
    const EventCardInfo& Course(const std::string& file);
    const Part& Disc(uint32_t page); // the disc's page, 512 x 480
    void Base(const gt2::MenuPage& page, const std::map<std::string, RaceStanding>& standings);
    const gt2::GtfsVolume& vol_;
    const gt2::MenuPages& pages_;
    const gt2::MenuAssets& assets_;
    const gt2::menu::MenuData& data_;
    gt2::CourseInfoTable courses_;
    std::map<std::string, RaceFacts> facts_;
    std::map<std::string, EventCardInfo> shapes_;
    std::map<uint32_t, Part> disc_;
    std::map<std::string, RaceStanding> shown_;
    uint32_t page_ = 0xFFFFFFFF;
    int lit_ = -2, number_ = 0;
    std::vector<uint32_t> base_;
    gt2::city_map::Image image_;
};
} // namespace gt2game

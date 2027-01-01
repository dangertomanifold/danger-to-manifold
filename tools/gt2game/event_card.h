#pragma once
// Our page for a career race's menu before the start, instead of the disc's "SINGLE RACE" (view 0x8005D36C): the same rows, and
// beside them what the race is: the course and its shape, the laps, the car, who else drives, the prizes. GT2_OLD_RACE_MENU=1
// keeps the disc's.
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "gt2view/race_menu_views.h"

namespace gt2 { struct Track; }
namespace gt2game {
namespace page { struct Canvas; }
struct EventCardInfo {
    struct Entry {
        std::string name;
        int power = 0; // PS
        bool operator==(const Entry&) const = default;
    };
    std::string course;
    std::vector<std::array<float, 2>> line; // the course from above, metres: east, north
    bool ring = true;                       // it ends where it starts
    size_t mark = 0;                        // the point of `line` on the start line, or where SetCourse was told
    double lapKm = 0;
    int laps = 0, race = 0, races = 1;      // races > 1: a championship
    std::vector<Entry> field;               // the player's car first
    int mass = 0, drive = 0;                // the player's: kg, as gt2::sim::CarParams::driveType
    int powerLimit = 0;                     // PS, 0 = none
    std::array<int, 6> prizes{};
    std::string title, about;               // one of our own races: its name and what it is modelled on; "" = the disc's
    bool operator==(const EventCardInfo&) const = default;
};
// line, ring, mark, lapKm. The mark lies at the course distance `mark` (16.16 m; 0 = the line where the laps are counted). The
// course's first chunk is not there: on most courses it lies some hundred metres before or behind it.
void SetCourse(EventCardInfo& info, const gt2::Track& track, int64_t mark = 0);

// The course from above in a box, turned to fill it; `size` 1 as on the page before the race, less = thinner.
void DrawCourse(page::Canvas& c, const EventCardInfo& info, int x, int y, int w, int h, double size = 1);

struct EventCard {
    EventCardInfo info;
    std::array<bool, gt2::screens::kEventRows> rows{};
    int selected = 0;
    int rivals = -1;            // race_options.h cpuLevel; -1: nobody to choose for
    int dialog = 0, choice = 0; // as the view's: 1 "Exit?", 2 TRANSMISSION; the lit answer
    bool operator==(const EventCard&) const = default;
};
EventCard EventCardOf(const EventCardInfo& info, const gt2::screens::EventMenuView& view, int rivals = -1);
double EventCardFade(const gt2::screens::EventMenuView& view); // 0 .. 1: the menu opening and closing
std::vector<uint32_t> DrawEventCard(const EventCard& card);    // 1280 x 720
bool OldRaceMenu();
} // namespace gt2game

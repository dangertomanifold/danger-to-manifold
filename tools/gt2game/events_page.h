#pragma once
// The map's CIRCUITS: a free choice of the GT4 courses, or the drift contest, on a 1280 x 720 page without a window
// (events_screen.cpp runs them). Our races stand among the disc's (gt2formats/race_pages.h).
#include <cstdint>
#include <string>
#include <vector>

#include "game/career/garage.h"

namespace gt2game {
class EventsPage {
public:
    explicit EventsPage(const gt2::career::GarageBlock& garage, int selected = 0) : garage_(garage), selected_(selected == 1) {}
    bool Move(int by);
    int Selected() const { return selected_; }
    bool Drift() const { return selected_ == 1; }
    bool Accept(); // whether the chosen one may start now
    std::vector<uint32_t> Draw() const;

private:
    const gt2::career::GarageBlock& garage_;
    int selected_ = 0;
    std::vector<std::string> lines_; // why it may not
};
// What a race of ours has to say when it did not take place.
std::vector<uint32_t> DrawRaceTrouble(const std::string& title, const std::string& text);
} // namespace gt2game

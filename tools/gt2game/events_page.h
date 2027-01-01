#pragma once
// Our races on the GT4 courses on a 1280 x 720 page, without a window (events_screen.cpp runs them).
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "game/career/garage.h"
#include "game/career/special_events.h"

namespace gt2game {

class EventsPage {
public:
    using CarName = std::function<std::string(uint32_t car)>;
    using HasCourse = std::function<bool(const std::string& track)>;
    EventsPage(const gt2::career::GarageBlock& garage, CarName carName, HasCourse hasCourse, int selected = 0);

    bool Move(int by);
    int Selected() const { return selected_; }
    // Row 0 is the free choice of a course, row 1 the drift contest and row 2 the Banger Cup (all null), then the events.
    static constexpr int kFirstEvent = 3;
    bool Drift() const { return selected_ == 1; }
    bool Bangers() const { return selected_ == 2; }
    const gt2::career::SpecialEvent* Current() const { return selected_ < kFirstEvent ? nullptr : &gt2::career::SpecialEvents()[size_t(selected_ - kFirstEvent)]; }
    bool Accept(); // whether the chosen one may start now
    int OverLimit() const { return overLimit_; } // after a refusal: the limit in PS when only the power is too much, else 0
    void Show(std::vector<std::string> lines, bool bad) { lines_ = std::move(lines), bad_ = bad; }
    std::vector<uint32_t> Draw() const;

private:
    const gt2::career::GarageBlock& garage_;
    CarName carName_;
    HasCourse hasCourse_;
    int selected_ = 0;
    std::vector<std::string> lines_; // the last race, or a refusal
    bool bad_ = false;
    int overLimit_ = 0;
};

} // namespace gt2game

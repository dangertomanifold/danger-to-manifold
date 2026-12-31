#pragma once
// The car's history over the dyno: every run with its power, the races, and two runs in one graph. Without a window.
#include <functional>
#include <string>
#include <vector>

#include "dyno_page.h"
#include "game/career/car_history.h"

namespace gt2game {

std::vector<int> FittedParts(const gt2::CarParamTables& tables, uint32_t carId, const gt2::CarConfig& config); // the shops' numbering
gt2::career::history::Entry RunEntry(char kind, uint32_t day, const DynoRun& run, std::vector<int> parts, std::string text = {});

class DynoHistory {
public:
    using Entry = gt2::career::history::Entry;
    // `factory` = the car as it left the works; `partName` = the shops' name of a part.
    DynoHistory(std::string carName, Entry factory, std::vector<Entry> entries, std::function<std::string(int)> partName);

    bool Move(int by);       // the chosen entry
    bool MoveBefore(int by); // the run it is compared with
    int Selected() const { return selected_; }
    int Before() const { return before_; }
    int After() const { return after_; } // the chosen run, or the last one before a chosen race
    const std::vector<Entry>& Entries() const { return entries_; }
    std::string Title(size_t entry) const;
    std::vector<int> NewParts() const, Removed() const; // between the two runs

    std::vector<uint32_t> Draw(int money) const;

private:
    void Follow();
    std::string name_;
    std::vector<Entry> entries_; // [0] = the factory's
    std::function<std::string(int)> partName_;
    int selected_ = 0, before_ = 0, after_ = 0;
};

} // namespace gt2game

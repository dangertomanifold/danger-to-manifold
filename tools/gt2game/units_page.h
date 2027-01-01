#pragma once
// The units of the game behind My Home's sign: speed, power, torque, weight, boost, temperatures and the fuel consumption, each on its own. Only what is shown changes:
// the cars, the parts, the maps and the limits stay in the game's own units (gt2formats/units.h).
#include "gt2formats/units.h"
#include <array>
#include <cstdint>
#include <vector>

namespace gt2game {
struct UnitsChoice {
    bool kmh = true;
    gt2::PowerUnits power = gt2::PowerUnits::kHp; // never kAuto here
    bool lb = false;
    bool footPounds = false, psi = false, fahrenheit = false;
    int fuel = 1; // race_options.h consumptionUnit
    bool operator==(const UnitsChoice&) const = default;
};
class UnitsPage {
public:
    static constexpr int kRows = 7;
    explicit UnitsPage(UnitsChoice choice) : choice_(choice) {}
    void Move(int by) { row_ = (row_ + by + kRows) % kRows; }
    void Change(int by); // round the units of the row
    const UnitsChoice& Choice() const { return choice_; }
    int Row() const { return row_; }
    std::vector<uint32_t> Draw() const; // 1280 x 720
private:
    int Chosen(int row) const;
    UnitsChoice choice_;
    int row_ = 0;
};
} // namespace gt2game

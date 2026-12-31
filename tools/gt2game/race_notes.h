#pragma once
// After a career race: what it did to the car and to the player's driver. The original's result views have no place for it.
#include <cstdint>
#include <string>
#include <vector>

#include "gt2formats/car_wear.h"
#include "gt2formats/chassis_wear.h"

namespace gt2game {
class GameWindow;
std::vector<uint32_t> DrawRaceNotes(const std::string& car, const gt2::wear::Wear& before, const gt2::wear::Wear& after, const gt2::dyno::Parts& parts, double km, double clock, const std::vector<std::string>& notes, const gt2::chassis::Wear* chassisBefore = nullptr, const gt2::chassis::Wear* chassis = nullptr, const gt2::chassis::Kit* kit = nullptr); // 1280 x 720
void RunRaceNotes(GameWindow& window, const std::string& car, const gt2::wear::Wear& before, const gt2::wear::Wear& after, const gt2::dyno::Parts& parts, double km, double clock, const std::vector<std::string>& notes, const gt2::chassis::Wear* chassisBefore = nullptr, const gt2::chassis::Wear* chassis = nullptr, const gt2::chassis::Kit* kit = nullptr);
} // namespace gt2game

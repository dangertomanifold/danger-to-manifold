#pragma once
// The Banger Cup from the list of races to the car that is left of it (banger_page.h, game/career/banger_cup.h).
#include <cstdint>
#include <string>
#include <vector>

#include "events_screen.h"
#include "gt2formats/car_info.h"

namespace gt2game {
inline constexpr const char* kBangerRace = "BANGER CUP"; // what the menus start
// With the current car. Returns when the player leaves; what went wrong, if anything.
std::string RunBangerCup(GameWindow& window, const gt2::DiscImage& disc, const gt2::GtfsVolume& vol, const ArcadeModeOptions& options, const gt2::CarParamTables& tables, const gt2::CarInfoDirectory& cars,
                         gt2::career::CareerState& state, uint32_t seed);
} // namespace gt2game

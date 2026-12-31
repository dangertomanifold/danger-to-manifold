#pragma once
// The dyno over the GT-mode menus: a modal page (dyno_page.h) for the current garage car, with its history (dyno_history.h).
#include <functional>
#include <string>

#include "game/career/garage.h"
#include "game/career/career_state.h"

namespace gt2::audio { class RaceAudio; }
namespace gt2view { class MenuCarView; }
namespace gt2game {
class GameWindow;
// `carView` holds the current car with its wheels; it is drawn on the rollers in colour `paint`.
// `sound` has the car loaded and its device open, or is null: a silent dyno.
// `partName` = the shops' name of a part of this car.
void RunDyno(GameWindow& window, gt2::career::CareerState& state, const gt2::career::CareerData& data, gt2view::MenuCarView& carView, int paint, gt2::audio::RaceAudio* sound, const std::function<std::string(int)>& partName);
}

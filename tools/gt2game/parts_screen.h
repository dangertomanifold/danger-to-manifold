#pragma once
// The parts shop over the GT-mode menus: a modal page (parts_page.h) for the current garage car.
#include <functional>
#include <string>

#include "game/career/career_state.h"
#include "game/career/garage.h"
#include "gt2formats/gt_menu.h"

namespace gt2 { class GtfsVolume; }
namespace gt2game {
class GameWindow;
struct PartPicture;
struct GripFigures;
PartPicture LoadPartPicture(const gt2::GtfsVolume& vol, const std::string& name); // carparam/parts/<name>.png
struct PartsShopSound {
    std::function<void()> field;      // once per frame: the menu music goes on
    std::function<void(int)> effect;  // a menu::Sound
};
void RunPartsShop(GameWindow& window, gt2::career::CareerState& state, const gt2::career::CareerData& data, const gt2::MenuPages& names, const gt2::GtfsVolume& vol, int kind, const PartsShopSound& sound,
                  const std::function<GripFigures(const gt2::CarConfig&, bool)>& grip = {}); // grip: PartsShop::Grip
void RunAchievements(GameWindow& window, const gt2::career::CareerState& state, const PartsShopSound& sound); // achievements_page.h
void RunUnits(GameWindow& window, const PartsShopSound& sound); // units_page.h
void RunWorkshop(GameWindow& window, gt2::career::CareerState& state, const gt2::career::CareerData& data, int slot, const PartsShopSound& sound, bool scanner = false); // workshop_page.h
void RunBackyard(GameWindow& window, gt2::career::CareerState& state, const gt2::career::CareerData& data, int slot, const PartsShopSound& sound); // backyard_page.h
}

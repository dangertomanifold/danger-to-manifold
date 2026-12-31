#pragma once
// The used-car adverts over the GT-mode menus: a modal page (adverts_page.h) with the chosen car in 3D.
#include "gt2formats/gt_menu.h"
#include "game/career/adverts.h"
#include "parts_screen.h"

namespace gt2game {
inline constexpr const char* kTestDriveRace = "TEST DRIVE"; // the race hook's name for it (menu_mode.h), with the car in testDriveCar
inline const gt2::career::Advert* testDriveCar = nullptr;
using TestDrive = std::function<bool(const gt2::career::Advert&)>; // true = once round the block
void RunAdverts(GameWindow& window, gt2::career::CareerState& state, const gt2::career::CareerData& data, const gt2::MenuPages& pages, const gt2::GtfsVolume& vol, const PartsShopSound& sound, const TestDrive& drive = {});
}

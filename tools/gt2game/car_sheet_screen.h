#pragma once
// The page of garage car `index` (car_sheet.h) over the GT-mode menus: what the factory built beside what became of it.
#include "parts_screen.h"

namespace gt2 { class GuestImage; }
namespace gt2game {
void RunCarSheet(GameWindow& window, const gt2::career::CareerState& state, const gt2::career::CareerData& data, const gt2::MenuPages& pages, const gt2::GtfsVolume& vol, const gt2::GuestImage& exe, int index, const PartsShopSound& sound);
}

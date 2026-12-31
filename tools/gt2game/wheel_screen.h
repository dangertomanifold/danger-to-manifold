#pragma once
// The expansion's wheel shop over the GT-mode menus: a modal page (wheel_page.h) with the current car in 3D.
#include "parts_screen.h"

namespace gt2 { class GuestImage; }
namespace gt2game {
bool HasWheelShop(const gt2::GtfsVolume& vol);
// `painter`: paint for the wheels on the car instead of the shelves; false when they take none.
bool RunWheelShop(GameWindow& window, gt2::career::CareerState& state, const gt2::career::CareerData& data, const gt2::GtfsVolume& vol, const gt2::GuestImage& exe, const PartsShopSound& sound, bool painter = false);
}

#pragma once
// The expansion's body shop over the GT-mode menus: a modal page (body_page.h) with the current car in 3D; its wheels are wheel_screen.h.
#include "parts_screen.h"

namespace gt2 { class GuestImage; }
namespace gt2game {
void RunBodyShop(GameWindow& window, gt2::career::CareerState& state, const gt2::career::CareerData& data, const gt2::MenuPages& pages, const gt2::GtfsVolume& vol, const gt2::GuestImage& exe, const PartsShopSound& sound);
}

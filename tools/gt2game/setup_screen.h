#pragma once
// Car Setup over the GT-mode menus: a modal page (setup_page.h) with garage car `index` in 3D, standing as it is set.
#include "parts_screen.h"
#include "setup_page.h"

namespace gt2 { class GuestImage; }
namespace gt2game {
void RunCarSetup(GameWindow& window, gt2::career::CareerState& state, const gt2::career::CareerData& data, const gt2::MenuPages& pages, const gt2::GtfsVolume& vol, const gt2::GuestImage& exe, int index, const PartsShopSound& sound, const CarSetupPage::Measured& measured = {});
}

#pragma once
// The expansion's showroom over the GT-mode menus: a modal page (showroom_page.h) with the chosen car in 3D. The dealer of a
// district has its new and its used cars on it, with a button between them; a dealer of the disc has a sign for each.
#include <cstdint>
#include <string>

#include "gt2formats/gt_menu.h"
#include "parts_screen.h"

namespace gt2game {
struct ShowroomPlace { // where the last visit ended
    std::string make;
    uint32_t car = 0;
    int sort = 0, drive = -1;
};
void RunShowroom(GameWindow& window, gt2::career::CareerState& state, const gt2::career::CareerData& data, const gt2::MenuPages& pages, const gt2::GtfsVolume& vol, bool own, const gt2::MenuPages::Dealer* dealer, ShowroomPlace& place, const PartsShopSound& sound);
}

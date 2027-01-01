#pragma once
// Our page for the licence test's menu before the start, instead of the disc's (view 0x8005B470): the same rows and figures
// in the style of the licence centre's pages (gt2formats/licence_pages.h). GT2_OLD_LICENSES=1 keeps the disc's.
#include <cstdint>
#include <optional>
#include <vector>

#include "gt2view/race_menu_views.h"

namespace gt2game {
namespace page { struct Canvas; }
namespace licence_art { void Medal(page::Canvas& c, int result, int cx, int cy, double scale); } // 1 passed, 2 bronze, 3 silver, 4 gold
struct LicenceCard {
    gt2::screens::LicenceMenuState info;
    std::array<bool, gt2::screens::kLicenceRows> rows{};
    int selected = 0;
    int transmission = -1; // the choice of the TRANSMISSION box: 0 AT, 1 MT, -1 closed
    bool operator==(const LicenceCard& o) const;
};
LicenceCard LicenceCardOf(const gt2::screens::LicenceMenuView& view);
double LicenceCardFade(const gt2::screens::LicenceMenuView& view); // 0 .. 1: the menu opening and closing
std::vector<uint32_t> DrawLicenceCard(const LicenceCard& card);    // 1280 x 720
} // namespace gt2game

#pragma once
// The USED sign on the pages of the dealers whose make has no used cars on the disc (MenuSignRow in gt_menu.h).
#include "gt2formats/gt_menu.h"

namespace gt2 {

class MenuVram;
struct MenuAssets;

// Finds the signs in the page's own picture, moves them (their items too) and adds one behind the first that leads to
// `target`. `used` is the sign's item on `model`. Leaves the page alone when its signs are not where the items are.
void LayOutUsedSign(MenuPage& page, std::shared_ptr<const MenuPage> model, const MenuItem& used, uint32_t target);

// The row's picture in 15-bit colours at (kSignRowX, kSignRowY) of the VRAM, where the console had its frame buffer.
constexpr int kSignRowX = 0, kSignRowY = 0;
void UploadSignRow(const MenuAssets& assets, const MenuPage& page, MenuVram& vram);

} // namespace gt2

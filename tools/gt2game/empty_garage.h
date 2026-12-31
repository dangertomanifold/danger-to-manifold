#pragma once
// The garage on the map while it has no cars of its own to sell: one plain page, any button goes back to the map.
#include <algorithm>
#include <chrono>
#include <vector>

#include "game_window.h"
#include "gt2formats/gt_menu.h"
#include "gt2view/movie_view.h"
#include "page_canvas.h"
#include "page_window.h"
#include "platform/os/keys.h"

namespace gt2game {
inline std::vector<uint32_t> DrawEmptyGarage() { // 1280 x 720
    using namespace page;
    Canvas c;
    constexpr int kMiddle = Canvas::W / 2, kDoorW = 460, kDoorX = kMiddle - kDoorW / 2, kDoorY = 130, kSlat = 34;
    Header(c, gt2::MenuPages::kGarageName, "", -1);
    c.Round(kDoorX - 22, kDoorY - 22, kDoorW + 44, 8 * kSlat + 38, 12, kDim, 3);
    for (int i = 0; i < 8; i++) c.Round(kDoorX, kDoorY + i * kSlat, kDoorW, kSlat - 6, 4, i == 7 ? kMain : kDim, 2);
    c.Text(font::kMedium, kMiddle, 462, "The garage is empty right now.", kText, 1);
    c.Text(font::kSmall, kMiddle, 518, "All cars are at the dealers in the cities, new and used.", kDim, 1);
    Footer(c, "{A}back to the map");
    return std::move(c.px);
}

inline void ShowEmptyGarage(GameWindow& window) {
    namespace ps = gt2::input::ps1;
    namespace keys = gt2::keys;
    const PageWindow restore(window);
    auto& renderer = window.Renderer();
    std::fill_n(renderer.clearColor, 3, 0.f);
    const auto pixels = DrawEmptyGarage();
    bool sent = false;
    while (window.BeginFrame()) {
        const auto press = [&](int key, uint16_t button) { return window.Pressed(key) || window.PadPressed(button); };
        const bool leave = press(keys::kReturn, ps::kCross) || press(keys::kEscape, ps::kTriangle) || press(keys::kBack, ps::kSquare) || press(keys::kSpace, ps::kCircle);
        if (!sent) renderer.UploadExternalTexture(gt2view::MovieView::kTexelBase, uint32_t(pixels.size()), pixels.data()), sent = true;
        window.EndFrame(PageItems(renderer), {}, std::chrono::nanoseconds(16'683'333));
        if (leave) return;
    }
}
} // namespace gt2game

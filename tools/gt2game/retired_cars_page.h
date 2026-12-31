#pragma once
// Said once, when cars withdrawn from the game have left an old save's garage (retired_cars.h).
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <string>
#include <vector>

#include "game/career/retired_cars.h"
#include "game_window.h"
#include "gt2view/movie_view.h"
#include "page_canvas.h"
#include "page_window.h"
#include "platform/os/keys.h"

namespace gt2game {
inline std::vector<uint32_t> DrawRetiredCars(const std::vector<gt2::career::RetiredCar>& cars) { // 1280 x 720
    using namespace page;
    Canvas c;
    constexpr int kMiddle = Canvas::W / 2, kLeft = 330, kRight = 950, kMost = 8;
    Header(c, "Your garage", "", -1);
    c.Text(font::kMedium, kMiddle, 120, "These cars have left the game", kText, 1);
    c.Text(font::kSmall, kMiddle, 172, "They will be back when they have new 3D models. You got the full price of a new one for each.", kDim, 1);
    int64_t all = 0;
    for (const auto& car : cars) all += car.money;
    const auto money = [](int64_t v) { std::string s = std::to_string(v); for (int i = int(s.size()) - 3; i > 0; i -= 3) s.insert(size_t(i), ","); return "$" + s; };
    int y = 236;
    for (size_t i = 0; i < cars.size() && i < size_t(kMost); i++, y += 40) {
        const bool rest = i + 1 == size_t(kMost) && cars.size() > size_t(kMost);
        int64_t sum = cars[i].money;
        if (rest) for (size_t k = i + 1; k < cars.size(); k++) sum += cars[k].money;
        c.Text(font::kSmall, kLeft, y, rest ? "and " + std::to_string(cars.size() - i) + " more" : cars[i].name, kText);
        c.Text(font::kSmall, kRight, y, money(sum), kText, 2);
    }
    c.Text(font::kMedium, kLeft, y + 16, "Together", kMain);
    c.Text(font::kMedium, kRight, y + 16, money(all), kMain, 2);
    Footer(c, "{A}go on");
    return std::move(c.px);
}

// `card`: the memory card's file, copied once before the first change.
template <class NameOf>
void TakeBackRetiredCars(GameWindow& window, gt2::career::CareerState& state, const std::string& card, const NameOf& nameOf) {
    if (!gt2::career::HasRetiredCars(state.garage)) return;
    if (!card.empty()) {
        std::error_code none;
        const std::filesystem::path from(card), to(card + ".before-cars-left.bak");
        if (std::filesystem::exists(from, none) && !std::filesystem::exists(to, none)) {
            std::filesystem::copy_file(from, to, none);
            if (none) return (void)std::printf("garage: no copy of the save, so the cars stay (%s)\n", none.message().c_str());
        }
    }
    auto cars = gt2::career::TakeBackRetiredCars(state.garage);
    for (auto& car : cars) car.name = nameOf(car.carId), std::printf("garage: %s left, %d paid back\n", car.name.c_str(), car.money);
    namespace ps = gt2::input::ps1;
    namespace keys = gt2::keys;
    const PageWindow restore(window);
    auto& renderer = window.Renderer();
    std::fill_n(renderer.clearColor, 3, 0.f);
    const auto pixels = DrawRetiredCars(cars);
    bool sent = false;
    while (window.BeginFrame()) {
        const bool leave = window.Pressed(keys::kReturn) || window.PadPressed(ps::kCross);
        if (!sent) renderer.UploadExternalTexture(gt2view::MovieView::kTexelBase, uint32_t(pixels.size()), pixels.data()), sent = true;
        window.EndFrame(PageItems(renderer), {}, std::chrono::nanoseconds(16'683'333));
        if (leave) return;
    }
}
} // namespace gt2game

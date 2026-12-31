#pragma once
// "Before you play": once, before the city map first shows, the player declares that the two games this mod builds on are his or
// her own originals. The answer is kept beside the saves (before-you-play.txt); without it the way leads out of the game.
#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "game_window.h"
#include "gt2view/movie_view.h"
#include "page_canvas.h"
#include "page_window.h"
#include "platform/os/keys.h"

namespace gt2game::before {
inline std::filesystem::path store; // set by main.cpp; empty (tools, tests) = never ask
enum Row { kGt2, kGt4, kConfirm, kLeave, kRows };
struct Page {
    std::array<bool, 2> owned{};
    int row = kGt2;
    bool Ready() const { return owned[0] && owned[1]; }
    // The action button: true when the page is answered (row tells how).
    bool Press() {
        if (row <= kGt4) {
            owned[size_t(row)] = !owned[size_t(row)];
            if (owned[size_t(row)]) row = !owned[0] ? kGt2 : !owned[1] ? kGt4 : kConfirm;
            return false;
        }
        return row == kLeave || Ready();
    }
    void Move(int dx, int dy) {
        if (row <= kGt4) {
            if (dy > 0) row = row == kGt2 ? kGt4 : Ready() ? kConfirm : kLeave;
            if (dy < 0) row = kGt2;
        } else {
            if (dy < 0) row = kGt4;
            if (dx < 0 && Ready()) row = kConfirm;
            if (dx > 0) row = kLeave;
        }
    }
};

inline bool Confirmed() {
    if (store.empty()) return true;
    std::string word;
    std::ifstream(store) >> word;
    return word == "confirmed";
}
inline bool Keep() {
    std::error_code none;
    std::filesystem::create_directories(store.parent_path(), none);
    std::ofstream out(store);
    out << "confirmed\nI own original, physical copies of Gran Turismo 2 and Gran Turismo 4.\n";
    return bool(out.flush());
}

inline std::vector<uint32_t> Draw(const Page& p) { // 1280 x 720
    using namespace page;
    Canvas c;
    const auto &small = font::kSmall, &medium = font::kMedium;
    constexpr int kMiddle = Canvas::W / 2, kW = 860, kX = kMiddle - kW / 2;
    Header(c, "Before you play", "", -1);
    c.Text(medium, kMiddle, 96, "You're still playing Gran Turismo 2.", kText, 1);
    c.Text(small, kMiddle, 152, "Danger to Manifold is a free, unofficial add-on made by a fan. It has no game files of its own:", kDim, 1);
    c.Text(small, kMiddle, 180, "the cars and the tracks come from your discs. So the original games have to be yours.", kDim, 1);
    const char* games[] = {"Gran Turismo 2", "Gran Turismo 4"};
    for (int i = 0; i < 2; i++) {
        const int y = 240 + i * 104;
        const bool on = p.row == i, tick = p.owned[size_t(i)];
        Panel(c, kX, y, kW, 88, on);
        c.Round(kX + 26, y + 22, 44, 44, 8, tick ? kGood : on ? kText : kDim, tick ? 0 : 3);
        if (tick) c.Line(kX + 36, y + 45, kX + 45, y + 55, Grey(10), 6), c.Line(kX + 45, y + 55, kX + 61, y + 33, Grey(10), 6);
        c.Text(medium, kX + 96, y + 10, games[i], on || tick ? kText : kDim);
        c.Text(small, kX + 96, y + 52, "I own an original, physical copy of this game.", kDim);
        if (on) c.cursor[0] = kX + kW - 44, c.cursor[1] = y + 44;
    }
    constexpr int kButton = 300, kGap = 40, kY = 476;
    Pill(c, kMiddle - kGap / 2 - kButton, kY, kButton, 56, "I CONFIRM", p.row == kConfirm, !p.Ready());
    Pill(c, kMiddle + kGap / 2, kY, kButton, 56, "LEAVE GAME", p.row == kLeave);
    c.Text(small, kMiddle, 566, p.Ready() ? "You will be asked only once." : "Tick both games to go on.", p.Ready() ? kGood : kText, 1);
    c.Text(small, kMiddle, 618, "Not affiliated with or endorsed by Sony Interactive Entertainment or Polyphony Digital.", kDim, 1);
    Footer(c, "{D}choose     {A}select");
    return std::move(c.px);
}

inline bool Ask(GameWindow& window) { // false = leave the game
    namespace ps = gt2::input::ps1;
    namespace keys = gt2::keys;
    const PageWindow restore(window);
    auto& renderer = window.Renderer();
    std::fill_n(renderer.clearColor, 3, 0.f);
    Page p;
    bool dirty = true;
    while (window.BeginFrame()) {
        const auto press = [&](int key, uint16_t button) { return window.Pressed(key) || window.PadPressed(button); };
        const int dx = int(press(keys::kRight, ps::kRight)) - int(press(keys::kLeft, ps::kLeft)), dy = int(press(keys::kDown, ps::kDown)) - int(press(keys::kUp, ps::kUp));
        if (dx || dy) p.Move(dx, dy), dirty = true;
        const bool action = press(keys::kReturn, ps::kCross), answered = action && p.Press();
        dirty |= action;
        if (dirty) {
            const auto pixels = Draw(p);
            renderer.UploadExternalTexture(gt2view::MovieView::kTexelBase, uint32_t(pixels.size()), pixels.data());
            dirty = false;
        }
        window.EndFrame(PageItems(renderer), {}, std::chrono::nanoseconds(16'683'333));
        if (answered) {
            if (p.row == kLeave) return false;
            if (!Keep()) std::fprintf(stderr, "before you play: %s cannot be written, the question comes back next time\n", store.string().c_str());
            return true;
        }
    }
    return false;
}
} // namespace gt2game::before

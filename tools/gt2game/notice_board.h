#pragma once
// The two-line notice at the bottom of the race's display (Hud::kBannerW x kBannerH), in the look of our pages.
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "gt2view/hud.h"
#include "gt2view/see_through.h"
#include "page_canvas.h"

namespace gt2game {

// A leaning white sticker with a dark border around what the board shows. The road shows through all but the words.
inline std::vector<uint32_t> BannerPixels(const page::Canvas& board, int h = gt2view::Hud::kBannerH) {
    constexpr int w = gt2view::Hud::kBannerW;
    std::vector<uint32_t> out(size_t(w) * h);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            const double left = (h - y - .5) * .176, in = std::min({x + .5 - left, left + (w - h * .176) - x - .5, y + .5, h - y - .5});
            if (in <= -.5) continue;
            const uint32_t c = board.px[size_t(y) * page::Canvas::W + size_t(x)];
            const uint32_t p = page::Mix(page::kText, c == page::kBack ? page::kWhite : c, std::clamp(in - 2.5, 0.0, 1.0));
            out[size_t(y) * w + size_t(x)] = gt2view::SeeThrough((p & 0xFFFFFF) | uint32_t(std::lround(255 * std::clamp(in + .5, 0.0, 1.0))) << 24, page::Mix(page::kText, page::kWhite, std::clamp(in - 2.5, 0.0, 1.0)));
        }
    return out;
}

inline std::vector<uint32_t> NoticeBoard(const std::string& title, const std::string& detail, bool strong = true) {
    constexpr int w = gt2view::Hud::kBannerW, h = gt2view::Hud::kBannerH;
    page::Canvas board;
    const auto& f = page::font::kSmall;
    board.Text(f, w / 2, detail.empty() ? (h - f.height) / 2 : 5, title, strong ? page::kMain : page::kText, 1);
    if (!detail.empty()) board.Text(f, w / 2, 34, detail, page::kDim, 1);
    return BannerPixels(board);
}

// A short warning in the middle of the screen, in the colour of the rev counter's end. With a third line it is kLongBoardH high.
constexpr int kLongBoardH = 93;
inline std::vector<uint32_t> WarningBoard(const std::string& title, const std::string& detail, const std::string& more = {}) {
    constexpr int w = gt2view::Hud::kBannerW;
    page::Canvas board;
    board.Text(page::font::kSmall, w / 2, 5, title, page::kBad, 1);
    board.Text(page::font::kSmall, w / 2, 34, detail, page::kText, 1);
    if (more.empty()) return BannerPixels(board);
    board.Text(page::font::kSmall, w / 2, 63, more, page::kText, 1);
    return BannerPixels(board, kLongBoardH);
}

// The marshals' yellow flag with what it means for the driver.
inline std::vector<uint32_t> FlagBoard(const std::string& title, const std::string& detail) {
    constexpr int w = gt2view::Hud::kBannerW;
    constexpr uint32_t yellow = page::Rgb(255, 212, 0);
    page::Canvas board;
    for (const int x : {20, w - 20 - 78}) {
        board.Box(x, 6, 4, 52, page::kText);
        for (int i = 0; i < 74; i++) board.Box(x + 4 + i, 8 + int(3 * std::sin(i / 11.0)), 1, 34, yellow); // it waves a little
    }
    board.Text(page::font::kSmall, w / 2, 5, title, page::kText, 1);
    board.Text(page::font::kSmall, w / 2, 34, detail, page::kText, 1);
    return BannerPixels(board);
}

} // namespace gt2game

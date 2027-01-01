#pragma once
// The two-line notice at the bottom of the race's display (Hud::kBannerW x kBannerH), in the look of our pages.
#include <cmath>
#include <string>
#include <vector>

#include "gt2view/hud.h"
#include "page_canvas.h"

namespace gt2game {

inline std::vector<uint32_t> BannerPixels(const page::Canvas& board) {
    constexpr int w = gt2view::Hud::kBannerW, h = gt2view::Hud::kBannerH;
    std::vector<uint32_t> out(size_t(w) * h);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            const uint32_t c = board.px[size_t(y) * page::Canvas::W + size_t(x)];
            out[size_t(y) * w + size_t(x)] = c == page::kBack ? 0x90080808u : c;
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

// A short warning in the middle of the screen, in the colour of the rev counter's end.
inline std::vector<uint32_t> WarningBoard(const std::string& title, const std::string& detail) {
    constexpr int w = gt2view::Hud::kBannerW;
    page::Canvas board;
    board.Text(page::font::kSmall, w / 2, 5, title, page::Rgb(255, 92, 72), 1);
    board.Text(page::font::kSmall, w / 2, 34, detail, page::kText, 1);
    return BannerPixels(board);
}

// The marshals' yellow flag with what it means for the driver.
inline std::vector<uint32_t> FlagBoard(const std::string& title, const std::string& detail) {
    constexpr int w = gt2view::Hud::kBannerW;
    constexpr uint32_t yellow = page::Rgb(255, 212, 0);
    page::Canvas board;
    for (const int x : {14, w - 14 - 78}) {
        board.Box(x, 6, 4, 52, page::Grey(200));
        for (int i = 0; i < 74; i++) board.Box(x + 4 + i, 8 + int(3 * std::sin(i / 11.0)), 1, 34, yellow); // it waves a little
    }
    board.Text(page::font::kSmall, w / 2, 5, title, yellow, 1);
    board.Text(page::font::kSmall, w / 2, 34, detail, page::kText, 1);
    return BannerPixels(board);
}

} // namespace gt2game

#pragma once
// A film line (game/career/movie_lines.h) as a sticker of the rally look, for the window of the achievements.
#include <algorithm>
#include <string>
#include <vector>

#include "gt2view/see_through.h"
#include "rally_board.h"

namespace gt2game {
inline constexpr double kStickerW = 960, kStickerH = 190; // units of a 1920 x 1080 screen

inline rally::Board LineSticker(const std::string& text, double scale) {
    namespace font = rally::font;
    rally::Board b(kStickerW, kStickerH, scale);
    constexpr double kRoom = 800;
    double size = 54;
    std::vector<std::string> rows{text};
    if (rally::Board::Width(font::kTitle, size, text) > kRoom) { // two rows, about as long as each other
        size = 46;
        double best = 1e9;
        for (size_t i = text.find(' '); i != std::string::npos; i = text.find(' ', i + 1)) {
            const std::string a = text.substr(0, i), c = text.substr(i + 1);
            if (const double w = std::max(rally::Board::Width(font::kTitle, size, a), rally::Board::Width(font::kTitle, size, c)); w < best) best = w, rows = {a, c};
        }
        size = rally::Board::Size(font::kTitle, size, rally::Board::Width(font::kTitle, size, rows[0]) > rally::Board::Width(font::kTitle, size, rows[1]) ? rows[0] : rows[1], kRoom, 30);
    }
    double w = 0;
    for (const auto& r : rows) w = std::max(w, rally::Board::Width(font::kTitle, size, r));
    const double step = size * 1.02, h = 50 + size * .686 + step * double(rows.size() - 1), x = (kStickerW - w) / 2 - 42, y = kStickerH - h - 22, plate = w + 84; // stands on the lower edge
    b.Slab(x - 16, y + 20, plate + 12, h - 2, rally::kTeal), b.Plate(x, y, plate, h, rally::kWhite, 5, 10, rally::kDark);
    gt2view::SeeThrough(b.px);
    for (size_t i = 0; i < rows.size(); i++) {
        const double line = y + 25 + size * .686 + step * double(i), middle = y + h / 2;
        b.Text(font::kTitle, size, kStickerW / 2 + (middle - line) * rally::kLean, line, rows[i], i + 1 == rows.size() ? rally::kRed : rally::kDark, 1);
    }
    return b;
}
} // namespace gt2game

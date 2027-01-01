#pragma once
// SAVE GAME, LOAD GAME, the replays and the ghosts on the memory card, as stickers (rally_board.h). What happens, the sounds, the buttons and
// the words stay those of the disc's card manager (shell::CardManager); only the picture is ours.
#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <vector>

#include "game/shell/title_screens.h"
#include "gt2formats/translate.h"
#include "gt2view/scene_renderer.h"
#include "rally_board.h"

namespace gt2game {
class CardPageView {
public:
    using Page = gt2::shell::CardPage;
    void Append(gt2view::SceneRenderer& r, std::vector<gt2view::DrawItem>& items, const Page& page) {
        const double W = r.Extent().width, H = r.Extent().height;
        if (W <= 0 || H <= 0) return;
        const double scale = std::clamp(std::min(W / 1920, H / 1080), .5, 1.333);
        constexpr uint32_t kTexels = gt2view::SceneRenderer::kHdMenuTexelBase;
        const bool lost = mine_ != rally::pages || scale != ground_.unit;
        if (lost || !shown_ || !(*shown_ == page)) {
            double from = 0, to = 1080; // what has changed, in units
            if (!lost && shown_) {
                Page a = *shown_, b = page;
                a.progress = b.progress = a.keyRow = b.keyRow = a.keyColumn = b.keyColumn = a.caret = b.caret = 0, a.name = b.name = "";
                if (a == b && (page.progress >= 0) == (shown_->progress >= 0)) {
                    from = page.keys.empty() ? kBarY - 4 : kNameY - 4;
                    if (page.keys.empty()) to = kBarY + kBarH + 20;
                }
            }
            Ground(scale);
            const int y0 = int(from * scale), y1 = std::min(c_.H, int(std::ceil(to * scale)));
            std::copy(ground_.px.begin() + ptrdiff_t(y0) * ground_.W, ground_.px.begin() + ptrdiff_t(y1) * ground_.W, c_.px.begin() + ptrdiff_t(y0) * ground_.W);
            c_.clip[1] = y0, c_.clip[3] = y1;
            Draw(page);
            c_.Everywhere();
            r.UploadExternalTexture(kTexels + uint32_t(y0) * uint32_t(c_.W), uint32_t(y1 - y0) * uint32_t(c_.W), c_.px.data() + size_t(y0) * size_t(c_.W));
            r.MarkHdPictureUploaded(), mine_ = ++rally::pages;
            shown_ = page;
        }
        const float fit = float(std::min(W / 1920, H / 1080)), outX = float(W / fit - 1920) / 2 * float(scale), outY = float(H / fit - 1080) / 2 * float(scale);
        std::vector<gt2view::SceneVertex> vertices;
        for (int i : {0, 1, 2, 0, 2, 3}) {
            const bool right = i == 1 || i == 2, low = i >= 2;
            gt2view::SceneVertex v{};
            v.pos[0] = right ? 1.f : -1.f, v.pos[1] = low ? 1.f : -1.f, v.pos[2] = 0;
            v.texel[0] = right ? float(c_.W) + outX : -outX, v.texel[1] = low ? float(c_.H) + outY : -outY;
            v.color[0] = v.color[1] = v.color[2] = 1;
            v.flags = gt2view::kTextured | gt2view::kExternalTexture | gt2view::kReconstructedUi | gt2view::kModelClampU | gt2view::kModelClampV;
            v.page = kTexels, v.clut = uint32_t(c_.W) | uint32_t(c_.H) << 16;
            vertices.push_back(v);
        }
        constexpr uint32_t kVertices = gt2view::SceneRenderer::kProfilerVertexBase + 8192 - 18; // where the pause has its panel
        r.SetVertices(kVertices, vertices);
        gt2view::DrawItem item;
        item.firstVertex = kVertices, item.vertexCount = 6, item.blend = gt2view::kBlendAlpha;
        item.mvp[0] = item.mvp[5] = item.mvp[10] = item.mvp[15] = 1;
        items.push_back(item);
    }
    const rally::Board& Picture(const Page& page, double scale) { // for a look at it without a window
        Ground(scale), c_ = ground_, Draw(page);
        return c_;
    }

private:
    using Board = rally::Board;
    static constexpr double kBarX = 460, kBarW = 1000, kBarY = 640, kBarH = 74, kNameY = 232, kKeysY = 352;
    static constexpr const rally::font::Face &kTitle = rally::font::kTitle, &kBold = rally::font::kBold;
    Board c_{8, 8, 1}, ground_{8, 8, 1};
    std::optional<Page> shown_;
    uint32_t mine_ = 0;

    static std::string Say(const std::string& s) { return std::string(gt2::lang::TrAs("hud:", s)); }
    static std::string Latin(const std::string& s) { // a name on the card: one byte for a letter
        std::string out;
        for (const char ch : s) {
            const uint8_t b = uint8_t(ch);
            if (b < 0x80) out += ch;
            else out += char(0xC0 | b >> 6), out += char(0x80 | (b & 0x3F));
        }
        return out;
    }
    void Ground(double scale) {
        if (ground_.unit == scale && ground_.W > 100) return;
        ground_ = Board(1920, 1080, scale), ground_.Dots(0, 0, 1920, 1080), ground_.Box(1912, 0, 8, 1080, rally::kWhite), ground_.Swoosh(0, 0, 1920, 1080);
        // The last column and row can be covered in part; they go on to the edge of a screen that is not 16:9.
        for (int y = 0; y < ground_.H; y++) ground_.px[size_t(y + 1) * size_t(ground_.W) - 1] = ground_.px[size_t(y + 1) * size_t(ground_.W) - 2];
        std::copy_n(ground_.px.end() - 2 * ground_.W, ground_.W, ground_.px.end() - ground_.W);
        c_ = ground_;
    }
    void Label(double x, double y, double h, double size, const std::string& text, int align = 1, rally::Ink fill = rally::kDark) { // dark, white letters
        const double w = Board::Width(kBold, size, text) + h;
        x -= w * align / 2;
        c_.Slab(x, y, w, h, fill), c_.Text(kBold, size, x + w / 2, y + h / 2 + size * .343, text, rally::kWhite, 1, rally::kLean);
    }
    void Button(const std::string& text, double x, double y, double w, double h, double size, bool chosen) {
        c_.Plate(x, y, w, h, chosen ? rally::kRed : rally::kWhite, 5, chosen ? 9 : 0);
        size = Board::Size(kBold, size, text, w - h * .7, 20);
        c_.Text(kBold, size, x + w / 2, y + h / 2 + size * .343, text, chosen ? rally::kWhite : rally::kDark, 1, rally::kLean);
    }
    void List(const Page& p) {
        constexpr int kShown = 5;
        constexpr double kX = 96, kW = 1700, kY = 262, kStep = 132, kH = 112;
        const int n = int(p.rows.size()), first = std::clamp(p.row - 2, 0, std::max(0, n - kShown)), last = std::min(n, first + kShown);
        const auto row = [&](int i) {
            const auto& e = p.rows[size_t(i)];
            const bool chosen = i == p.row;
            const double x = kX - (chosen ? 14 : 0), y = kY + (i - first) * kStep;
            c_.Plate(x, y, kW, kH, chosen ? p.deleting ? rally::kViolet : rally::kRed : e.enabled ? rally::kWhite : rally::kPale, 5, chosen ? 9 : 0);
            const rally::Ink ink = chosen ? rally::kWhite : e.enabled ? rally::kDark : rally::kGrey, less = chosen ? rally::kWhite : rally::kGrey;
            if (!e.file) { c_.Text(kBold, 48, x + kW / 2, y + kH / 2 + 17, Say(e.title), ink, 1, rally::kLean); return; }
            const double right = x + kW - 44, sectors = Board::Width(kBold, 30, Say(e.sectors));
            c_.Text(kBold, 30, right + 6, y + 44, Say(e.sectors), less, 2);
            c_.Text(kBold, 46, x + 46, y + 52, Board::Fitted(kBold, 46, Latin(e.title), kW - 140 - sectors), ink);
            const double a = Board::Width(kBold, 30, Say(e.kind)), b = std::min(700., Board::Width(kBold, 30, e.car));
            c_.Text(kBold, 30, x + 38, y + 92, Say(e.kind), less);
            c_.Text(kBold, 30, x + 78 + a, y + 92, Board::Fitted(kBold, 30, Latin(e.car), 700), less);
            c_.Text(kBold, 30, right - 8, y + 92, Board::Fitted(kBold, 30, Say(e.course), kW - 190 - a - b), less, 2);
        };
        for (int i = first; i < last; i++) if (i != p.row) row(i);
        if (p.row >= first && p.row < last) row(p.row);
        if (n > kShown) { // where it is in the list
            const double h = kShown * kStep - 20, part = h * kShown / n;
            c_.Box(1838, kY, 18, h, rally::kDark), c_.Box(1842, kY + 4 + (h - part) * first / (n - kShown), 10, part - 8, rally::kYellow);
        }
        std::string notes;
        for (const auto& s : p.notes) notes += (notes.empty() ? "" : "    ") + Say(s);
        if (!notes.empty()) Label(1856, 980, 62, 32, notes, 2);
    }
    void Keys(const Page& p) {
        constexpr double kX = 260, kW = 1400, kCell = 84, kLine = 43;
        const double left = 960 - kCell * 8;
        const std::string name = Latin(p.name);
        c_.Plate(kX, kNameY, kW, 92, rally::kWhite, 6, 9);
        const double size = Board::Size(kBold, 54, name, kW - 130, 24);
        c_.Text(kBold, size, kX + 60, kNameY + 46 + size * .343, name, rally::kDark);
        const double at = p.name.empty() || p.caret <= 0 ? 0 : Board::Width(kBold, size, Latin(p.name.substr(0, size_t(p.caret))) + "|") - Board::Width(kBold, size, "|");
        c_.Box(kX + 61 + at, kNameY + 18, 6, 58, rally::kRed);
        const int rows = int(p.keys.size()) - 2;
        c_.Plate(kX, kKeysY, kW, rows * kLine + 30, rally::kWhite, 6, 9, rally::kDark, 0);
        for (int r = 0; r < rows; r++)
            for (int k = 0; k < int(p.keys[size_t(r)].size()); k++) {
                const double x = left + k * kCell, y = kKeysY + 15 + r * kLine;
                const bool chosen = r == p.keyRow && k == p.keyColumn;
                if (chosen) c_.Slab(x + 2, y - 1, kCell - 4, kLine + 2, rally::kRed);
                const char code = p.keys[size_t(r)][size_t(k)];
                if (Board::Find(kBold, uint8_t(code)).code != uint8_t(code)) continue; // not in our letters
                c_.Text(kBold, 36, x + kCell / 2, y + kLine / 2 + 12.5, Latin(std::string(1, code)), chosen ? rally::kWhite : rally::kDark, 1);
            }
        const double y = kKeysY + rows * kLine + 56;
        for (int i = 0; i < 2; i++) Button(Say(p.keys[size_t(rows + i)]), 520 + i * 460, y, 420, 84, 46, p.keyRow >= rows && (p.keyColumn >= 8) == (i == 1));
    }
    void Draw(const Page& p) {
        const std::string title = Say(p.title), card = Say(p.card);
        const double plate = card.empty() ? 0 : Board::Width(kBold, 44, card) + 70;
        const double size = Board::Size(kTitle, 150, title, 1740 - (plate > 0 ? plate + 60 : 0), 70);
        c_.Text(kTitle, size, 76, 98 + size * .44, title, rally::kDark);
        if (plate > 0) Label(1866, 84, 70, 44, card, 2);
        if (!p.hint.empty() && !p.keys.empty()) Label(1866, 166, 50, 30, Say(p.hint), 2, rally::kBlue);
        else if (!p.hint.empty()) Label(70, 980, 62, 32, Say(p.hint), 0, p.deleting ? rally::kRed : rally::kDark);
        if (!p.keys.empty()) return Keys(p);
        if (p.listed) return List(p);

        std::vector<std::string> lines;
        for (const auto& s : p.lines) lines.push_back(Say(s));
        if (!p.error.empty()) lines = {Say(p.error)};
        if (!lines.empty()) {
            double w = 1000;
            for (size_t i = 0; i < lines.size(); i++) w = std::max(w, std::min(1660., Board::Width(kBold, i ? 48 : 66, lines[i]) + 140));
            const double h = lines.size() > 1 ? 224 : 170, y = 470 - h / 2;
            c_.Plate(960 - w / 2, y, w, h, rally::kWhite, 6, 13, rally::kDark, 0);
            for (size_t i = 0; i < lines.size(); i++) {
                const double s = Board::Size(kBold, i ? 48 : 66, lines[i], w - 100, 24), middle = y + (lines.size() == 1 ? h / 2 : i ? 158 : 76);
                c_.Text(kBold, s, 960, middle + s * .343, lines[i], !p.error.empty() ? rally::kRed : i ? rally::kGrey : rally::kDark, 1);
            }
        }
        if (p.progress >= 0) {
            c_.Plate(kBarX, kBarY, kBarW, kBarH, rally::kWhite, 6, 9);
            for (int i = 0; i < p.progress; i++) c_.Slab(kBarX + 18 + i * (kBarW - 36) / 8, kBarY + 15, (kBarW - 36) / 8 - 8, kBarH - 30, i < 5 ? rally::kTeal : rally::kViolet);
        }
        if (p.blocks >= 0) {
            c_.Plate(830, 660, 260, 170, rally::kWhite, 6, 11), c_.Text(kTitle, 120, 956, 745 + 41, std::to_string(p.blocks), rally::kRed, 1);
            if (p.blocks > p.leastBlocks) c_.Triangle(750, 745, 60, -1, rally::kWhite);
            if (p.blocks < p.mostBlocks) c_.Triangle(1170, 745, 60, 1, rally::kWhite);
        }
        if (!p.options.empty()) {
            const double w = 440, y = 770;
            if (!p.bar.empty()) Label(960, 666, 70, 46, Say(p.bar));
            for (size_t i = 0; i < p.options.size(); i++) Button(Say(p.options[i]), 960 + (double(i) - 1) * (w + 50) + 25, y, w, 104, 52, int(i) == p.option);
        }
    }
};
} // namespace gt2game

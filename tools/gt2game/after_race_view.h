#pragma once
// The pages after a race of the career: the results with the car, the bonus and the menu after them, as stickers (rally_board.h).
// What happens, the sounds and the buttons stay those of the disc's views (gt2view/race_result_screens.h); only their picture is ours.
#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <vector>

#include "gt2formats/hud_assets.h"
#include "gt2formats/translate.h"
#include "gt2view/race_result_screens.h"
#include "gt2view/vk_scene_renderer.h"
#include "rally_board.h"

namespace gt2game {
struct AfterRacePage {
    enum class Kind { kResults, kBonus, kMenu } kind = Kind::kResults;
    struct Line { std::string name, value; bool strong = false; bool operator==(const Line&) const = default; };
    struct Button { std::string text; rally::Icon icon; bool on = true; bool operator==(const Button&) const = default; };
    std::string title, plate, remark, question, news;
    int place = -1; // in the circle; 0: gave up, below: no circle
    std::vector<Line> lines;
    std::vector<Button> rows, buttons; // the menu; the ones at the bottom
    int row = -1, button = -1;         // the chosen ones
    std::string added, balance;        // the bonus
    bool operator==(const AfterRacePage&) const = default;
};

class AfterRaceView {
public:
    // What the view says now; none for the waits between the views, where the page before stays.
    static std::optional<AfterRacePage> PageOf(const gt2::screens::PostRaceView& view, const gt2::screens::PostMenuInput* race) {
        using namespace gt2::screens;
        using I = rally::Icon;
        const auto tr = [](const std::string& s) { return std::string(gt2::lang::TrAs("hud:", s)); };
        const auto time = [](uint32_t t) { return gt2::FormatRaceTime(t); };
        AfterRacePage p;
        const auto save = [&](const ResultBar& bar, bool asks, bool ready) {
            if (!ready) return;
            if (asks) p.question = tr("Save Game?"), p.buttons = {{tr("Save"), I::kDisk}, {tr("Next"), I::kPlay}}, p.button = bar.cursor;
            else p.buttons = {{tr("Next"), I::kPlay}}, p.button = 0;
        };
        if (const auto* v = dynamic_cast<const ResultsView*>(&view)) {
            p.title = tr("Results"), p.plate = v->course.text.text, p.place = v->finished, p.remark = v->said;
            p.lines.push_back({tr("Total Time"), time(v->total)}), p.lines.push_back({tr("Fastest lap"), time(v->fastest), true});
            for (size_t i = 0; i < v->lapTimes.size(); i++) p.lines.push_back({tr("Lap") + " " + std::to_string(v->lapNumbers[i]), time(v->lapTimes[i]), v->lapTimes[i] == v->fastest});
            save(v->bar, v->saveBar, v->done != 0);
            return p;
        }
        if (const auto* v = dynamic_cast<const BonusView*>(&view)) {
            p.kind = AfterRacePage::Kind::kBonus, p.title = tr("Bonus"), p.place = v->placeIndex + 1;
            p.added = "$" + MoneyText(v->remaining), p.balance = "$" + MoneyText(v->shown);
            if (v->car && v->newCarBand.anim >= 0) p.news = tr("New Car Acquired!!");
            save(v->bar, v->useBar != 0, v->done != 0);
            return p;
        }
        if (const auto* v = dynamic_cast<const PostRaceMenuView*>(&view)) {
            p.kind = AfterRacePage::Kind::kMenu, p.title = tr("After the race"), p.plate = v->course.text.text;
            if (race && race->races > 1) p.plate += "  " + std::to_string(race->race + 1) + "/" + std::to_string(race->races);
            p.lines = {{tr("Position"), race && race->place > 0 ? std::to_string(race->place) : tr("Retire")}, {tr("Total Time"), time(v->totalLabel.time)}, {tr("Fastest lap"), time(v->fastestLabel.time), true}};
            for (const auto& r : v->rows) p.rows.push_back({tr(r.text), r.action == 0 ? I::kCamera : r.action == 1 ? I::kBack : r.action == -2 ? I::kDisk : r.action == 2 ? I::kPower : I::kPlay, r.enabled});
            p.row = v->list.selection;
            if (v->confirming) p.question = tr("Exit?"), p.buttons = {{tr("Yes"), I::kPower}, {tr("No"), I::kBack}}, p.button = v->bar.cursor;
            return p;
        }
        return std::nullopt;
    }
    // The place of the car on the page, for a view made for a frame of 352 x 480 that the renderer fits into the screen.
    static gt2::screens::PostRaceModel Placed(gt2::screens::PostRaceModel m, const AfterRacePage& page, double width, double height) {
        const double s = std::min(width / 1920, height / 1080), canvas = std::min(height, width * .75); // pixels: of a unit, the height of that frame
        const double perX = canvas * 4 / 3 / 352, perY = canvas / 480;
        double x = 690, y = 290, w = 1200; // in units
        if (page.kind == AfterRacePage::Kind::kMenu) x = 830, y = 250, w = 1030;
        double h = w * (m.camera.h * 1080 / 480.) / (m.camera.w * 1440 / 352.);
        if (m.trophy) x = 640, y = 0, w = 1440, h = 1080;
        const double left = (width - 1920 * s) / 2, top = (height - 1080 * s) / 2;
        m.envX = int16_t(std::lround((left + x * s - (width - canvas * 4 / 3) / 2) / perX)), m.envY = int16_t(std::lround((top + y * s - (height - canvas) / 2) / perY));
        m.camera.w = int16_t(std::lround(w * s / perX)), m.camera.h = int16_t(std::lround(h * s / perY));
        return m;
    }
    void Append(gt2view::SceneRenderer& r, std::vector<gt2view::DrawItem>& items, const AfterRacePage& page) {
        const double W = r.Extent().width, H = r.Extent().height;
        if (W <= 0 || H <= 0) return;
        const double scale = std::clamp(std::min(W / 1920, H / 1080), .5, 1.333);
        constexpr uint32_t kTexels = gt2view::SceneRenderer::kHdMenuTexelBase;
        const bool lost = mine_ != rally::pages || scale != ground_.unit;
        if (lost || !shown_ || !(*shown_ == page)) {
            AfterRacePage before = shown_.value_or(AfterRacePage{});
            before.added = page.added, before.balance = page.balance;
            if (!lost && shown_ && before == page) { // the money alone: its lines of the picture
                const int y0 = int(kMoneyY * scale), y1 = std::min(c_.H, int(std::ceil((kMoneyY + kMoneyH) * scale)));
                c_.clip[1] = y0, c_.clip[3] = y1;
                Money(page);
                c_.Everywhere();
                r.UploadExternalTexture(kTexels + uint32_t(y0) * uint32_t(c_.W), uint32_t(y1 - y0) * uint32_t(c_.W), c_.px.data() + size_t(y0) * size_t(c_.W));
            } else Draw(page, scale), r.UploadExternalTexture(kTexels, uint32_t(c_.px.size()), c_.px.data());
            r.MarkHdPictureUploaded(), mine_ = ++rally::pages;
            shown_ = page;
        }
        const float fit = float(std::min(W / 1920, H / 1080)), outX = float(W / fit - 1920) / 2 * float(scale), outY = float(H / fit - 1080) / 2 * float(scale);
        std::vector<gt2view::SceneVertex> vertices;
        for (int i : {0, 1, 2, 0, 2, 3}) {
            const bool right = i == 1 || i == 2, low = i >= 2;
            gt2view::SceneVertex v{};
            v.pos[0] = right ? 1.f : -1.f, v.pos[1] = low ? 1.f : -1.f, v.pos[2] = 0; // behind the car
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

private:
    using Board = rally::Board;
    static constexpr double kMoneyX = 660, kMoneyW = 1130, kMoneyY = 300, kMoneyH = 250;
    static constexpr const rally::font::Face &kTitle = rally::font::kTitle, &kBold = rally::font::kBold;
    Board c_{8, 8, 1}, ground_{8, 8, 1};
    std::optional<AfterRacePage> shown_;
    uint32_t mine_ = 0;

    void Button(const AfterRacePage::Button& b, double x, double y, double w, double h, double size, bool chosen) {
        const rally::Ink ink = chosen ? rally::kWhite : b.on ? rally::kDark : rally::kGrey;
        c_.Plate(x, y, w, h, chosen ? rally::kRed : b.on ? rally::kWhite : rally::kPale, 5, chosen ? 9 : 0);
        c_.Sign(b.icon, x + h * .68, y + h / 2, h * .46, chosen ? rally::kWhite : b.on ? rally::kBlue : rally::kGrey, rally::kLean);
        size = Board::Size(kBold, size, b.text, w - h * 1.5, 20);
        c_.Text(kBold, size, x + h * 1.16, y + h / 2 + size * .343, b.text, ink, 0, rally::kLean);
    }
    void Circle(int place) {
        c_.Disc(240, 412, 150, rally::kDark), c_.Disc(240, 412, 138, rally::kWhite);
        if (place <= 0) { c_.Sign(rally::Icon::kFlag, 240, 385, 130, rally::kDark, rally::kLean), c_.Text(kBold, 26, 240, 496, gt2::lang::TrAs("hud:", "Retire"), rally::kDark, 1); return; }
        const std::string n = std::to_string(place);
        const double size = n.size() > 1 ? 150 : 210;
        c_.Text(kTitle, size, 236, 380 + size * .343, n, rally::kDark, 1), c_.Text(kBold, 34, 240, 512, gt2::lang::TrAs("hud:", "place"), rally::kDark, 1);
    }
    void Table(const std::vector<AfterRacePage::Line>& lines, double x, double y, double w, double room) {
        const double step = std::min(72., (room - 24) / double(lines.size())), h = step * double(lines.size()) + 24, size = std::min(54., step * .78);
        c_.Plate(x, y, w, h, rally::kWhite, 5, 11, rally::kDark, 0);
        for (size_t i = 0; i < lines.size(); i++) {
            const auto& l = lines[i];
            const double line = y + 12 + step * (double(i) + .5) + size * .343, width = Board::Width(kTitle, size, l.value);
            const rally::Ink ink = l.strong ? rally::kRed : rally::kDark;
            if (i) c_.Box(x + 30, y + 11 + step * double(i), w - 60, 2, rally::kPale);
            c_.Text(kTitle, size, x + w - 32, line, l.value, ink, 2);
            c_.Text(kBold, Board::Size(kBold, size * (lines.size() > 7 ? .86 : .66), l.name, w - 84 - width, 16), x + 30, line - size * .03, l.name, ink);
        }
    }
    void Money(const AfterRacePage& p) {
        c_.Plate(kMoneyX, kMoneyY, kMoneyW, kMoneyH - 14, rally::kWhite, 6, 13, rally::kDark, 0);
        const double middle = kMoneyY + (kMoneyH - 14) / 2;
        c_.Box(kMoneyX + 34, middle - 1, kMoneyW - 68, 2, rally::kPale);
        const auto line = [&](const char* name, const std::string& value, double y, rally::Ink ink) {
            c_.Text(kBold, 50, kMoneyX + 36, y + 17, gt2::lang::TrAs("hud:", name), ink);
            c_.Text(kTitle, 84, kMoneyX + kMoneyW - 42, y + 29, value, ink, 2);
        };
        line("Bonus", p.added, middle - 56, rally::kDark), line("Balance", p.balance, middle + 54, rally::kRed);
    }
    void Draw(const AfterRacePage& p, double scale) {
        using Kind = AfterRacePage::Kind;
        if (ground_.unit != scale || ground_.W < 100) {
            ground_ = Board(1920, 1080, scale), ground_.Dots(0, 0, 1920, 1080), ground_.Box(1912, 0, 8, 1080, rally::kWhite), ground_.Swoosh(0, 0, 1920, 1080);
            // The last column and row can be covered in part; they go on to the edge of a screen that is not 16:9.
            for (int y = 0; y < ground_.H; y++) ground_.px[size_t(y + 1) * size_t(ground_.W) - 1] = ground_.px[size_t(y + 1) * size_t(ground_.W) - 2];
            std::copy_n(ground_.px.end() - 2 * ground_.W, ground_.W, ground_.px.end() - ground_.W);
        }
        c_ = ground_;
        double plate = 0, size = 50;
        if (!p.plate.empty()) size = Board::Size(kBold, 50, p.plate, 760, 28), plate = Board::Width(kBold, size, p.plate) + 76;
        const double title = Board::Size(kTitle, p.kind == Kind::kMenu ? 150 : 190, p.title, 1740 - plate, 80);
        const double end = 76 + c_.Text(kTitle, title, 76, 98 + title * .44, p.title, rally::kDark);
        if (plate > 0) {
            const double x = std::max(end + 60, std::min(1060., 1870 - plate));
            c_.Slab(x, 84, plate, 76, rally::kDark), c_.Text(kBold, size, x + plate / 2, 122 + size * .343, p.plate, rally::kWhite, 1, rally::kLean);
        }
        if (p.kind == Kind::kMenu) {
            for (size_t i = 0; i < p.rows.size(); i++) if (int(i) != p.row) Button(p.rows[i], 90, 250 + double(i) * 102, 640, 82, 42, false);
            if (p.row >= 0 && p.row < int(p.rows.size())) Button(p.rows[size_t(p.row)], 74, 250 + p.row * 102, 640, 82, 42, p.question.empty());
            Table(p.lines, 82, 760, 680, 240);
        } else Circle(p.place);
        if (!p.remark.empty()) c_.Text(kBold, 54, 430, 322, p.remark, rally::kRed);
        if (p.kind == Kind::kResults) Table(p.lines, 82, 612, 680, 420);
        if (p.kind == Kind::kBonus) Money(p);
        if (!p.news.empty()) {
            const double w = Board::Width(kBold, 50, p.news) + 90;
            c_.Plate(960 - w / 2, 600, w, 84, rally::kYellow, 5, 9), c_.Text(kBold, 50, 960, 659, p.news, rally::kDark, 1, rally::kLean);
        }
        // At the bottom: in the middle of the bonus, at the right of the others.
        const size_t n = p.buttons.size();
        const bool middle = p.kind == Kind::kBonus;
        const double w = p.kind == Kind::kMenu ? 300 : n > 1 ? 420 : 350, h = 98, y = middle ? 890 : 942, all = double(n) * w + (double(n) - 1) * 50, left = middle ? 960 - all / 2 : 1862 - all;
        if (!p.question.empty()) {
            const double q = Board::Width(kBold, 50, p.question) + 84, x = middle ? 960 - q / 2 : left - q - 50, qy = middle ? 768 : y + 11;
            c_.Slab(x, qy, q, 76, rally::kDark), c_.Text(kBold, 50, x + q / 2, qy + 55, p.question, rally::kWhite, 1, rally::kLean);
        }
        for (size_t i = 0; i < n; i++) Button(p.buttons[i], left + double(i) * (w + 50), y, w, h, 50, int(i) == p.button);
    }
};
} // namespace gt2game

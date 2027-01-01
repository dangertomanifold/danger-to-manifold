#include "event_card.h"

#include <cstdlib>

#include "gt2formats/track.h"
#include "gt2formats/units.h"
#include "page_canvas.h"
#include "race_options.h"

namespace gt2game {
using namespace page;
namespace {
std::string Fit(const font::Font& f, std::string s, int width) {
    s = gt2::lang::Tr(s);
    if (Canvas::Width(f, s) <= width) return s;
    while (!s.empty() && (Canvas::Width(f, s + "...") > width || (uint8_t(s.back()) & 0x80))) s.pop_back();
    while (!s.empty() && s.back() == ' ') s.pop_back();
    return s + "...";
}
void Field(Canvas& c, int x, int y, int w, int h, std::string_view name) { // a dark field with its name on an orange band
    c.Round(x, y, w, h, 10, Grey(18)), c.Round(x, y, w, h, 10, Grey(70), 1.5);
    for (int j = 0; j < 28; j++)
        for (int i = 0; i < w - 16; i++) c.Blend(x + 8 + i, y + 8 + j, Rgb(46, 112, 210), std::pow(1 - double(i) / (w - 16), .8));
    c.Text(font::kSmall, x + 20, y + 9, name, Grey(255));
}
std::string Hp(int ps) { return std::to_string(gt2::DisplayPower(ps)) + " " + gt2::PowerWord(); }
} // namespace

// The course from above, turned so that its longer side fills the wider field.
void DrawCourse(Canvas& c, const EventCardInfo& info, int x, int y, int w, int h, double size) {
    if (info.line.size() < 3) { c.Text(font::kSmall, x + w / 2, y + h / 2 - 14, "No map of this course", kDim, 1); return; }
    auto line = info.line;
    const auto span = [&](int k) {
        float low = line[0][size_t(k)], high = low;
        for (const auto& p : line) low = std::min(low, p[size_t(k)]), high = std::max(high, p[size_t(k)]);
        return std::array<float, 2>{low, high};
    };
    if (span(1)[1] - span(1)[0] > (span(0)[1] - span(0)[0]) * 1.15f)
        for (auto& p : line) p = {p[1], -p[0]};
    const auto a = span(0), b = span(1);
    const double k = std::min(w / std::max(1.0, double(a[1] - a[0])), h / std::max(1.0, double(b[1] - b[0])));
    const auto at = [&](size_t i) {
        const auto& p = line[i % line.size()];
        return std::array<double, 2>{x + w / 2.0 + (p[0] - (a[0] + a[1]) / 2) * k, y + h / 2.0 - (p[1] - (b[0] + b[1]) / 2) * k};
    };
    const size_t n = line.size() - (info.ring ? 0 : 1);
    for (int pass = 0; pass < 3; pass++)
        for (size_t i = 0; i < n; i++) {
            const auto p = at(i), q = at(i + 1);
            const double low = pass ? 0 : 5 * size;
            c.Line(p[0], p[1] + low, q[0], q[1] + low, pass == 0 ? Rgb(12, 34, 64) : pass == 1 ? kMain : Grey(255), (pass == 2 ? 2.4 : 9) * size);
        }
    // The start: a mark across the road and the way they drive.
    const auto p = at(info.mark);
    size_t next = 1;
    auto q = at(info.mark + next);
    while (next + 1 < line.size() && std::hypot(q[0] - p[0], q[1] - p[1]) < 14 * size) q = at(info.mark + ++next);
    const double d = std::max(1e-6, std::hypot(q[0] - p[0], q[1] - p[1])), dx = (q[0] - p[0]) / d, dy = (q[1] - p[1]) / d;
    const double across = 13 * size;
    c.Line(p[0] - dy * across, p[1] + dx * across, p[0] + dy * across, p[1] - dx * across, kBack, 9 * size), c.Line(p[0] - dy * across, p[1] + dx * across, p[0] + dy * across, p[1] - dx * across, Grey(255), 5 * size);
    if (size < .8) return; // no room for the arrow
    const double side = p[1] - 24 > y ? (dx >= 0 ? 1 : -1) : (dx >= 0 ? -1 : 1); // the arrow stands above the road where there is room
    const double ax = p[0] + dy * 24 * side, ay = p[1] - dx * 24 * side;
    c.Line(ax, ay, ax + dx * 26, ay + dy * 26, Grey(255), 3);
    for (int s : {-1, 1}) c.Line(ax + dx * 28, ay + dy * 28, ax + dx * 17 + dy * 8 * s, ay + dy * 17 - dx * 8 * s, Grey(255), 3);
}

bool OldRaceMenu() {
    static const bool old = std::getenv("GT2_OLD_RACE_MENU") != nullptr;
    return old;
}

void SetCourse(EventCardInfo& info, const gt2::Track& track, int64_t mark) {
    info.line.clear(), info.lapKm = track.courseLength / 65536.0 / 1000, info.ring = false, info.mark = 0;
    const int64_t length = std::max<int64_t>(track.courseLength, 1);
    const auto forward = [&](int64_t from, int64_t to) { return ((to - from) % length + length) % length; };
    size_t at = 0, segment = 0;
    double part = -1; // of the way from the point `segment` to the next one
    for (size_t k = 0; k < track.chunks.size(); k++) { // along the course; a road beside it (the pits) has no place in this chain
        const auto& chunk = track.chunks[at];
        info.line.push_back({float(chunk.origin[0] / 65536.0), float(-chunk.origin[2] / 65536.0)});
        if (chunk.next < track.chunks.size() && part < 0)
            if (const int64_t span = forward(chunk.distance, track.chunks[chunk.next].distance), to = forward(chunk.distance, mark); to < span) segment = k, part = double(to) / double(span);
        if (chunk.next == 0) { info.ring = true; break; }
        if (chunk.next >= track.chunks.size() || chunk.next == at) break;
        at = chunk.next;
    }
    if (info.line.size() > 1) { // the ends of a road from one place to another do not meet
        const auto& a = info.line.front();
        const auto& b = info.line.back();
        info.ring = std::hypot(a[0] - b[0], a[1] - b[1]) < 150;
        const size_t next = segment + 1;
        if (next == info.line.size() && !info.ring) part = 0; // an open road has no way from its end to its start
        const auto p = info.line[segment], q = info.line[next % info.line.size()];
        if (part > .98) info.mark = next % info.line.size();
        else if (part < .02) info.mark = segment;
        else info.line.insert(info.line.begin() + std::ptrdiff_t(next), {float(p[0] + (q[0] - p[0]) * part), float(p[1] + (q[1] - p[1]) * part)}), info.mark = next;
    }
}

EventCard EventCardOf(const EventCardInfo& info, const gt2::screens::EventMenuView& view, int rivals) {
    return {info, view.rowEnabled, view.list.selection, rivals, view.dialog, view.dialog == 1 ? view.exitBar.cursor : view.dialog == 2 ? view.transmissionBar.cursor : 0};
}

double EventCardFade(const gt2::screens::EventMenuView& view) {
    const auto& b = view.course.band;
    const int k = b.anim >= 0 ? b.anim : b.anim < -1 ? ~b.anim : 0;
    return b.steps ? std::clamp(double(k) / b.steps, 0.0, 1.0) : 1.0;
}

std::vector<uint32_t> DrawEventCard(const EventCard& card) {
    using namespace gt2::screens;
    const EventCardInfo& s = card.info;
    Canvas c;
    for (int y = 0; y < Canvas::H; y++) // black, with the menus' orange light behind the course
        for (int x = 0; x < Canvas::W; x++) {
            const double light = std::max(0.0, 1 - std::hypot((x - 650) / 620.0, (y - 250) / 330.0));
            uint32_t p = Mix(Grey(6), Rgb(24, 66, 130), light * light * .5);
            if (x % 20 == 0 || y % 20 == 0) p = Mix(p, Grey(255), .035);
            c.px[size_t(y) * Canvas::W + size_t(x)] = p;
        }
    const bool series = s.races > 1;
    Header(c, series ? "Championship" : "Single Race", series ? Format("Race %d of %d", s.race + 1, s.races) : "", -1);

    // Left: the rows, in the order the pad walks them; the race itself stands out.
    constexpr const char* kNames[] = {"Replay", "Test Run", "Settings", "Save Replay", "Start Race", "Exit"};
    constexpr int kTop[] = {104, 166, 228, 290, 372, 474}, kX = 40, kW = 366;
    for (int row = 0; row < 6; row++) {
        const bool on = row == card.selected, big = row == kEventStartRace, live = card.rows[size_t(row)];
        const int y = kTop[row], h = big ? 80 : 52;
        for (int j = 0; j < h; j++) {
            const uint32_t bar = on ? Mix(kMain, Rgb(24, 66, 130), double(j) / h) : big ? Mix(Rgb(30, 70, 130), Rgb(14, 36, 72), double(j) / h) : live ? Mix(Grey(78), Grey(46), double(j) / h) : Grey(26);
            c.Box(kX, y + j, kW, 1, bar);
        }
        c.Box(kX, y, kW, 1, on ? Rgb(170, 208, 255) : live ? Grey(112) : Grey(44)), c.Box(kX, y, 5, h, on ? Grey(255) : live ? kMain : Grey(60));
        const auto& f = big ? font::kLarge : font::kMedium;
        c.Text(f, kX + 24, y + (h - f.height) / 2, kNames[row], live ? on || big ? Grey(255) : kText : Grey(92));
        if (on) c.cursor[0] = kX + kW - 34, c.cursor[1] = y + h / 2 - 4;
    }

    // How good the opponents are: left and right, wherever the menu's light stands.
    if (card.rivals >= 0) {
        Field(c, kX, 548, kW, 102, "RIVALS' LEVEL");
        for (int k = 0; k < 3; k++) {
            const int x = kX + 14 + k * 114;
            const bool on = k == card.rivals;
            c.Round(x, 596, 108, 40, 20, on ? kMain : Grey(44));
            c.Text(font::kSmall, x + 54, 596 + (40 - font::kSmall.height) / 2, kCpuLevels[k], on ? Grey(16) : kDim, 1);
        }
    }

    // The course.
    constexpr int left = 440, mid = 850, right = 1240;
    Field(c, left, 92, mid - left - 14, 400, "COURSE");
    c.Text(Canvas::Width(font::kMedium, s.course) > mid - left - 50 ? font::kSmall : font::kMedium, left + 20, 134, Fit(font::kSmall, s.course, mid - left - 50), kText);
    DrawCourse(c, s, left + 44, 198, mid - left - 14 - 88, 196);
    const auto fact = [&](int x, int y, const char* name, const std::string& value, int align = 0) {
        c.Text(font::kSmall, x, y, name, kDim, align), c.Text(font::kMedium, x, y + 26, value, kText, align);
    };
    fact(left + 20, 418, "Laps", s.laps ? std::to_string(s.laps) : "-");
    fact((left + mid - 14) / 2, 418, "One lap", Format("%.2f km", s.lapKm), 1);
    fact(mid - 34, 418, "Distance", Format("%.1f km", s.lapKm * s.laps), 2);

    // The field: the player's car lit, the others by their power.
    Field(c, mid, 92, right - mid, 400, "CARS");
    int most = 1;
    for (const auto& e : s.field) most = std::max(most, e.power);
    const int count = int(std::min<size_t>(s.field.size(), 6)), step = 58;
    for (int i = 0; i < count; i++) {
        const auto& e = s.field[size_t(i)];
        const int y = 136 + i * step;
        const std::string hp = e.power > 0 ? Hp(e.power) : "";
        const int room = right - mid - 60 - Canvas::Width(font::kSmall, hp);
        c.Text(font::kSmall, mid + 20, y, Fit(font::kSmall, e.name, room), i ? kText : kMain), c.Text(font::kSmall, right - 20, y, hp, i ? kDim : kMain, 2);
        c.Box(mid + 20, y + 33, right - mid - 40, 6, Grey(44)), c.Box(mid + 20, y + 33, (right - mid - 40) * std::max(0, e.power) / most, 6, i ? Grey(130) : kMain);
    }
    if (s.field.size() > 6) c.Text(font::kSmall, right - 20, 101, Format("%d cars", int(s.field.size())), kText, 2);

    // Below: the player's car, the prizes.
    Field(c, left, 506, mid - left - 14, 144, "YOUR CAR");
    if (!s.field.empty()) {
        static constexpr const char* kDrives[] = {"FR", "FF", "4WD", "MR", "RR"};
        const std::string& name = s.field[0].name;
        const bool wide = Canvas::Width(font::kMedium, name) > mid - left - 50;
        c.Text(wide ? font::kSmall : font::kMedium, left + 20, wide ? 552 : 547, Fit(wide ? font::kSmall : font::kMedium, name, mid - left - 50), kText);
        c.Text(font::kSmall, left + 20, 588, Hp(s.field[0].power) + "     " + gt2::WeightText(s.mass) + "     " + kDrives[std::clamp(s.drive, 0, 4)], kDim);
        if (s.powerLimit > 0) c.Text(font::kSmall, left + 20, 616, "Power limit " + Hp(s.powerLimit), kWarn);
    }
    Field(c, mid, 506, right - mid, 144, series ? "PRIZES OF THIS RACE" : "PRIZES");
    for (int i = 0; i < 6; i++) {
        const int x = mid + 20 + i / 3 * 190, y = 546 + i % 3 * 32;
        static constexpr uint32_t kMedals[] = {Rgb(248, 200, 60), Rgb(200, 206, 214), Rgb(206, 128, 66)};
        c.Text(font::kSmall, x, y, std::to_string(i + 1), i < 3 ? kMedals[i] : kDim);
        c.Text(font::kSmall, x + 160, y, "$" + Thousands(s.prizes[size_t(i)]), i ? kText : Grey(255), 2);
    }

    if (card.dialog) {
        for (uint32_t& p : c.px) p = Mix(p, Grey(0), .62);
        constexpr int x = 430, y = 270;
        Panel(c, x, y, 420, 176, true);
        c.Text(font::kMedium, x + 210, y + 16, card.dialog == 1 ? "Leave this race?" : "Transmission", kText, 1);
        c.cursor[0] = -1;
        const char* const words[2][2] = {{"Yes", "No"}, {"Automatic", "Manual"}};
        for (int k = 0; k < 2; k++) Pill(c, x + 24 + k * 192, y + 92, 180, 52, words[card.dialog == 1 ? 0 : 1][k], (card.choice != 0) == (k == 1));
        Footer(c, card.dialog == 1 ? "{S} Choose     {A} Select     {X} Back" : "{S} Choose     {A} Start     {X} Back");
    } else Footer(c, card.rivals >= 0 ? "{U} Menu     {S} Rivals     {A} Select" : "{U} Menu     {A} Select");
    return std::move(c.px);
}
} // namespace gt2game

#include "car_sheet.h"

#include <algorithm>
#include <cmath>

#include "game/career/tuning.h"
#include "garage_room.h"
#include "gt2formats/car_families.h"
#include "gt2formats/car_info.h"
#include "gt2formats/car_stories.h"
#include "gt2formats/car_versions.h"
#include "gt2formats/gtmode_tables.h"
#include "gt2formats/units.h"
#include "page_canvas.h"

namespace gt2game {
using namespace gt2;
using namespace page;

namespace {
#include "car_sheet_studio.inc"

constexpr const char* kDrives[] = {"FR", "FF", "4WD", "MR", "RR"};
constexpr int kStoryX = 40, kStoryY = 498, kStoryW = 804, kStoryH = 156, kIn = 20;
constexpr int kSideX = 868, kSideW = 372, kDataY = 72, kDataH = 414;
constexpr uint32_t kMine = Rgb(78, 156, 255);

std::string Shorten(const font::Font& f, std::string s, int width) {
    s = gt2::lang::Tr(s);
    if (Canvas::Width(f, s) <= width) return s;
    while (!s.empty() && Canvas::Width(f, s + "...") > width) {
        s.pop_back();
        while (!s.empty() && (uint8_t(s.back()) & 0xC0) == 0x80) s.pop_back();
    }
    while (!s.empty() && s.back() == ' ') s.pop_back();
    return s + "...";
}

void Glass(Canvas& c, int x, int y, int w, int h, double dark) {
    constexpr double r = 14;
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
            const double dx = std::max({r - i - .5, i + .5 - (w - r), 0.0}), dy = std::max({r - j - .5, j + .5 - (h - r), 0.0});
            c.Blend(x + i, y + j, Rgb(8, 9, 11), dark * std::clamp(r - std::hypot(dx, dy) + .5, 0.0, 1.0));
        }
    c.Round(x, y, w, h, r, kMainDark, 2);
}

uint32_t Chip(uint16_t v) {
    const auto wide = [](int k) { return k << 3 | k >> 2; };
    return Rgb(wide(v & 31), wide(v >> 5 & 31), wide(v >> 10 & 31));
}

// Power over the revs, filled for the factory's engine; the torque or the player's own engine as a second line.
void Curve(Canvas& c, const CarSheet& s, int x, int y, int w, int h) {
    const auto& stock = s.factory.curve;
    if (stock.size() < 2) return;
    const auto* own = s.mine && s.mine->curve.size() > 1 ? &s.mine->curve : nullptr;
    const int from = std::min(stock.front()[0], own ? own->front()[0] : stock.front()[0]), to = std::max(stock.back()[0], own ? own->back()[0] : 0);
    int power = 1, torque = 1;
    for (const auto* k : {&stock, own})
        if (k) for (const auto& p : *k) power = std::max(power, p[1]), torque = std::max(torque, p[2]);
    const auto at = [&](double rpm) { return x + (rpm - from) * w / std::max(1, to - from); };
    const auto up = [&](double v, int top) { return y + h - v * (h - 6) / top; };
    for (int rpm = (from + 999) / 1000 * 1000; rpm <= to; rpm += 1000) {
        const int gx = int(at(rpm));
        for (int j = y; j < y + h; j += 4) c.Blend(gx, j, Grey(90), .8);
        const bool label = to <= 9000 ? true : rpm % 2000 == 0;
        if (label && gx > x + 6 && gx < x + w - 6) c.Text(font::kSmall, gx, y + h + 1, std::to_string(rpm / 1000), Grey(120), 1);
    }
    const auto value = [](const std::vector<std::array<int, 3>>& k, double rpm, int what) {
        for (size_t i = 1; i < k.size(); i++)
            if (rpm <= k[i][0]) return k[i - 1][size_t(what)] + (rpm - k[i - 1][0]) * (k[i][size_t(what)] - k[i - 1][size_t(what)]) / std::max(1, k[i][0] - k[i - 1][0]);
        return double(k.back()[size_t(what)]);
    };
    const auto fill = [&](const std::vector<std::array<int, 3>>& k, uint32_t colour, double strength) {
        for (int px = int(at(k.front()[0])); px <= int(at(k.back()[0])); px++) {
            const double top = up(value(k, from + double(px - x) * (to - from) / w, 1), power);
            for (int j = int(top); j < y + h; j++) c.Blend(px, j, colour, strength * (1 - .75 * (j - top) / std::max(1.0, y + h - top)));
        }
    };
    const auto line = [&](const std::vector<std::array<int, 3>>& k, int what, int top, uint32_t colour, double wide) {
        for (size_t i = 1; i < k.size(); i++) c.Line(at(k[i - 1][0]), up(k[i - 1][size_t(what)], top), at(k[i][0]), up(k[i][size_t(what)], top), colour, wide);
    };
    if (own) fill(*own, kMine, .42), line(*own, 1, power, kMine, 3), line(stock, 1, power, Grey(205), 2.4);
    else fill(stock, kMain, .45), line(stock, 2, torque, kSteel, 2.4), line(stock, 1, power, kMain, 3);
    c.Box(x, y + h, w, 2, Grey(110));
}

std::string Engine(std::string layout, const std::string& valves) { // "I6", "Boxer4", "Rotar2" of the tables
    const size_t n = layout.find_first_of("0123456789");
    const std::string kind = layout.substr(0, n), count = n == layout.npos ? "" : layout.substr(n);
    if (kind == "I" || kind == "L") layout = "inline-" + count;
    else if (kind == "Boxer" || kind == "H" || kind == "F") layout = "flat-" + count;
    else if (kind.starts_with("Rot")) return count + "-rotor rotary";
    return valves.empty() || valves == "-" ? layout : valves + " " + layout;
}
} // namespace

std::optional<CarFigures> FiguresOf(const career::CareerData& data, const CarConfig& config, const CarTexts* texts) {
    try {
        const auto& t = data.tables;
        sim::CarParams record{};
        uint8_t figures[0x200]{};
        CarConfig built = config;
        career::BuildMenuRecord(t, built, record);
        career::CarPowerFigures(record, figures);
        const auto u16 = [](const auto& r, size_t o) { return int(r[o] | r[o + 1] << 8); };
        const auto nm = [](int v) { return int(std::lround(v * .980665)); }; // tenths of kgm
        CarFigures f;
        f.power = u16(figures, 0), f.powerRpm = u16(figures, 2), f.torque = nm(u16(figures, 4)), f.torqueRpm = u16(figures, 6);
        f.mass = record.weightKg, f.gears = record.gearCount, f.drive = std::clamp<int>(record.driveType, 0, 4);
        for (int i = 0; i < std::min(u16(figures, 0x0A), 16); i++) f.curve.push_back({u16(figures, 0x0C + size_t(i) * 2), u16(figures, 0x2C + size_t(i) * 2), nm(u16(figures, 0x4C + size_t(i) * 2))});
        const auto chassis = t.Row(3, config.chassis), engine = t.Row(6, config.engine);
        f.length = u16(chassis, 8), f.width = u16(chassis, 0xA), f.height = t.RowAs<RacingModifyRow>(5, config.racingModify).width;
        f.cc = u16(engine, 0x2C), f.rotors = f.cc >> 13, f.cc &= f.rotors ? 0x1FFF : 0xFFFF;
        const auto text = [&](int id) {
            std::string out;
            if (texts && size_t(id) < texts->size()) for (const char16_t ch : (*texts)[size_t(id)]) if (ch >= ' ' && ch < 127) out += char(ch);
            return out;
        };
        const std::string air = text(u16(engine, 8));
        f.engine = Engine(text(u16(engine, 4)), text(u16(engine, 6)));
        f.air = air == "NA" || air == "-" ? "Natural" : air == "TURBO" || air == "TUBRO" ? "Turbo" : air == "SuperCharger" || air == "MA" ? "Supercharger" : air == "MA+TURBO" ? "Twincharged" : air; // MA: a mechanical one
        if (const auto* known = EngineFactsOf(uint32_t(u16(engine, 0)) | uint32_t(u16(engine, 2)) << 16)) {
            f.cc = known->cc, f.rotors = known->rotors;
            if (!known->engine.empty()) f.engine = known->engine;
        }
        return f;
    } catch (const std::exception&) {
        return std::nullopt; // a part the tables do not have
    }
}

std::string_view StoryOf(uint32_t id, std::string_view name) {
    const auto own = CarStory(UnpackCarId(id));
    return own.empty() ? CarFamilyStory(name) : own;
}

std::vector<std::string> SheetStory(std::string_view story) {
    story = gt2::lang::Tr(story);
    std::vector<std::string> lines;
    std::string line;
    for (size_t at = 0; at < story.size();) {
        const size_t end = std::min(story.find(' ', at), story.size());
        const std::string word(story.substr(at, end - at));
        if (!line.empty() && Canvas::Width(font::kSmall, line + " " + word) > kStoryW - 2 * kIn) lines.push_back(std::move(line)), line.clear();
        line += (line.empty() ? "" : " ") + word;
        at = end + 1;
    }
    if (!line.empty()) lines.push_back(std::move(line));
    return lines;
}

std::vector<uint32_t> DrawCarSheet(const CarSheet& s) {
    static const garage_room::Car studio = garage_room::Relit(garage_room::Decode(kStudioPng, kStudioBytes, 0xFF000000u));
    Canvas c;
    c.px = studio.pixels;
    c.money = s.money;
    const auto &small = font::kSmall, &medium = font::kMedium, &large = font::kLarge;
    for (int y = 0; y < 110; y++) // the name stands on a darker wall
        for (int x = 0; x < 860; x++) c.Blend(x, y, kBack, .62 * std::min(1.0, (110 - y) / 40.0) * std::min(1.0, (860 - x) / 260.0));
    for (int y = 640; y < Canvas::H; y++)
        for (int x = 0; x < Canvas::W; x++) c.Blend(x, y, kBack, .85 * std::min(1.0, (y - 640) / 30.0));

    // Its name, and where we are.
    c.Box(40, 18, 5, 74, kMain);
    c.Text(small, 58, 13, Capitals(s.make), kMain);
    if (s.gt4) {
        const int x = 58 + Canvas::Width(small, Capitals(s.make)) + 14;
        c.Round(x, 18, 46, 20, 5, Rgb(40, 110, 220)), c.Text(small, x + 23, 15, "GT4", Grey(250), 1);
    }
    const auto& f = Canvas::Width(large, s.name) <= 760 ? large : medium;
    c.Text(f, 57, 66 - f.height / 2, Shorten(f, s.name, 770), kText);
    const std::string tag = Capitals(s.place), year = s.year ? std::to_string(s.year) : "";
    const int red = Canvas::W - Canvas::Width(small, tag) - 60;
    if (!year.empty()) {
        const int x = red - Canvas::Width(small, year) - 40;
        c.Round(x, 15, red - x + 30, 32, 16, Grey(100)), c.Text(small, x + 20, 18, year, kText);
    }
    c.Round(red - 3, 12, 400, 38, 19, kBack), c.Round(red, 15, 400, 32, 16, kTag), c.Text(small, red + 20, 18, tag, kText);

    // The data.
    const CarFigures &a = s.factory, &b = s.mine ? *s.mine : s.factory;
    Glass(c, kSideX, kDataY, kSideW, kDataH, .8);
    const int left = kSideX + kIn, right = kSideX + kSideW - kIn;
    int y = kDataY + 10;
    const auto load = [](const CarFigures& k) { return Format("%.1f ", LoadShown(k.mass, k.power)) + WeightWord(); };
    const auto rule = [&] { c.Box(left, y + 27, right - left, 1, Grey(46)); };
    const auto row = [&](const char* what, const std::string& value) {
        c.Text(small, left, y, what, kDim), c.Text(small, right, y, Shorten(small, value, right - left - Canvas::Width(small, what) - 12), kText, 2);
        rule(), y += 29;
    };
    const std::string power = std::to_string(DisplayPower(a.power)) + " " + PowerWord(), torque = std::to_string(DisplayTorque(a.torque)) + " " + TorqueWord();
    std::string size = a.cc ? Thousands(a.cc) + " cc" : "-";
    if (a.rotors) size = std::to_string(a.cc) + " x " + std::to_string(a.rotors) + " cc";
    if (s.mine) {
        const int middle = right - 104;
        const auto pair = [&](const char* what, const std::string& stock, const std::string& own) {
            c.Text(small, left, y, what, kDim), c.Text(small, middle, y, stock, Grey(205), 2), c.Text(small, right, y, own, stock == own ? Grey(205) : kMine, 2);
            rule(), y += 29;
        };
        c.Text(small, middle, y, "Factory", Grey(150), 2), c.Text(small, right, y, "Yours", kMine, 2);
        c.Box(left, y + 27, right - left, 2, kMain), y += 32;
        pair("Power", power, std::to_string(DisplayPower(b.power)) + " " + PowerWord());
        pair("Torque", torque, std::to_string(DisplayTorque(b.torque)) + " " + TorqueWord());
        pair("Weight", WeightText(a.mass), WeightText(b.mass));
        pair((std::string("Weight / ") + PowerWord()).c_str(), load(a), load(b));
        if (s.turnedBack) c.Round(right - Canvas::Width(small, Thousands(s.km) + " km") - 16, y + 9, 8, 8, 4, Rgb(255, 48, 30));
        row("Mileage", Thousands(s.km) + " km");
        row("Best 1/4 mile", s.quarterMs ? Format("%.3f s", s.quarterMs / 1000.0) : "not driven yet");
        row("Engine", a.engine.empty() ? size : size + "  " + a.engine);
        row("Drive", std::string(kDrives[a.drive]) + (b.gears ? "  " + std::to_string(b.gears) + "-speed" : ""));
    } else {
        row("Power", power + " / " + Thousands(a.powerRpm) + " rpm");
        row("Torque", torque + " / " + Thousands(a.torqueRpm) + " rpm");
        row("Displacement", size);
        if (!a.engine.empty()) row("Engine", a.engine);
        if (!a.air.empty()) row("Aspiration", a.air);
        row("Drive", kDrives[a.drive]);
        row("Gearbox", a.gears ? std::to_string(a.gears) + "-speed" : "Racing");
        row("Weight", WeightText(a.mass));
        row((std::string("Weight / ") + PowerWord()).c_str(), load(a));
    }
    y += 6;
    const uint32_t first = s.mine ? Grey(205) : kMain, second = s.mine ? kMine : kSteel;
    c.Box(left, y + 12, 16, 4, first), c.Text(small, left + 22, y, s.mine ? "Factory" : "Power", kDim);
    const int key = left + 34 + Canvas::Width(small, s.mine ? "Factory" : "Power");
    c.Box(key, y + 12, 16, 4, second), c.Text(small, key + 22, y, s.mine ? "Yours" : "Torque", kDim);
    c.Text(small, right, y, "x 1,000 rpm", Grey(120), 2);
    y += 28;
    Curve(c, s, left, y, right - left, kDataY + kDataH - 30 - y);

    // A few lines about it.
    Glass(c, kStoryX, kStoryY, kStoryW, kStoryH, .8);
    auto lines = SheetStory(StoryOf(s.id, s.whole));
    if (lines.empty()) { // its data in words
        std::string words = "A " + (s.year ? std::to_string(s.year) + " " : std::string()) + "car by " + s.make + ". ";
        words += std::string("It has ") + (a.drive == 0 ? "its engine in front and drives the rear wheels" : a.drive == 1 ? "front-wheel drive" : a.drive == 2 ? "four-wheel drive" : a.drive == 3 ? "its engine in the middle" : "its engine behind the rear axle") + ".";
        lines = SheetStory(words);
    }
    for (size_t i = 0; i < std::min(lines.size(), kSheetLines); i++) c.Text(small, kStoryX + kIn, kStoryY + (kStoryH - int(std::min(lines.size(), kSheetLines)) * 27) / 2 + int(i) * 27, lines[i], kText);

    // The colours and the money.
    Glass(c, kSideX, kStoryY, kSideW, kStoryH, .8);
    const int paints = int(s.chips.size());
    if (!s.message.empty()) {
        std::string line; // two lines at most
        int at = kStoryY + 9;
        std::string_view rest = s.message;
        while (!rest.empty()) {
            const size_t end = std::min(rest.find(' '), rest.size());
            const std::string word(rest.substr(0, end));
            rest.remove_prefix(std::min(rest.size(), end + 1));
            if (!line.empty() && Canvas::Width(small, line + " " + word) > right - left) c.Text(small, left, at, line, s.messageColour), at += 27, line.clear();
            line += (line.empty() ? "" : " ") + word;
        }
        c.Text(small, left, at, line, s.messageColour);
    } else {
        if (paints) {
            const int step = std::min(34, (right - left + 6) / paints), w = step - std::min(6, step / 4 + 1);
            for (int i = 0; i < paints; i++) {
                const int x = left + i * step;
                c.Round(x, kStoryY + 15, w, 20, 5, Chip(s.chips[size_t(i)])), c.Round(x, kStoryY + 15, w, 20, 5, Grey(130), 1);
                if (i == s.paint && paints > 1) c.Round(x - 4, kStoryY + 11, w + 8, 28, 8, kMain, 3);
            }
        }
        const int room = right - left;
        c.Text(small, left, kStoryY + 42, Shorten(small, s.paintName, room), Grey(200));
    }
    if (s.mine) {
        c.Box(left, kStoryY + 76, right - left, 1, Grey(60));
        c.Text(small, left, kStoryY + 84, "New", kDim), c.Text(small, right, kStoryY + 84, "$" + Thousands(s.price), Grey(205), 2);
        c.Text(small, left, kStoryY + 114, "Yours is worth", kDim), c.Text(small, right, kStoryY + 114, "$" + Thousands(s.worth), kGood, 2);
    } else {
        const int cy = kStoryY + 108, cx = right - 32;
        c.Arc(cx, cy, 31, 38, -181, 60, kMain), c.Arc(cx, cy, 31, 38, 120, 181, kMain);
        c.Text(medium, cx + 2, cy - 19, "BUY", kText, 1);
        c.Line(left, cy + 30, cx - 58, cy + 30, kMain, 3), c.Line(cx - 58, cy + 30, cx - 34, cy + 12, kMain, 3), c.Line(left, cy + 30, left, cy - 2, kMain, 3);
        c.Arc(left + 24, cy + 8, 0, 15, -181, 181, kMain), c.Text(small, left + 24, cy - 5, "$", Grey(16), 1);
        c.Text(medium, cx - 60, cy - 12, Thousands(s.price), s.afford ? kText : kBad, 2);
        if (s.message.empty()) c.Text(small, left, cy - 36, s.used ? "Used, new $" + Thousands(s.newPrice) : s.owned ? s.owned == 1 ? "One is in your garage" : std::to_string(s.owned) + " are in your garage" : "", s.used ? kDim : kGood);
    }
    Footer(c, s.hints);
    return std::move(c.px);
}

} // namespace gt2game

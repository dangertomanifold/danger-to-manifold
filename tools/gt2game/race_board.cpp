#include "race_board.h"

#include <cstring>
#include <set>

#include "game/career/championship.h"
#include "game/career/events.h"
#include "game/menu/menu_runtime.h"
#include "gt2formats/car_info.h"
#include "gt2formats/gt_menu.h"
#include "gt2formats/gt_menu_images.h"
#include "gt2formats/licence_pages.h"
#include "gt2formats/track.h"
#include "gt2formats/units.h"
#include "gt2vfs/gtfs.h"
#include "page_canvas.h"

namespace gt2game {
using namespace page;
namespace rp = gt2::race_page;
namespace {
const font::Font &S = font::kSmall, &M = font::kMedium;
std::string Fit(const font::Font& f, std::string s, int width) {
    s = gt2::lang::Tr(s);
    if (Canvas::Width(f, s) <= width) return s;
    while (!s.empty() && (Canvas::Width(f, s + "...") > width || (uint8_t(s.back()) & 0x80))) s.pop_back();
    while (!s.empty() && s.back() == ' ') s.pop_back();
    return s + "...";
}
std::string Hp(int ps) { return std::to_string(gt2::DisplayPower(ps)) + " " + gt2::PowerWord(); }
std::string Dollars(int v) { return "$" + Thousands(v); }
void Card(Canvas& c, const rp::Box& b) {
    c.Round(b.x, b.y, b.w, b.h, 10, Grey(20)), c.Round(b.x, b.y, b.w, b.h, 10, Grey(66), 1.5);
}
const std::string kGate = "*";
constexpr const char* kLicences[] = {"S", "IA", "IB", "IC", "A", "B"};
constexpr uint32_t kLicenceInk[] = {Rgb(150, 150, 160), Rgb(170, 40, 50), Rgb(214, 124, 10), Rgb(24, 130, 60), Rgb(196, 20, 26), Rgb(28, 40, 170)};
int Licence(Canvas& c, int x, int y, int licence, bool wide) { // the licence asked for, on its colour; returns its width
    const std::string text = licence < 0 ? (wide ? "No license" : std::string(gt2::lang::TrAs("badge:", "Free"))) : wide ? std::string(kLicences[licence]) + " license" : kLicences[licence];
    const int w = wide ? Canvas::Width(S, text) + 20 : 56; // the small ones stand side by side
    c.Round(x, y, w, 28, 6, licence < 0 ? Grey(70) : kLicenceInk[licence]);
    c.Text(S, x + w / 2, y + 1, text, licence < 0 ? kText : Grey(255), 1);
    return w;
}
constexpr uint32_t kMedals[] = {Rgb(248, 200, 60), Rgb(200, 206, 214), Rgb(206, 128, 66)};
void Place(Canvas& c, int cx, int cy, int r, int place) { // the best place so far: a medal, a number, or an empty ring
    if (place >= 1 && place <= 3) {
        c.Arc(cx, cy, 0, r, -181, 181, kMedals[place - 1]), c.Arc(cx, cy, r - 3, r - 1.5, -181, 181, Mix(kMedals[place - 1], Grey(0), .35));
        c.Text(S, cx, cy - 14, std::to_string(place), Grey(20), 1);
    } else {
        c.Arc(cx, cy, r - 2, r, -181, 181, Grey(place ? 130 : 74));
        if (place > 0) c.Text(S, cx, cy - 14, std::to_string(place), kText, 1);
    }
}
std::pair<std::string, uint32_t> EntryWords(int entry, const RaceFacts& f) {
    switch (entry) {
    case 1: return {"Your car can enter", kGood};
    case -1: return {"You have no car", kDim};
    case -2: return {"Your car needs dirt tires", kWarn};
    case -3: if (f.licence < 0) return {"You need a license", kWarn}; return {std::string("You need the ") + (f.licence >= 0 ? kLicences[f.licence] : "") + " license", kWarn};
    case -7: return {"Your car has too much power", kWarn};
    case -9: case -10: return {"Win the other series first", kWarn};
    default: return {"Your car cannot enter", kDim};
    }
}
void Button(Canvas& c, int x, int y, int w, int h, std::string_view text, bool strong) {
    for (int j = 0; j < h; j++) c.Box(x, y + j, w, 1, strong ? Mix(Rgb(30, 70, 130), Rgb(14, 36, 72), double(j) / h) : Mix(Grey(78), Grey(46), double(j) / h));
    c.Box(x, y, w, 1, strong ? Rgb(90, 150, 230) : Grey(112)), c.Box(x, y, 4, h, kMain);
    c.Text(strong ? M : S, x + w / 2 + 2, y + (h - (strong ? M : S).height) / 2, text, Grey(255), 1);
}
void Prizes(Canvas& c, int x, int y, int step, const std::array<int, 6>& prizes, int column) {
    for (int i = 0; i < 6; i++) {
        const int px = x + i / 3 * (column + 26), py = y + i % 3 * step;
        c.Text(S, px, py, std::to_string(i + 1), i < 3 ? kMedals[i] : kDim), c.Text(S, px + column, py, Dollars(prizes[size_t(i)]), i ? kText : Grey(255), 2);
    }
}
} // namespace

RaceBoard::RaceBoard(const gt2::GtfsVolume& vol, const gt2::MenuPages& pages, const gt2::MenuAssets& assets, const gt2::menu::MenuData& data)
    : vol_(vol), pages_(pages), assets_(assets), data_(data), courses_(gt2::ParseCourseInfo(vol.Read(".crsinfo"))) {}

const RaceFacts& RaceBoard::Facts(const std::string& event) {
    if (const auto at = facts_.find(event); at != facts_.end()) return at->second;
    RaceFacts& f = facts_[event];
    const auto& race = data_.career.race;
    const auto names = [&] {
        std::vector<std::string> out{event};
        const std::string base = gt2::career::SeriesBase(event);
        const int count = gt2::career::SeriesRaceCount(base);
        if (count < 2 || count > 6 || race.FindEvent(gt2::career::SeriesEventName(base, count)) < 0) return out; // "SND0001" and the like: one race
        out.clear();
        for (int i = 1; i <= count; i++) out.push_back(gt2::career::SeriesEventName(base, i));
        return out;
    }();
    for (const std::string& name : names) {
        const int row = race.FindEvent(name);
        if (row < 0) continue;
        const gt2::RaceEvent e = race.EventAt(size_t(row));
        RaceFacts::Leg leg;
        leg.laps = e.Laps();
        if (e.course != "none" && !e.course.empty()) {
            leg.file = e.course, leg.course = e.course;
            if (const int k = courses_.FindByFileName(e.course); k >= 0) leg.course = courses_.entries[size_t(k)].name;
        } else leg.course = "Random course";
        if (f.legs.empty()) {
            if (e.DirtTyresRequired()) f.cars = "Dirt tires";
            for (size_t k = 0; k < e.OpponentCount() && f.opponent.empty(); k++) // the ghost of a rally; two for a car sold under two makes
                if (const auto* car = data_.career.cars.Find(gt2::StandInFor(race.Opponent(gt2::RaceEvent::SlotOpponent(e.slots[k]) & 0xFFFF).spec.carId, gt2::StandIn::kRival))) f.opponent = car->name;
            for (char& ch : f.opponent) if (uint8_t(ch) >= 0x80) ch = 'e'; // Protege
        }
        f.legs.push_back(std::move(leg));
    }
    const size_t index = size_t(gt2::career::MenuEventIndex(data_.events, event));
    if (index < data_.events.events.size() && data_.events.events[index] == event) {
        const auto& i = data_.eventInfos.infos[index];
        f.bonus = i.bonus, f.powerLimit = i.powerLimit;
        for (size_t k = 0; k < 6; k++) f.prizes[k] = i.prize[k];
        const int need = (i.rules & 0xE) >> 1, drive = (i.rules & 0x70) >> 4, air = (i.rules & 0x180) >> 7, tuned = (i.rules & 0x600) >> 9;
        if (need >= 1 && need <= 6) f.licence = 6 - need;
        const auto also = [&](const std::string& s) { f.cars += (f.cars.empty() ? "" : ", ") + s; };
        static constexpr const char* kDrives[] = {"", "FF cars only", "FR cars only", "MR cars only", "RR cars only", "4WD cars only"};
        if (drive >= 1 && drive <= 5) also(kDrives[drive]);
        if (air) also(air == 1 ? "no turbo" : "turbo cars only");
        if (tuned) also(tuned == 1 ? "no racing cars" : tuned == 2 ? "racing cars only" : "stock cars only");
        if (i.carListCount) also("only certain cars");
        if (!f.cars.empty() && f.cars[0] >= 'a' && f.cars[0] <= 'z') f.cars[0] = char(f.cars[0] - 32);
    }
    return f;
}

const EventCardInfo& RaceBoard::Course(const std::string& file) {
    if (const auto at = shapes_.find(file); at != shapes_.end()) return at->second;
    EventCardInfo& info = shapes_[file];
    if (file.empty()) return info;
    try {
        for (const char* end : {".tro", ".trk"})
            if (const std::string path = "crsobj/" + file + end; vol_.Has(path)) { SetCourse(info, gt2::ParseTrack(vol_.Read(path))); break; }
    } catch (const std::exception& e) {
        std::printf("race board: %s: %s\n", file.c_str(), e.what());
    }
    return info;
}

const RaceBoard::Part& RaceBoard::Disc(uint32_t id) {
    if (const auto at = disc_.find(id); at != disc_.end()) return at->second;
    Part& p = disc_[id];
    gt2::MenuRenderState state;
    state.cursor = false;
    const auto render = gt2::RenderMenuPage(assets_, pages_.DiscPage(id), state);
    const auto bytes = render.canvas.Rgba();
    p.w = gt2::MenuCanvas::kWidth, p.h = gt2::MenuCanvas::kHeight, p.px.resize(bytes.size() / 4);
    std::memcpy(p.px.data(), bytes.data(), bytes.size());
    return p;
}

void RaceBoard::Base(const gt2::MenuPage& page, const std::map<std::string, RaceStanding>& standings) {
    const rp::Layout& layout = *page.raceBoard;
    const rp::Page& known = *layout.page;
    Canvas c;
    for (int y = 0; y < Canvas::H; y++)
        for (int x = 0; x < Canvas::W; x++) {
            const double light = std::max(0.0, 1 - std::hypot((x - 640) / 760.0, (y - 300) / 330.0));
            uint32_t p = Mix(Grey(6), Rgb(24, 66, 130), light * light * .5);
            if (x % 20 == 0 || y % 20 == 0) p = Mix(p, Grey(255), .035);
            c.px[size_t(y) * Canvas::W + size_t(x)] = p;
        }
    { // the buttons at the top and the bar at the foot, as on the pages of the licence centre
        const auto& from = gt2::city_map::Picture(gt2::licence_page::kFirstPicture);
        const auto copy = [&](int x0, int y0, int x1, int y1) {
            for (int y = y0; y < y1; y++)
                for (int x = x0; x < x1; x++) { // two of ours for three of its texels
                    int sum[3]{};
                    for (int j = 0; j < 4; j++) {
                        const uint32_t t = from.rgba[size_t(std::min(from.height - 1, y * from.height / Canvas::H + j / 2)) * size_t(from.width) + size_t(std::min(from.width - 1, x * from.width / Canvas::W + j % 2))];
                        for (int k = 0; k < 3; k++) sum[k] += int(t >> (8 * k) & 255);
                    }
                    c.px[size_t(y) * Canvas::W + size_t(x)] = Rgb(sum[0] / 4, sum[1] / 4, sum[2] / 4);
                }
        };
        for (int i = 0; i < 4; i++) copy(175 + i * 56, 25, 221 + i * 56, 75);
        copy(0, 643, Canvas::W, Canvas::H);
    }
    { // the page's name and where we are
        c.Text(font::kLarge, 424, 14, known.title, Grey(214));
        const int end = 424 + Canvas::Width(font::kLarge, known.title) + 24;
        c.Line(0, 84, end, 84, kMain, 3), c.Line(end, 84, end - 20, 64, kMain, 3);
        const int red = Canvas::W - Canvas::Width(S, known.tag) - 70;
        if (!layout.rows.empty() && known.kind != rp::Kind::kMake && known.kind != rp::Kind::kGenerator) { // who may enter
            const std::string& cars = Facts(layout.rows[0].event).cars;
            c.Text(S, Canvas::W - 40, 64, cars, kWarn, 2);
        }
        if (known.kind == rp::Kind::kMake && red > end + 120) c.Round(red - 106, 27, 140, 34, 17, Grey(90)), c.Text(S, red - 86, 31, "Event", kText);
        c.Round(red - 3, 24, 400, 40, 20, kBack), c.Round(red, 27, 400, 34, 17, kTag), c.Text(S, red + 24, 31, known.tag, Grey(255));
    }
    // A part of the disc's page, larger: the event's emblem (round ones without their corners) or its photograph.
    const auto part = [&](uint32_t id, double fx, double fy, double fw, double fh, int x, int y, int w, int h, bool round, double radius) {
        const Part& from = Disc(id);
        for (int j = 0; j < h; j++)
            for (int i = 0; i < w; i++) {
                const double u = fx + (i + .5) * fw / w - .5, v = fy + (j + .5) * fh / h - .5;
                const int ux = std::clamp(int(std::floor(u)), 0, from.w - 2), vy = std::clamp(int(std::floor(v)), 0, from.h - 2);
                const auto at = [&](int a, int b) { return from.px[size_t(vy + b) * size_t(from.w) + size_t(ux + a)]; };
                const uint32_t mixed = Mix(Mix(at(0, 0), at(1, 0), u - ux), Mix(at(0, 1), at(1, 1), u - ux), v - vy);
                double a = 1;
                if (round) a = std::clamp((1 - std::hypot((i + .5) * 2 / w - 1, (j + .5) * 2 / h - 1)) * w / 2 + .5, 0.0, 1.0);
                else {
                    const double dx = std::max({radius - (i + .5), i + .5 - (w - radius), 0.0}), dy = std::max({radius - (j + .5), j + .5 - (h - radius), 0.0});
                    a = std::clamp(radius - std::hypot(dx, dy) + .5, 0.0, 1.0);
                }
                c.Blend(x + i, y + j, mixed | 0xFF000000u, a);
            }
    };
    const auto emblem = [&](uint32_t id, int x, int y, int size) {
        const rp::Page* of = rp::Find(id);
        if (!of) return;
        const Part& from = Disc(id);
        if (of->kind == rp::Kind::kDuel) { // a framed picture beside the name's field: up to the black between them
            const auto dark = [&](int fx) {
                for (int fy = 90; fy < 150; fy++) if ((from.px[size_t(fy) * size_t(from.w) + size_t(fx)] & 0xE0E0E0) != 0) return false;
                return true;
            };
            int left = 30, right;
            while (left < 60 && dark(left)) left++;
            for (right = left; right < 110 && !dark(right);) right++;
            part(id, left, 87, right - left, 64, x, y, size, size, false, 6);
        } else if (id == 811 || id == 872 || (id >= 824 && id <= 827)) part(id, 44, 103.5, 46, 38.5, x, y + size / 6, size, size * 2 / 3, false, 6); // a flag
        else if (of->kind == rp::Kind::kEndurance || id == 823 || id == 828) part(id, 40, 91, 59, 64, x, y, size, size, false, 8);
        else if (id == 873) part(id, 37, 91, 48, 64, x, y, size, size, false, 12);
        else if (id >= 841 && id <= 844) part(id, 37.6, id <= 842 ? 84.5 : 87.3, 42.6, 47.6, x, y, size, size, true, 0);
        else if (id == 858 || id == 859) part(id, 37.6, 85, 42.6, 47.6, x, y, size, size, true, 0);
        else part(id, 38.5, 89, 58, 63.5, x, y, size, size, true, 0);
    };
    const auto standing = [&](const std::string& event) { const auto at = standings.find(event); return at == standings.end() ? RaceStanding{} : at->second; };
    const auto distance = [&](const RaceFacts& f) {
        double km = 0;
        for (const auto& leg : f.legs) km += Course(leg.file).lapKm * leg.laps;
        return km;
    };

    // ---- the races
    for (size_t i = 0; i < layout.rows.size(); i++) {
        const auto& row = layout.rows[i];
        const RaceFacts& f = Facts(row.event);
        const RaceStanding now = standing(row.event);
        const rp::Box b = rp::RowBox(known.kind, int(i), int(layout.rows.size()));
        const auto [words, ink] = EntryWords(now.entry, f);
        const std::string limit = f.powerLimit > 0 ? "Up to " + Hp(f.powerLimit) : "Any power";
        const RaceFacts::Leg leg = f.legs.empty() ? RaceFacts::Leg{} : f.legs[0];
        const auto buttons = [&](std::string_view go) {
            const auto draw = [&](int item, std::string_view text, bool strong) {
                if (item < 0) return;
                const auto& it = page.items[size_t(item)];
                const auto px = [](int x) { return int(std::lround((x + 256 / 3.0) * 15 / 8)); };
                Button(c, px(it.x0), it.y0 * 3 / 2, px(it.x1) - px(it.x0), (it.y1 - it.y0) * 3 / 2, text, strong);
            };
            draw(row.go, go, true), draw(row.demo, "Watch", false);
        };
        Card(c, b);
        switch (known.kind) {
        case rp::Kind::kGenerator: {
            static constexpr const char* kLevels[] = {"Easy", "Normal", "Hard", "Expert"};
            const std::string name = layout.rows.size() == 4 ? kLevels[i] : row.event;
            const int mid = b.y + b.h / 2;
            c.Text(M, b.x + 30, mid - 22, name, kText);
            for (size_t k = 0; k < 4; k++) c.Box(b.x + 190 + int(k) * 34, mid - 10, 26, 20, k <= i ? Mix(kMain, kTag, double(i) / 3) : Grey(44));
            c.Text(S, b.x + 380, mid - 14, i == 3 ? "A championship made up for your car" : "A race made up for your car", kDim);
            buttons("Race");
            break;
        }
        case rp::Kind::kMake: {
            c.Text(M, b.x + 24, b.y + 16, layout.rows.size() == 1 ? "Race" : i ? "Racing style" : "Normal style", i ? kTag : kSteel);
            c.Text(S, b.x + 24, b.y + 64, leg.course + (leg.laps ? ", " + std::to_string(leg.laps) + (leg.laps == 1 ? " lap" : " laps") : ""), kText);
            c.Text(S, b.x + 24, b.y + 96, f.legs.empty() ? "" : i ? "Cars with a racing modification" : "", kDim);
            c.Text(S, b.x + b.w - 100, b.y + 22, "Best place", kDim, 2), Place(c, b.x + b.w - 62, b.y + 36, 20, now.place);
            c.Text(S, b.x + 24, b.y + b.h - 112, "Winner's prize", kDim), c.Text(M, b.x + 24, b.y + b.h - 84, Dollars(f.prizes[0] ? f.prizes[0] : f.bonus), kWarn);
            c.Text(S, b.x + 24, b.y + b.h - 38, words, ink);
            buttons("Race");
            break;
        }
        case rp::Kind::kSeries: case rp::Kind::kEndurance: {
            Licence(c, b.x + 24, b.y + 22, f.licence, true), c.Text(S, b.x + 170, b.y + 23, limit, kText);
            c.Text(S, b.x + 24, b.y + 64, "Best place", kDim), Place(c, b.x + std::max(142, 50 + Canvas::Width(S, "Best place")), b.y + 78, 18, now.place);
            c.Text(S, b.x + 24, b.y + 106, words, ink);
            buttons(known.kind == rp::Kind::kSeries ? "Start" : "Race");
            break;
        }
        default: { // a row of a list: what is asked, the course, its name and figures, the prizes, the place, the buttons
            const bool duel = known.kind == rp::Kind::kDuel, low = b.h < 130;
            const int y = b.y + (b.h - 88) / 2 + (low ? 3 : 0);
            const EventCardInfo& shape = Course(leg.file);
            DrawCourse(c, shape, b.x + 26, b.y + 16, 150, b.h - 32, low ? .5 : .62);
            const int text = b.x + 206;
            c.Text(low ? S : M, text, y + (low ? 1 : -8), Fit(low ? S : M, !duel ? leg.course : f.opponent.empty() ? "vs a ghost car" : "vs " + f.opponent, duel ? 420 : 300), kText);
            const std::string laps = std::to_string(leg.laps) + (leg.laps == 1 ? " lap" : " laps") + Format(", %.1f km", distance(f));
            const int w = Licence(c, text, y + (low ? 35 : 40), f.licence, false);
            c.Text(S, text + w + 14, y + (low ? 36 : 41), limit + ", " + laps, kDim);
            c.Text(S, text, y + (low ? 65 : 78), words, ink);
            if (duel) c.Text(S, b.x + 700, y + 2, "Winner's prize", kDim, 0), c.Text(M, b.x + 700, y + 32, Dollars(f.bonus ? f.bonus : f.prizes[0]), kWarn);
            else Prizes(c, b.x + 556, y - 1, 30, f.prizes, 104);
            Place(c, 872, b.y + b.h / 2, 20, now.place);
            buttons("Race");
        }
        }
    }

    if (known.kind == rp::Kind::kSeries && !layout.rows.empty()) { // its races side by side, below them the money
        const RaceFacts& f = Facts(layout.rows[0].event);
        const int n = std::max(1, int(f.legs.size())), w = (1200 - 12 * (n - 1)) / n;
        for (int i = 0; i < int(f.legs.size()); i++) {
            const auto& leg = f.legs[size_t(i)];
            const rp::Box b{40 + i * (w + 12), rp::kTop, w, 232};
            Card(c, b);
            c.Text(S, b.x + 16, b.y + 10, "Race " + std::to_string(i + 1), kMain), c.Text(S, b.x + w - 16, b.y + 10, std::to_string(leg.laps) + " laps", kDim, 2);
            DrawCourse(c, Course(leg.file), b.x + 24, b.y + 50, w - 48, 124, .62);
            std::string course = leg.course;
            if (const size_t at = course.find(" Full Course"); at != course.npos) course.erase(at);
            c.Text(S, b.x + w / 2, b.y + 192, Fit(S, course, w - 20), kText, 1);
        }
        const rp::Box b{40, rp::kTop + 244, 1200, 128};
        Card(c, b);
        c.Text(S, b.x + 24, b.y + 18, "Prize of the champion", kDim), c.Text(M, b.x + 24, b.y + 50, Dollars(f.bonus), kWarn);
        c.Text(S, b.x + 380, b.y + 18, "Prizes of each race", kDim);
        Prizes(c, b.x + 620, b.y + 18, 32, f.prizes, 150);
    }
    if (known.kind == rp::Kind::kEndurance && !layout.rows.empty()) { // its photograph, its course, the money
        const RaceFacts& f = Facts(layout.rows[0].event);
        const RaceFacts::Leg leg = f.legs.empty() ? RaceFacts::Leg{} : f.legs[0];
        part(known.id, 41, 170, 245, 228, 40, rp::kTop, 480, 372, false, 10);
        const rp::Box b{532, rp::kTop, 420, 372}, money{964, rp::kTop, 276, 372};
        Card(c, b), Card(c, money);
        c.Text(M, b.x + 20, b.y + 14, Fit(M, leg.course, b.w - 40), kText);
        DrawCourse(c, Course(leg.file), b.x + 40, b.y + 76, b.w - 80, 200, .9);
        c.Text(S, b.x + 20, b.y + 300, "Laps", kDim), c.Text(M, b.x + 20, b.y + 324, std::to_string(leg.laps), kText);
        c.Text(S, b.x + b.w / 2, b.y + 300, "One lap", kDim, 1), c.Text(M, b.x + b.w / 2, b.y + 324, Format("%.2f km", Course(leg.file).lapKm), kText, 1);
        c.Text(S, b.x + b.w - 20, b.y + 300, "Distance", kDim, 2), c.Text(M, b.x + b.w - 20, b.y + 324, Format("%.0f km", distance(f)), kText, 2);
        c.Text(S, money.x + 20, money.y + 18, "Prizes", kDim);
        for (int i = 0; i < 6; i++) {
            const int y = money.y + 60 + i * 50;
            c.Text(M, money.x + 20, y, std::to_string(i + 1), i < 3 ? kMedals[i] : kDim), c.Text(M, money.x + money.w - 20, y, Dollars(f.prizes[size_t(i)]), i ? kText : Grey(255), 2);
        }
    }
    if (known.kind == rp::Kind::kMake) {
        part(known.id, 3, 174, 271, 216, 40, rp::kTop, 508, 405, false, 10);
        c.Text(M, 40, rp::kTop + 424, known.note, kText);
        c.Text(S, 40, rp::kTop + 474, "No license needed. The course is drawn by lot.", kDim);
    }

    // ---- the pages behind
    for (size_t i = 0; i < layout.tiles.size(); i++) {
        const auto& tile = layout.tiles[i];
        const rp::Box b = rp::RowBox(known.kind, int(i), int(layout.tiles.size()));
        const rp::Page* to = rp::Find(tile.target);
        Card(c, b);
        const int n = int(tile.events.size());
        int won = 0;
        for (const auto& e : tile.events) won += standing(e).place == 1;
        if (known.kind == rp::Kind::kHome) {
            static constexpr struct { uint32_t page; const char *name, *text, *course; } kHalls[] = {{829, "Gran Turismo League", "National, regional and world leagues", "laguna"}, {861, "Special Events", "Cups for every kind of car", "circuit"},
                {813, "Rally Events", "Dirt roads against a ghost car", "pikes"}, {866, "Endurance", "Long races for big money", "speed"}};
            for (const auto& hall : kHalls) {
                if (hall.page != tile.target) continue;
                DrawCourse(c, Course(hall.course), b.x + b.w - 214, b.y + 40, 180, b.h - 80, .62);
                c.Text(M, b.x + 28, b.y + 28, hall.name, kText), c.Text(S, b.x + 28, b.y + 78, hall.text, kDim);
            }
            c.Text(S, b.x + 28, b.y + b.h - 78, Format("Won %d of %d", won, n), won == n && n ? kGood : kText);
            c.Box(b.x + 28, b.y + b.h - 40, 220, 8, Grey(48)), c.Box(b.x + 28, b.y + b.h - 40, n ? 220 * won / n : 0, 8, kMain);
            continue;
        }
        const int size = std::min(96, b.h - 40);
        emblem(tile.target, b.x + 18, b.y + 18, size);
        const int x = b.x + 18 + size + 18;
        const std::string name(to ? gt2::lang::Tr(to->title) : std::string_view());
        const int room = b.w - size - 60;
        const auto lines = [&](const font::Font& f) { // in one line or in two
            size_t cut = name.size();
            while (cut != name.npos && cut > 0 && Canvas::Width(f, name.substr(0, cut)) > room) cut = name.rfind(' ', cut - 1);
            if (cut == name.npos || !cut) return std::pair{Fit(f, name, room), std::string()};
            return std::pair{name.substr(0, cut), cut < name.size() ? name.substr(cut + 1) : std::string()};
        };
        const auto large = lines(M), small = lines(S);
        const bool big = large.second.empty() ? Canvas::Width(M, name) <= room : b.h >= 140 && Canvas::Width(M, large.second) <= room;
        const auto& f = big ? M : S;
        c.Text(f, x, b.y + 14, big ? large.first : small.first, kText), c.Text(f, x, b.y + 14 + f.height + 2, big ? large.second : Fit(S, small.second, room), kText);
        const bool series = to && to->kind == rp::Kind::kSeries;
        if (series) c.Text(S, x, b.y + 60, Format("%d races", int(Facts(tile.events.empty() ? "" : tile.events[0]).legs.size())), kDim);
        // Every race: the licence it asks for, under it the place reached.
        const int step = std::min(70, (b.w - 40) / std::max(1, n)), foot = b.y + b.h - 78;
        if (b.h >= 190) for (int k = 0; k < n; k++) {
            const auto& e = tile.events[size_t(k)];
            Licence(c, b.x + 20 + k * step, foot - 10, Facts(e).licence, false), Place(c, b.x + 48 + k * step, foot + 42, 15, standing(e).place);
        } else for (int k = 0; k < n; k++) {
            const auto& e = tile.events[size_t(k)];
            Licence(c, x + k * 104, b.y + b.h - 42, Facts(e).licence, false), Place(c, x + 78 + k * 104, b.y + b.h - 28, 15, standing(e).place);
        }
    }
    for (const auto& way : layout.ways) {
        const auto& it = page.items[size_t(way.item)];
        const int x = way.next ? 820 : 180, y = 590, w = 280, h = 42;
        const rp::Page* to = rp::Find(it.Target());
        const bool shut = it.Has(gt2::menu_item_flag::kLicenceGated) && !standing(kGate).entry;
        c.Round(x, y, w, h, h / 2.0, kBack), c.Round(x, y, w, h, h / 2.0, kMainDark, 3);
        const std::string name = known.kind == rp::Kind::kEntry ? (way.next ? "More races" : "First races") : to ? to->title : way.next ? "Next" : "Back";
        if (shut) c.Text(S, x + w + 16, y + 8, "Locked", kDim);
        c.Text(S, x + w / 2, y + 8, name, shut ? kDim : kText, 1);
        const int tip = way.next ? x + w - 18 : x + 18, d = way.next ? -9 : 9;
        for (int s : {-1, 1}) c.Line(tip, y + h / 2, tip + d, y + h / 2 + s * 9, kMain, 3);
    }
    if (*known.note && known.kind != rp::Kind::kMake && layout.ways.size() < 2 && known.kind != rp::Kind::kHome)
        c.Text(S, layout.ways.empty() || layout.ways[0].next ? 60 : 500, 598, known.note, kDim);
    base_ = std::move(c.px);
}

const gt2::city_map::Image& RaceBoard::Picture(const gt2::MenuPage& page, int lit, const std::function<RaceStanding(const std::string&)>& standing, bool gateOpen) {
    const rp::Layout& layout = *page.raceBoard;
    std::map<std::string, RaceStanding> now;
    for (const auto& row : layout.rows) now[row.event] = standing(row.event);
    for (const auto& tile : layout.tiles) for (const auto& e : tile.events) now[e] = standing(e);
    now[kGate].entry = gateOpen;
    const bool fresh = page.id != page_ || now != shown_;
    if (!fresh && lit == lit_) return image_;
    if (fresh) Base(page, now), page_ = page.id, shown_ = std::move(now);
    lit_ = lit, number_ = number_ % 100000 + 1;
    Canvas c;
    c.px = base_;
    // What lies under the arrow: its row or tile framed, its button lit.
    const auto light = [&](int item) {
        const auto& it = page.items[size_t(item)];
        const auto px = [](int x) { return int(std::lround((x + 256 / 3.0) * 15 / 8)); };
        for (int y = it.y0 * 3 / 2; y < it.y1 * 3 / 2; y++)
            for (int x = px(it.x0); x < px(it.x1); x++) {
                const uint32_t p = c.px[size_t(y) * Canvas::W + size_t(x)];
                const int bright = std::min(int(p & 255), std::min(int(p >> 8 & 255), int(p >> 16 & 255)));
                if (bright < 150) c.Blend(x, y, kMain, .62); // not the letters
            }
    };
    for (size_t i = 0; i < layout.rows.size(); i++) {
        const auto& row = layout.rows[i];
        if (lit < 0 || (lit != row.go && lit != row.demo)) continue;
        const rp::Box b = rp::RowBox(layout.page->kind, int(i), int(layout.rows.size()));
        c.Round(b.x, b.y, b.w, b.h, 10, kMain, 3), light(lit);
    }
    for (size_t i = 0; i < layout.tiles.size(); i++) {
        if (lit != layout.tiles[i].item) continue;
        const rp::Box b = rp::RowBox(layout.page->kind, int(i), int(layout.tiles.size()));
        for (int y = b.y + 3; y < b.y + b.h - 3; y++) for (int x = b.x + 3; x < b.x + b.w - 3; x++) c.Blend(x, y, kMain, .1);
        c.Round(b.x, b.y, b.w, b.h, 10, kMain, 3);
    }
    for (const auto& way : layout.ways) if (lit == way.item) c.Round(way.next ? 820 : 180, 590, 280, 42, 21, kMain, 3);
    image_.width = Canvas::W, image_.height = Canvas::H, image_.rgba = std::move(c.px);
    return image_;
}
} // namespace gt2game

// Our page of the menu before a career race: <disc.raw2352> [out folder]. Every course has a shape, the texts fit, the page changes with the menu.
#include <cmath>
#include <cstdio>
#include <set>

#include "event_card.h"
#include "gt2formats/translate.h"
#include "gt2formats/track.h"
#include "gt2export/png_writer.h"
#include "gt2vfs/disc_image.h"
#include "gt2vfs/gtfs.h"

using namespace gt2;
using namespace gt2game;
namespace {
int failed = 0;
void Check(bool ok, const std::string& what) {
    if (!ok) std::printf("FAIL  %s\n", what.c_str());
    failed += !ok;
}
void Save(const std::string& file, const std::vector<uint32_t>& px) { WritePngRgba(file, 1280, 720, {reinterpret_cast<const uint8_t*>(px.data()), px.size() * 4}); }
} // namespace

int main(int argc, char** argv) try {
    if (argc < 2) return std::printf("usage: gt2eventcardchecks <disc> [out folder]\n"), 2;
    DiscImage disc(argv[1]);
    GtfsVolume vol(disc);
    const std::string out = argc > 2 ? argv[2] : "";
    EventCard card;
    card.rows = {false, true, true, false, true, true, true}, card.selected = gt2::screens::kEventStartRace;
    auto& s = card.info;
    s.laps = 5, s.mass = 1390, s.drive = 0, s.prizes = {10000, 5000, 3000, 2000, 1000, 500}, s.powerLimit = 295;
    s.field = {{"BMW 330Ci E46 Clubsport", 231}, {"Nissan Silvia K's Aero '96", 217}, {"Mitsubishi LANCER EVOLUTION VI RS '99", 276}, {"Subaru IMPREZA", 0}, {"Honda PRELUDE Type S '98", 217}, {"Mazda RX-7 Type RZ '96", 262}};
    int courses = 0, rings = 0;
    std::set<std::vector<uint32_t>> pages;
    for (const auto& entry : vol.Files()) {
        if (!entry.path.starts_with("crsobj/") || entry.path.find(".tro") == entry.path.npos) continue;
        const std::string file = entry.path.substr(7, entry.path.find(".tro") - 7), name = file;
        SetCourse(s, ParseTrack(vol.Read(entry))), s.course = file;
        double length = 0;
        for (size_t i = 0; i + 1 < s.line.size() + s.ring; i++) length += std::hypot(s.line[i][0] - s.line[(i + 1) % s.line.size()][0], s.line[i][1] - s.line[(i + 1) % s.line.size()][1]);
        std::printf("%-14s %-28s %4zu points %s %.2f km, drawn %.2f\n", file.c_str(), s.course.c_str(), s.line.size(), s.ring ? "ring" : "road", s.lapKm, length / 1000);
        Check(!s.ring || (s.line.size() > 10 && std::abs(length / 1000 / s.lapKm - 1) < .06), file + ": the shape is not the course's"); // the roads are licence tests, longer than their part
        courses++, rings += s.ring;
        if (s.line.size() < 3) continue;
        auto page = DrawEventCard(card);
        if (!out.empty()) Save(out + "/event-" + name + ".png", page);
        Check(pages.insert(std::move(page)).second, file + ": the same picture as another");
    }
    Check(courses > 60 && rings > 50, "too few courses found");
    const auto plain = DrawEventCard(card);
    for (int row = 0; row < 6; row++) { EventCard c = card; c.selected = row; Check((DrawEventCard(c) == plain) == (row == card.selected), "the chosen row does not show"); }
    for (int dialog : {1, 2}) {
        EventCard c = card;
        c.dialog = dialog;
        const auto a = DrawEventCard(c);
        c.choice = 1;
        const auto b = DrawEventCard(c);
        Check(a != plain && a != b, "the question does not show");
        if (!out.empty()) Save(out + "/event-question-" + std::to_string(dialog) + ".png", b);
    }
    std::set<std::vector<uint32_t>> levels{plain};
    for (int level : {0, 1, 2}) {
        EventCard c = card;
        c.rivals = level;
        const auto page = DrawEventCard(c);
        Check(levels.insert(page).second, "the rivals' level does not show");
        if (!out.empty()) Save(out + "/event-rivals-" + std::to_string(level) + ".png", page);
    }
    { // one of our own races: only the two rows that do something, and what it is modelled on
        EventCard c = card;
        c.rows.fill(false), c.rows[4] = c.rows[5] = true, c.selected = 4, c.rivals = 1;
        c.info.title = "World Challenge TC, Laguna Seca", c.info.about = "September 2003: won by a Mazda Protege.";
        const auto ours = DrawEventCard(c);
        for (const bool polish : {false, true}) { gt2::lang::Use(polish ? gt2::lang::Language::kPolish : gt2::lang::Language::kEnglish); if (!out.empty()) Save(out + "/event-ours-" + (polish ? "pl" : "en") + ".png", DrawEventCard(c)); }
        gt2::lang::Use(gt2::lang::Language::kEnglish);
        for (int level : {0, 2}) { c.rivals = level; Check(DrawEventCard(c) != ours, "ours: the rivals' level does not show"); }
        c.rivals = 1, c.selected = 5;
        Check(DrawEventCard(c) != ours, "ours: Exit does not show");
    }
    card.info = {}, card.info.races = 5, card.info.race = 1, card.rows.fill(true), card.selected = 0; // nothing known: still a page
    const auto empty = DrawEventCard(card);
    if (!out.empty()) Save(out + "/event-empty.png", empty);
    std::printf(failed ? "%d checks FAILED\n" : "event card checks passed: %d courses\n", failed ? failed : courses);
    return failed != 0;
} catch (const std::exception& e) {
    return std::printf("FAIL %s\n", e.what()), 1;
}

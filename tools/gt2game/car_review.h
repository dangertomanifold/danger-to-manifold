#pragma once
// Ours, a working page: every car of the game in one list with its 3D model, and a mark on each: remove, improve or keep. It hides
// and deletes nothing, the marks only go to saves/car-review.txt. Opened with Select in the garage.
// A tool for making the game: GT2_CAR_CHECK=1.
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "car_review_data.h"
#include "game/career/garage.h"
#include "game/career/tuning.h"
#include "gt2formats/car_info.h"
#include "gt2formats/gtmode_tables.h"
#include "gt2formats/model_set.h"
#include "gt2formats/units.h"
#include "page_canvas.h"
#include "showroom_page.h"

namespace gt2game::review {
inline const bool kOn = [] { const char* v = std::getenv("GT2_CAR_CHECK"); return v && *v == '1'; }();

enum Mark : char { kNone = '-', kRemove = 'R', kImprove = 'I', kKeep = 'K' };
enum Kind { kGt2, kGt4, kOurs };
enum Filter { kAll, kOnlyGt2, kOnlyGt4, kOnlyOurs, kToRemove, kToImprove, kUnmarked, kFilters };
inline constexpr const char* kFilterNames[] = {"All cars", "GT2 cars", "GT4 cars", "Our cars", "To remove", "To improve", "Not marked"};

inline std::filesystem::path store; // saves/car-review.txt

struct Entry {
    uint32_t id = 0;
    std::string code, name;
    Kind kind = kGt2;
    int year = 0, paints = 0;
    bool twin = false;
    Mark mark = kNone;
};

inline bool Has(std::string_view list, const std::string& code) { return list.find(code + " ") != std::string_view::npos; }

class List {
public:
    List(const gt2::career::CareerData& data, const gt2::MenuPages& pages) {
        using namespace gt2;
        const auto clean = [](const std::string& from) {
            std::string s;
            for (const char ch : from) if (ch != ' ' || (!s.empty() && s.back() != ' ')) s += ch;
            while (!s.empty() && s.back() == ' ') s.pop_back();
            return s;
        };
        for (size_t i = 0; i < data.cars.Count(); i++) { // BaseAt: no paint files
            const auto& info = data.cars.BaseAt(i);
            const std::string code = UnpackCarId(info.carId), name = clean(info.name);
            if (code[0] == 'z' || name.empty() || name == "Delete" || !info.AvailableIn(kLanguageUsa) || WithdrawnCar(info.carId)) continue;
            if (code[4] != 'n' && data.cars.IndexOf(PackCarId(code.substr(0, 4) + "n")) >= 0) continue; // the racing modification of a road car
            const auto row = FindCatalogueRow(data.tables, info.carId);
            if (!row) continue;
            const int year = CarCatalogueAt(data.tables, *row).year;
            cars.push_back({info.carId, code, name, kGt2, year ? (year < 30 ? 2000 : 1900) + year : 0, int(info.PaintCount())});
        }
        for (const auto& s : pages.ShowroomCars()) {
            if (WithdrawnCar(s.id)) continue;
            const auto* info = data.cars.FindBase(s.id);
            cars.push_back({s.id, UnpackCarId(s.id), clean(s.name), s.make == pages.ShowroomOwnBrand() ? kOurs : kGt4, s.year, info ? int(info->PaintCount()) : 0, s.twin != 0});
        }
        const auto lower = [](std::string s) { for (char& c : s) if (c >= 'A' && c <= 'Z') c = char(c + 32); return s; };
        std::stable_sort(cars.begin(), cars.end(), [&](const Entry& a, const Entry& b) { return lower(a.name) < lower(b.name); });
        Load();
        Build(0);
    }

    std::vector<Entry> cars;
    std::vector<int> shown;
    int at = 0, filter = kAll;
    bool failed = false; // the file could not be written

    const Entry* Current() const { return shown.empty() ? nullptr : &cars[size_t(shown[size_t(at)])]; }
    bool Move(int by) {
        if (shown.empty()) return false;
        const int to = std::clamp(at + by, 0, int(shown.size()) - 1);
        return std::exchange(at, to) != to;
    }
    void NextFilter() {
        const uint32_t keep = Current() ? Current()->id : 0;
        filter = (filter + 1) % kFilters;
        Build(keep);
    }
    bool NextUnmarked() { // round the list
        for (int i = 1; i <= int(shown.size()); i++) {
            const int to = (at + i) % int(shown.size());
            if (cars[size_t(shown[size_t(to)])].mark == kNone) return at = to, true;
        }
        return false;
    }
    bool Set(Mark m) { // the same mark again takes it off; the car stays in the list until the filter changes
        if (shown.empty()) return false;
        Entry& e = cars[size_t(shown[size_t(at)])];
        e.mark = e.mark == m ? kNone : m;
        Save();
        return true;
    }
    int Count(Mark m) const { return int(std::count_if(cars.begin(), cars.end(), [&](const Entry& e) { return e.mark == m; })); }

    void Save() {
        std::error_code error;
        std::filesystem::create_directories(store.parent_path(), error);
        const auto part = std::filesystem::path(store) += ".tmp";
        {
            std::ofstream out(part, std::ios::trunc);
            out << "car-review 1\n# R remove, I improve, K keep\n";
            for (const Entry& e : cars) if (e.mark != kNone) out << char(e.mark) << ' ' << e.code << ' ' << e.name << '\n';
            for (const auto& [code, line] : others_) out << line << '\n'; // of cars this version does not list
            out.flush();
            failed = !out;
        }
        if (!failed) std::filesystem::rename(part, store, error), failed = bool(error);
    }

private:
    std::map<std::string, std::string> others_;

    void Load() {
        std::ifstream in(store);
        if (!in) {
            for (Entry& e : cars) e.mark = Has(kFirstRemove, e.code) ? kRemove : Has(kFirstKeep, e.code) ? kKeep : kNone;
            return;
        }
        std::map<std::string, Entry*> by;
        for (Entry& e : cars) by[e.code] = &e;
        for (std::string line; std::getline(in, line);) {
            while (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.size() < 7 || line[1] != ' ' || (line[0] != kRemove && line[0] != kImprove && line[0] != kKeep)) continue;
            const std::string code = line.substr(2, 5);
            if (const auto found = by.find(code); found != by.end()) found->second->mark = Mark(line[0]);
            else others_[code] = line;
        }
    }
    void Build(uint32_t keep) {
        shown.clear(), at = 0;
        for (size_t i = 0; i < cars.size(); i++) {
            const Entry& e = cars[i];
            const bool in = filter == kAll || (filter <= kOnlyOurs && int(e.kind) == filter - kOnlyGt2) || (filter == kToRemove && e.mark == kRemove) ||
                            (filter == kToImprove && e.mark == kImprove) || (filter == kUnmarked && e.mark == kNone);
            if (!in) continue;
            if (e.id == keep) at = int(shown.size());
            shown.push_back(int(i));
        }
    }
};

struct Status { std::string first, second; uint32_t colour; };
inline Status StatusOf(const Entry& e) { // says what is in the game now, not what is planned
    using namespace page;
    if (e.kind == kOurs) return {"OUR OWN CAR", "Built for this game.", kSteel};
    if (e.kind == kGt4) return e.twin ? Status{"GT4 CAR, GT2 HAS IT TOO", "The dealers already hide this one.", kDim} : Status{"GT4 CAR", "It has its GT4 model.", kDim};
    if (gt2::OwnCarBodies().contains(e.code)) return {"REPLACED", "It already wears the better GT4 model.", kGood};
    if (Has(kRestored, e.code)) return {"IMPROVED", "Restored GT2 model, since version 102.", kGood};
    if (Has(kSame, e.code)) return {"GT4 HAS THIS CAR", "Not replaced yet, still the GT2 model.", kMain};
    if (Has(kClose, e.code)) return {"GT4 HAS A CLOSE VERSION", "Not replaced yet, still the GT2 model.", kMain};
    if (e.code[4] != 'n') return {"GT2 RACE CAR", "Not compared with GT4 yet.", kDim};
    return {"ONLY IN GT2", "To improve from photos, or to remove.", kWarn};
}

inline constexpr int kTop = 76, kRow = 36, kRows = 15, kListX = 40, kListW = 744, kListTop = kTop + 40;

inline uint32_t MarkColour(Mark m) { return m == kRemove ? page::kBad : m == kImprove ? page::kMain : m == kKeep ? page::kGood : page::Grey(70); }
inline const char* MarkName(Mark m) { return m == kRemove ? "Remove" : m == kImprove ? "Improve" : m == kKeep ? "Keep" : ""; }

inline std::string Fit(const page::font::Font& f, std::string s, int width) {
    s = gt2::lang::Tr(s);
    if (page::Canvas::Width(f, s) <= width) return s;
    while (!s.empty() && page::Canvas::Width(f, s + "...") > width) {
        s.pop_back();
        while (!s.empty() && (uint8_t(s.back()) & 0xC0) == 0x80) s.pop_back();
    }
    return s + "...";
}

inline std::vector<uint32_t> Draw(const List& l, const gt2::career::CareerData& data, int paint) {
    using namespace page;
    Canvas c;
    const auto &small = font::kSmall, &medium = font::kMedium;
    const int count = int(l.shown.size());
    Header(c, "Car check", Format("%s, %d", kFilterNames[l.filter], count), -1);
    const int markX = kListX + kListW - 24, fromX = markX - 130, yearX = fromX - 170;
    c.Text(small, kListX + 34, kTop + 6, "Car", kDim), c.Text(small, yearX, kTop + 6, "Year", kDim, 2), c.Text(small, fromX, kTop + 6, "From", kDim, 2), c.Text(small, markX, kTop + 6, "Mark", kDim, 2);
    const int first = std::clamp(l.at - kRows / 2, 0, std::max(0, count - kRows));
    for (int i = first; i < std::min(count, first + kRows); i++) {
        const Entry& e = l.cars[size_t(l.shown[size_t(i)])];
        const bool on = i == l.at;
        const int y = kListTop + (i - first) * kRow;
        const uint32_t ink = on ? Grey(8) : kText, faint = on ? Rgb(12, 30, 58) : kDim;
        c.Box(kListX, y, kListW - 12, kRow - 4, on ? kMain : kPanel);
        c.Box(kListX, y, 14, kRow - 4, StatusOf(e).colour == kGood && e.mark == kNone ? Rgb(50, 90, 50) : MarkColour(e.mark));
        c.Text(small, kListX + 34, y + 3, Fit(small, e.name, yearX - 46 - kListX - 40), ink);
        c.Text(small, yearX, y + 3, e.year ? std::to_string(e.year) : "-", faint, 2);
        const Status st = StatusOf(e);
        const bool plain = e.kind != kGt2 || st.colour == kDim || st.colour == kWarn;
        c.Text(small, fromX, y + 3, e.kind == kGt4 ? "GT4" : e.kind == kOurs ? "Ours" : plain ? "GT2" : st.colour == kGood ? (st.first == "REPLACED" ? "GT2, replaced" : "GT2, improved") : "GT2, in GT4 too", plain ? faint : on ? Grey(8) : st.colour, 2);
        c.Text(small, markX, y + 3, MarkName(e.mark), on ? Grey(8) : MarkColour(e.mark), 2);
    }
    if (!count) c.Text(medium, kListX + 20, kListTop + 20, "No cars here.", kDim);
    if (count > kRows) {
        const int height = kRow * kRows - 4, bar = std::max(24, height * kRows / count);
        c.Box(kListX + kListW - 4, kListTop, 4, height, kMainDark), c.Box(kListX + kListW - 4, kListTop + (height - bar) * first / (count - kRows), 4, bar, Grey(90));
    }

    ShowroomStand(c);
    constexpr int x = Showroom::kCarX, w = Showroom::kCarW, y = Showroom::kCarY + Showroom::kCarH + 10;
    if (const Entry* e = l.Current()) {
        c.Text(medium, x, y, Fit(medium, e->name, w), kText);
        std::string facts = e->year ? std::to_string(e->year) : "";
        if (const auto config = gt2::CatalogueCarConfig(data.tables, e->id)) {
            gt2::sim::CarParams record{};
            uint8_t figures[0x200]{};
            gt2::CarConfig built = *config;
            gt2::career::BuildMenuRecord(data.tables, built, record);
            facts += Format("%s%d %s,  %s", facts.empty() ? "" : ",  ", gt2::DisplayPower(gt2::career::CarPowerFigures(record, figures)), gt2::PowerWord(), gt2::WeightText(record.weightKg).c_str());
        }
        if (e->paints > 1) facts += Format(",  colour %d / %d", paint + 1, e->paints);
        c.Text(small, x, y + 36, Fit(small, facts, w), kDim);
        const Status s = StatusOf(*e);
        c.Round(x, y + 70, w, 66, 10, kPanel), c.Box(x + 12, y + 80, 5, 46, s.colour);
        c.Text(small, x + 28, y + 76, s.first, s.colour), c.Text(small, x + 28, y + 102, s.second, kText);
        const struct { const char* button; Mark mark; } marks[] = {{"{Y}", kRemove}, {"{A}", kImprove}, {"{RB}", kKeep}};
        for (int i = 0; i < 3; i++) {
            const bool on = e->mark == marks[i].mark;
            const int bx = x + i * 150, by = y + 148;
            c.Round(bx, by, 140, 42, 10, on ? MarkColour(marks[i].mark) : kPanel);
            c.Text(small, bx + 70, by + 9, std::string(on ? "" : marks[i].button) + " " + MarkName(marks[i].mark), on ? Grey(8) : MarkColour(marks[i].mark), 1);
        }
    }
    if (l.failed) c.Text(small, x, 628, "The marks could not be saved!", kBad);
    else c.Text(small, x, 628, Format("Remove %d,  improve %d,  keep %d,  open %d", l.Count(kRemove), l.Count(kImprove), l.Count(kKeep), l.Count(kNone)), kDim);
    Footer(c, "{U}car     {LT}{RT} page     {S}colour     {View} list     {Start} next not marked     {X}back");
    return std::move(c.px);
}

} // namespace gt2game::review

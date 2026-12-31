#pragma once
// The datalog of the last drive with an ECU that has tables: where in them the engine ran, and what it did there. Kept beside the maps,
// one line for the number of the map the car drove with (CarConfig::pad82).
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <list>
#include <sstream>
#include <string>

#include "gt2formats/dyno_tune.h"

namespace gt2::dyno {

struct LogCell {
    int frames = 0;                    // of 1/30 s
    double afr = 0;                    // their sum
    double knock = 0, egt = 0;         // the worst
    bool starved = false;              // misfires or injectors wide open
    double Seconds() const { return frames / 30.0; }
    double Afr() const { return frames ? afr / frames : 0; }
    void Add(const LogCell& o) { frames += o.frames, afr += o.afr, knock = std::max(knock, o.knock), egt = std::max(egt, o.egt), starved = starved || o.starved; }
};

struct Datalog {
    static constexpr int kLoads = 41, kPedals = 21; // every 10 kPa, every 5 % of the pedal
    std::array<LogCell, kLoads * kColumns> load{};
    std::array<LogCell, kPedals * kColumns> pedal{};
    int frames = 0, mode = 0;
    double Seconds() const { return frames / 30.0; }
    void Add(double zone, double kpa, double pedalShare, const LogCell& one) {
        const int c = std::clamp(int(std::lround((zone + 1.5) * 2)), 0, kColumns - 1);
        load[size_t(std::clamp(int(std::lround(kpa / 10)), 0, kLoads - 1) * kColumns + c)].Add(one);
        pedal[size_t(std::clamp(int(std::lround(pedalShare * 20)), 0, kPedals - 1) * kColumns + c)].Add(one);
        frames++;
    }
    // Gathered into the cells of a table, each into the nearest.
    std::vector<LogCell> Cells(const Parts& parts, Table table) const {
        const std::vector<int> rows = TableRows(parts, table);
        std::vector<LogCell> out(rows.size() * size_t(kColumns));
        if (rows.empty()) return out;
        const bool byPedal = table == kBoostTable || table == kFuelTable;
        const auto gather = [&](const auto& from, int step) {
            for (size_t i = 0; i < from.size(); i++) {
                if (!from[i].frames) continue;
                const int at = int(i / size_t(kColumns)) * step;
                size_t r = 0;
                if (table != kTorqueTable) for (size_t k = 0; k < rows.size(); k++) if (std::abs(rows[k] - at) < std::abs(rows[r] - at)) r = k;
                out[r * size_t(kColumns) + i % size_t(kColumns)].Add(from[i]);
            }
        };
        if (byPedal) gather(pedal, 5);
        else gather(load, 10);
        return out;
    }
};

namespace datalog {
struct Book {
    std::filesystem::path path;
    std::list<std::pair<int, Datalog>> logs; // the newest last
};
inline Book& Shelf() { static Book book; return book; }
constexpr size_t kKept = 40;

inline void SetStore(const std::filesystem::path& path) {
    Book& book = Shelf();
    book = {path, {}};
    std::ifstream in(path);
    for (std::string line; std::getline(in, line);) {
        std::istringstream s(line);
        int id = 0;
        Datalog d;
        bool whole = bool(s >> id >> d.frames >> d.mode) && id > 0 && id < 0xFFFF;
        const auto read = [&](auto& cells) {
            size_t n = 0, at = 0;
            whole = whole && bool(s >> n) && n <= cells.size();
            for (size_t i = 0; whole && i < n; i++) {
                LogCell c;
                whole = bool(s >> at >> c.frames >> c.afr >> c.knock >> c.egt >> c.starved) && at < cells.size();
                if (whole) cells[at] = c;
            }
        };
        read(d.load), read(d.pedal);
        std::string end;
        if (whole && s >> end && end == "end") book.logs.emplace_back(id, d);
    }
}

inline std::optional<Datalog> Find(int id) {
    for (const auto& [number, log] : Shelf().logs) if (number == id) return log;
    return std::nullopt;
}

inline void Keep(int id, const Datalog& log) {
    if (id <= 0 || id >= 0xFFFF) return;
    Book& book = Shelf();
    book.logs.remove_if([&](const auto& one) { return one.first == id; });
    book.logs.emplace_back(id, log);
    while (book.logs.size() > kKept) book.logs.pop_front();
    if (book.path.empty()) return;
    std::filesystem::path fresh = book.path;
    fresh += ".new";
    {
        std::ofstream out(fresh);
        const auto write = [&](const auto& cells) {
            out << ' ' << std::count_if(cells.begin(), cells.end(), [](const LogCell& c) { return c.frames > 0; });
            for (size_t i = 0; i < cells.size(); i++) if (const auto& c = cells[i]; c.frames) out << ' ' << i << ' ' << c.frames << ' ' << c.afr << ' ' << c.knock << ' ' << c.egt << ' ' << c.starved;
        };
        for (const auto& [number, one] : book.logs) out << number << ' ' << one.frames << ' ' << one.mode, write(one.load), write(one.pedal), out << " end\n";
        if (!out.flush()) return; // a log is not worth stopping the game
    }
    std::error_code ignored;
    std::filesystem::rename(fresh, book.path, ignored);
}
} // namespace datalog

} // namespace gt2::dyno

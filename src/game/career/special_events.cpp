#include "game/career/special_events.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <map>
#include <stdexcept>

namespace gt2::career {
namespace {
std::filesystem::path storePath;
std::map<std::string, int> best;

std::string Lower(std::string s) {
    for (char& c : s) c = char(std::tolower(uint8_t(c)));
    return s;
}
} // namespace

const std::vector<SpecialEvent>& SpecialEvents() {
    static const std::vector<SpecialEvent> events = {
        {"civic-suzuka", "Civic One-Make Race", "Honda's own cup, raced in Japan since 1981.", "suzuka", "Suzuka Circuit", 2, 200, "Civic", "Honda Civic", 4000, false,
         {"z0204", "z0821", "z0037", "z0684", "z0685", "z0686", "z0289"}},
        {"compact-nord", "318ti Cup", "The German one-make cup for the E36 Compact. Here for one lap of the Nordschleife.", "nurburgring", "Nurburgring Nordschleife", 1, 175, "Compact", "BMW E36 Compact", 5000, false,
         {"zbt8n", "zbt8n", "zbt8n", "zbt8n", "zbt6n", "zbtdn"}},
        {"n1-tsukuba", "Super Taikyu, 4WD class", "The production car series: Lancer against Impreza.", "tsukuba", "Tsukuba Circuit", 5, 330, "", "Any car", 8000, false,
         {"z0459", "z0462", "z0702", "z0058", "z0932", "z0456"}},
        {"wc-tc-infineon", "World Challenge TC, Infineon", "July 2003: won by a BMW 325i.", "infineon", "Infineon Raceway", 3, 260, "", "Any car", 8000, false,
         {"zbd5n", "zbc5n", "z0670", "z0619", "z0750", "z0466"}},
        {"wc-tc-laguna", "World Challenge TC, Laguna Seca", "September 2003: won by a Mazda Protege.", "laguna", "Laguna Seca Raceway", 3, 260, "", "Any car", 8000, false,
         {"z0619", "z0619", "zbd5n", "z0670", "z0750", "z0466"}},
        {"wc-gt-laguna", "World Challenge GT, Laguna Seca", "Corvette, Viper, Mustang and the Audi RS 6.", "laguna", "Laguna Seca Raceway", 4, 520, "", "Any car", 15000, false,
         {"z0440", "z0756", "z0317", "z0319", "z0570", "z0812"}},
        {"n1-motegi", "Super Taikyu, Class 1", "The big production cars: Skyline GT-R against all.", "motegi", "Twin Ring Motegi", 3, 450, "", "Any car", 14000, false,
         {"z0723", "z0724", "z0916", "z0908", "z0910", "z0205"}},
        {"dtm-93", "DTM 1993, Nordschleife", "The year Alfa Romeo beat the Germans at home.", "nurburgring", "Nurburgring Nordschleife", 1, 550, "", "Any car", 30000, false,
         {"z0365", "z0365", "z0362", "z0362"}},
        {"gt300-motegi", "JGTC GT300, Motegi", "Round 6 of 2003: won by a Celica.", "motegi", "Twin Ring Motegi", 3, 400, "", "Any car", 25000, false,
         {"z0587", "z0144", "z0162", "z0183", "z0184", "z0879"}},
        {"gt300-suzuka", "JGTC GT300, Suzuka", "Round 8 of 2003, the last of the season.", "suzuka", "Suzuka Circuit", 3, 400, "", "Any car", 25000, false,
         {"z0587", "z0587", "z0144", "z0162", "z0183", "z0184"}},
        {"gt500-fuji", "JGTC GT500, Fuji", "Round 2 of 2003: won by the NISMO Skyline.", "fisco", "Fuji Speedway", 4, 650, "", "Any car", 50000, false,
         {"z0161", "z0138", "z0169", "z0542", "z0143", "z0181"}},
        {"gt500-suzuka", "JGTC GT500, Suzuka", "Round 8 of 2003: won by the Calsonic Skyline.", "suzuka", "Suzuka Circuit", 3, 650, "", "Any car", 50000, false,
         {"z0433", "z0161", "z0138", "z0169", "z0139", "z0226"}},
        {"long-nord", "Nurburgring 24 Hours", "Shortened to 3 laps.", "nurburgring", "Nurburgring Nordschleife", 3, 500, "", "Any car", 40000, true,
         {"z0653", "z0812", "z0674", "z0364", "z0854", "z0189"}},
        {"long-suzuka", "Suzuka 1000 km", "Shortened to a tenth: 100 km.", "suzuka", "Suzuka Circuit", 17, 650, "", "Any car", 90000, true,
         {"z0433", "z0161", "z0138", "z0169", "z0587", "z0162"}},
        {"long-lemans-89", "Le Mans 1989", "Group C without the chicanes. Shortened to 6 laps.", "sarthe_old", "Circuit de la Sarthe", 6, 0, "", "Any car", 120000, true,
         {"z0998", "z0998", "z1067", "z0376", "z0738"}},
        {"long-lemans-03", "Le Mans 2003", "The year of the Bentley. Shortened to 6 laps.", "sarthe", "Circuit de la Sarthe", 6, 0, "", "Any car", 120000, true,
         {"z0944", "z0944", "z0953", "z0953", "z0330"}},
    };
    return events;
}

const SpecialEvent* SpecialEventOf(const std::string& id) {
    for (const SpecialEvent& e : SpecialEvents()) if (id == e.id) return &e;
    return nullptr;
}

int SpecialPrize(const SpecialEvent& e, int place) {
    static constexpr int kShare[] = {100, 50, 30, 20, 10, 5};
    return place < 1 || place > 6 ? 0 : e.prize * kShare[place - 1] / 100;
}

SpecialEntry SpecialCheck(const SpecialEvent& e, const std::string& carName, int power) {
    const std::string list = Lower(e.cars), name = Lower(carName);
    bool fits = list.empty();
    for (size_t at = 0; !fits && at <= list.size();) {
        const size_t end = std::min(list.find('|', at), list.size());
        fits = end > at && name.find(list.substr(at, end - at)) != std::string::npos;
        at = end + 1;
    }
    return !fits ? SpecialEntry::kWrongCar : e.maxPower && power > e.maxPower ? SpecialEntry::kTooStrong : SpecialEntry::kOk;
}

void SetSpecialStore(const std::filesystem::path& path) {
    storePath = path;
    best.clear();
    std::ifstream in(path);
    std::string id;
    for (int place; in >> id >> place;) if (place >= 1 && place <= 6) best[id] = best.contains(id) ? std::min(best[id], place) : place;
}
int SpecialBest(const std::string& id) {
    const auto found = best.find(id);
    return found == best.end() ? 0 : found->second;
}
void SpecialResult(const std::string& id, int place) {
    if (place < 1 || place > 6 || (SpecialBest(id) && SpecialBest(id) <= place)) return;
    best[id] = place;
    if (storePath.empty()) return;
    std::error_code ignored;
    std::filesystem::create_directories(storePath.parent_path(), ignored);
    std::ofstream out(storePath, std::ios::app);
    out << id << ' ' << place << '\n';
    if (!out.flush()) throw std::runtime_error("cannot write " + storePath.string());
}

} // namespace gt2::career

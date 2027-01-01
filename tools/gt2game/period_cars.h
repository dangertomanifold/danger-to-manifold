#pragma once
// Which decade's gauges a car has (gt2view/period_gauges.h): the year from the disc's catalogue, or from the list of the GT4 and our own cars.
#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

#include "game/career/garage.h"
#include "gt2formats/car_info.h"
#include "gt2formats/gt_menu.h"
#include "gt2view/period_gauges.h"

namespace gt2game {

inline std::unordered_map<uint32_t, int> periodStyles; // by car id, filled by the menus

inline bool OfVolkswagen(const std::string& name) {
    for (const char* make : {"Audi", "AUDI", "Volkswagen", "VOLKSWAGEN", "VW", "Seat", "SEAT", "Skoda", "SKODA"})
        if (name.starts_with(make)) return true;
    return false;
}

// The disc's cars without a year in their name: the 90s, as nearly all of the game's cars, but for these. 0 = the gauges of the game (BMW E46).
inline int YearOf(const std::string& id, int year) {
    if (year) return year;
    static const std::unordered_map<std::string, int> known{{"ld6cn", 1966}, {"t22gn", 1968}, {"brm1r", 1965}, {"ilstn", 1974}, {"ioeun", 1971}, {"buc1n", 1987}, {"bu41n", 1983},
        {"bu42n", 1984}, {"n23sr", 1982}, {"h2m2n", 1985}, {"gb0cn", 0}, {"gbc3n", 0}, {"gbc8n", 0}, {"gb28n", 0}};
    const auto found = known.find(id);
    return found == known.end() ? 1995 : found->second;
}

// The cars whose own cluster is drawn (gt2view::period::OfModel): only models that really had it, their racing cars left out. The first line that fits the
// car's name in small letters decides: every word of `with` (split at |) is in it, none of `without`; `$` = the end of the name. A new cluster needs its lines here and nothing else in the game.
struct ModelGauges { int style; const char *with, *without; };
inline constexpr ModelGauges kModelGauges[] = {
    {0, "race car", ""}, {0, "jgtc", ""}, {0, "d1gp", ""}, {0, "rally", ""}, {0, "touring car", ""}, {0, "matsukiyo", ""}, {0, "lm edition", ""}, {0, " lm$", ""}, {0, " gt$", ""}, {0, " gt '", ""}, {0, " gt1", ""}, {0, "s2000 r1", ""}, {0, " drag", ""}, {0, "pacecar", ""},
    {gt2view::period::kAlfa, "alfa romeo 147", ""}, {gt2view::period::kAlfa, "alfa romeo gt 3.2", ""},
    {gt2view::period::kLexus, "lexus is", ""}, {gt2view::period::kLexus, "toyota altezza", ""}, // the same car under both names
    {gt2view::period::kPorsche, "ruf ", "3400"},
    {gt2view::period::kMini, "rover mini", ""},
    {gt2view::period::kR34, "r34", "25gt|er34|gran turismo"}, {gt2view::period::kR33, "r33|gt-r", ""}, {gt2view::period::kR32, "r32|skyline", ""}, // the saloons and the R33 GTS had others
    {gt2view::period::kS2000, "s2000", ""},
    {gt2view::period::kS13, "silvia|'88", "s14|s15"}, {gt2view::period::kS13, "silvia|'91", ""}, {gt2view::period::kS13, "240sx fastback", ""}, {gt2view::period::kS13, "nissan 240sx '96", ""}, {gt2view::period::kS13, "180sx", ""}, {gt2view::period::kS13, "sileighty", ""},
    {gt2view::period::kFc, "rx-7|(fc", ""}, {gt2view::period::kFc, "rx-7|gt-x", ""}, {gt2view::period::kFc, "rx-7|infini iii", ""}, {gt2view::period::kFc, "savanna rx-7", "'83|'78"}, {gt2view::period::kFd, "rx-7", "gt-turbo"},
    {gt2view::period::kMx5, "mx-5|(nb", ""}, {gt2view::period::kMx5, "mx-5|1.6", "'89|'90|'91|'92|'93"}, {gt2view::period::kMx5, "mx-5|1.8", "'93|'95"}, {gt2view::period::kMx5, "mazdaspeed mx-5", ""}, {gt2view::period::kMx5Na, "mx-5", ""},
    {gt2view::period::kNsx, "nsx", ""},
    {gt2view::period::kImpreza2, "impreza|type-ii)", ""}, {gt2view::period::kImpreza, "impreza|type-i)", ""}, {gt2view::period::kImpreza, "impreza wrx$", ""},
    {gt2view::period::kGc8Sti, "impreza|sti", ""}, {gt2view::period::kGc8, "impreza|wrx", ""},
};

inline int ModelStyleOf(std::string name) {
    for (char& c : name) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    name += '$';
    const auto count = [&](std::string_view words, int& all) { // how many of them are in the name
        int found = 0; all = 0;
        while (!words.empty()) {
            const size_t end = std::min(words.find('|'), words.size());
            all++, found += name.find(words.substr(0, end)) != std::string::npos;
            words.remove_prefix(std::min(end + 1, words.size()));
        }
        return found;
    };
    for (const ModelGauges& m : kModelGauges) { int with = 0, without = 0; if (count(m.with, with) == with && !count(m.without, without)) return m.style; }
    return 0;
}

inline void LearnPeriods(const gt2::career::CareerData& data, const gt2::MenuPages& pages) {
    if (!periodStyles.empty()) return;
    for (uint32_t i = 0; i < gt2::CarCatalogueCount(data.tables); i++) {
        const auto row = gt2::CarCatalogueAt(data.tables, i);
        const int at = data.cars.IndexOf(row.spec.carId);
        if (at < 0) continue;
        const std::string name = data.cars.BaseAt(size_t(at)).name;
        const int model = ModelStyleOf(name);
        periodStyles[row.spec.carId] = model ? model : gt2view::period::StyleOf(YearOf(gt2::UnpackCarId(row.spec.carId), gt2view::period::Year(row.year)), OfVolkswagen(name));
    }
    for (const auto& s : pages.ShowroomCars()) {
        const int model = std::max(ModelStyleOf(s.name), ModelStyleOf(s.make + " " + s.name));
        periodStyles[s.id] = model ? model : gt2view::period::StyleOf(s.year, OfVolkswagen(s.name) || OfVolkswagen(s.make));
    }
}

inline int PeriodStyleOf(const std::string& id) { // a racing modification has the gauges of its road car
    if (id.size() != 5) return 0;
    auto found = periodStyles.find(gt2::PackCarId(id));
    if (found == periodStyles.end()) found = periodStyles.find(gt2::PackCarId(id.substr(0, 4) + "n"));
    return found == periodStyles.end() ? 0 : found->second;
}

} // namespace gt2game

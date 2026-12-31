#pragma once
// Which decade's gauges a car has (gt2view/period_gauges.h): the year from the disc's catalogue, or from the list of the GT4 and our own cars.
#include <cstdint>
#include <string>
#include <unordered_map>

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

inline void LearnPeriods(const gt2::career::CareerData& data, const gt2::MenuPages& pages) {
    if (!periodStyles.empty()) return;
    for (uint32_t i = 0; i < gt2::CarCatalogueCount(data.tables); i++) {
        const auto row = gt2::CarCatalogueAt(data.tables, i);
        const int at = data.cars.IndexOf(row.spec.carId);
        if (at >= 0) periodStyles[row.spec.carId] = gt2view::period::StyleOf(YearOf(gt2::UnpackCarId(row.spec.carId), gt2view::period::Year(row.year)), OfVolkswagen(data.cars.BaseAt(size_t(at)).name));
    }
    for (const auto& s : pages.ShowroomCars()) periodStyles[s.id] = gt2view::period::StyleOf(s.year, OfVolkswagen(s.name) || OfVolkswagen(s.make));
}

inline int PeriodStyleOf(const std::string& id) { // a racing modification has the gauges of its road car
    if (id.size() != 5) return 0;
    auto found = periodStyles.find(gt2::PackCarId(id));
    if (found == periodStyles.end()) found = periodStyles.find(gt2::PackCarId(id.substr(0, 4) + "n"));
    return found == periodStyles.end() ? 0 : found->second;
}

} // namespace gt2game

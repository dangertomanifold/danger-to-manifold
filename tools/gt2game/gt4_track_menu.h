#pragma once
#include <functional>
#include <optional>
#include <string>
#include "arcade_mode.h"
#include "gt2formats/car_params.h"
namespace gt2game {
class GameWindow;
struct RaceData;
// The name under which the GT-mode menus ask for the course list (MenuRaceHook).
inline constexpr const char* kGt4CircuitsRace = "GT4 CIRCUITS";
// The current garage car takes part in the place of a stock car of the catalogue; the opponents come from the
// catalogue with about its power per weight. Nothing of the career changes.
struct Gt4GarageCar {
    const gt2::CarParamTables& tables;
    gt2::CarConfig config;
    uint32_t modelId = 0;
    int power = 0, weight = 0;
    std::optional<RaceViewConfig::Fuel> fuel = std::nullopt; // its tank, burnt from as in a career race
    gt2::CarConfig* own = nullptr; // the garage's: what is chosen at the wheel and stays with the car (DriveLog::Keep)
    // Set: the menu only picks the course ("gt4_...", its name) of a drift contest, which this runs.
    std::function<void(const std::string& track, const std::string& name)> drift;
};
bool HasGt4Course(const std::string& pack, const std::string& track); // one of its courses, by GT4's id
bool HasGt4TrackMenu(const std::string& pack);
void RunGt4TrackMenu(GameWindow& window,const gt2::DiscImage& disc,const gt2::GtfsVolume& vol,const ArcadeModeOptions& options,const std::string& car,int paint,int level=0,char carClass='A',const Gt4GarageCar* garage=nullptr);
}

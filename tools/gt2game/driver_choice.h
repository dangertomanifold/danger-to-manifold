#pragma once
// The questions before a race: does the player drive (A-Spec) or the player's own AI driver (B-Spec), who can also go sideways
// through the whole race for the show (drift_driver.h)? And, for a car over
// the power limit, is its ECU to hold it down for this race?
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace gt2 { class GtfsVolume; }
namespace gt2::career::bspec { struct Driver; }
namespace gt2 { enum class PowerCapEcu; }
namespace gt2game {
class GameWindow;
enum class RaceDriver { kYou, kDriver, kDrift };
std::vector<uint32_t> DrawDriverChoice(const std::string& about, RaceDriver driver, const std::vector<std::string>& refusal = {}); // 1280 x 720
std::optional<RaceDriver> AskDriver(GameWindow& window, const gt2::GtfsVolume& vol, const std::string& about, bool frontDriven = false); // none = back to the menu; a front-driven car does no drift show
// Powers in PS. Without an open ECU the page only says why the car stays out.
std::vector<uint32_t> DrawPowerCap(const std::string& car, int power, int limit, gt2::PowerCapEcu ecu);
bool AskPowerCap(GameWindow& window, const std::string& car, int power, int limit, gt2::PowerCapEcu ecu, const std::function<void()>& frame = {}); // true = race with the cap; `frame`: every frame (the menu's music)
std::vector<uint32_t> DrawNoStart(const std::string& car);
void TellNoStart(GameWindow& window, const std::string& car, const std::function<void()>& frame); // the engine is dead: no race
// The tank before a race it may not last for.
struct FuelQuestion {
    std::string car;
    double litres = 0, capacity = 0, need = 0; // need: of the whole race, at most
    int laps = 0, price = 0;
    bool pits = false; // the race has pit stops
    bool open = false; // no race of so many laps, only a tank for them
};
std::vector<uint32_t> DrawFuel(const FuelQuestion& q, bool fill);
std::optional<bool> AskFuel(GameWindow& window, const FuelQuestion& q); // true = fill it up, none = back to the menu
// What the driver has learnt so far.
std::vector<uint32_t> DrawDriverProfile(const gt2::career::bspec::Driver& driver, const std::function<std::string(uint32_t)>& carName);
void RunDriverProfile(GameWindow& window, const gt2::GtfsVolume& vol);
} // namespace gt2game

#pragma once
// Ours: a race with a friend from the map of the career. Each of the two joins with a controller of their own (or one of them with
// the keyboard) and picks a car: from the garage as it stands there, parts, settings and dyno map, or any car of the game as it left
// the factory, lent for the race. They race on the split screen of the 2 player Battle (split_race.h). Nothing is written to the
// career: no prizes, no wear, no fuel, and a lent car never gets into the garage.
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "event_card.h"
#include "platform/input/input_system.h"

namespace gt2 {
class DiscImage;
class GtfsVolume;
} // namespace gt2
namespace gt2::career { struct CareerState; }

namespace gt2game {
class GameWindow;
class Panels;
struct RaceOptions;
struct RaceViewConfig;

inline constexpr const char* kTwoPlayersRace = "TWO PLAYERS"; // the race hook's name for it (menu_mode.h)
void RunTwoPlayers(GameWindow& window, Panels* panels, const gt2::DiscImage& disc, const gt2::GtfsVolume& vol, const RaceOptions& race, const RaceViewConfig& view,
                   const gt2::career::CareerState& state);

// Who asks for a seat by pressing A. Windows can show one pad twice, the copy without motors: presses of the same moment are
// looked at together, and the copy is left out.
struct SeatDesk {
    static constexpr int kTogether = 8; // fields
    struct Ask { int device; bool motors, seated; };
    std::vector<Ask> asks;
    int since = 0, devices = -1;
    std::vector<int> Update(const gt2::input::InputSystem& in, int field) {
        std::vector<Ask> pressed;
        for (int i = 0; i < in.DeviceCount(); i++)
            if (in.DevicePressed(i) & gt2::input::ps1::kCross) pressed.push_back({i, in.DeviceHasMotors(i), in.DeviceTaken(i)});
        return Decide(pressed, in.DeviceCount(), field);
    }
    std::vector<int> Decide(const std::vector<Ask>& pressed, int count, int field) {
        if (count != devices) asks.clear(), devices = count; // the numbers have moved
        for (const Ask& a : pressed) {
            if (asks.empty()) since = field;
            asks.push_back(a);
        }
        if (asks.empty() || field - since < kTogether) return {};
        bool motors = false;
        for (const Ask& a : asks) motors = motors || a.motors;
        std::vector<int> out;
        for (const Ask& a : asks) {
            bool known = a.seated || (motors && !a.motors);
            for (const int d : out) known = known || d == a.device;
            if (!known) out.push_back(a.device);
        }
        asks.clear();
        return out;
    }
};

namespace duo {
struct Car {
    std::string name;
    int power = 0, kg = 0, drive = 0; // PS, kg, 0 FR 1 FF 2 4WD 3 MR 4 RR
    bool dead = false;                // its engine does not start
    bool automatic = false;           // changes gear by itself
    bool operator==(const Car&) const = default;
};
struct Side { // one player's half of the page
    bool joined = false, keyboard = false, sony = false, ready = false;
    int list = 0, car = 0; // of Lobby::lists
    bool operator==(const Side&) const = default;
};
struct List { // the garage first, then every car of the game, then make by make
    std::string name;
    std::vector<Car> cars;
    bool lent = false; // not the player's own: for this race only
};
struct Lobby {
    std::shared_ptr<const std::vector<List>> lists; // never empty, and no list is
    const Car& CarOf(const Side& s) const { return (*lists)[size_t(s.list)].cars[size_t(s.car)]; }
    std::array<Side, 2> sides;
    bool operator==(const Lobby&) const = default;
};
inline constexpr int kRowCourse = 0, kRowLaps = 1, kRowBoost = 2, kRowStart = 3, kRows = 4;
inline constexpr const char* kBoosts[] = {"Off", "Weak", "Strong"};
struct Setup {
    EventCardInfo course; // name, shape, length
    int number = 0, courses = 0, laps = 3, boost = 0, row = 0;
    bool sony = false, keyboard = false;
    std::string problem; // why the race did not start
    bool operator==(const Setup&) const = default;
};
struct Result {
    bool finished = false;
    int winner = -1;
    std::string course;
    int laps = 0;
    std::array<std::string, 2> cars;
    std::array<int, 2> total{}, best{}, wins{}; // ms, <= 0 = none
    std::array<std::vector<int>, 2> times;
    int row = 0;
    bool sony = false, keyboard = false;
    bool operator==(const Result&) const = default;
};
inline constexpr const char* kAfter[] = {"REMATCH", "CHANGE COURSE", "CHANGE CARS", "BACK TO THE MAP"};
std::vector<uint32_t> Draw(const Lobby& lobby); // 1280 x 720
std::vector<uint32_t> Draw(const Setup& setup);
std::vector<uint32_t> Draw(const Result& result);
} // namespace duo
} // namespace gt2game

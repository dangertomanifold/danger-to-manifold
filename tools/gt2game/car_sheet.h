#pragma once
// The page of one car, as Gran Turismo shows it: the car on a turntable, its data, the curve of its engine and a few lines about
// it. The showroom puts the buying under it (showroom_page.cpp); a car of the garage shows its own figures beside the factory's
// (car_sheet_screen.cpp). Texts: gt2formats/car_stories.h and car_families.h.
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "game/career/garage.h"
#include "gt2formats/abs_parts.h"

namespace gt2game {

using CarTexts = std::vector<std::u16string>; // carparam/*_unistrdb.dat, the names of the engines

struct CarFigures {
    int power = 0, powerRpm = 0; // as the tables have it (PS)
    int torque = 0, torqueRpm = 0; // Nm
    int mass = 0, gears = 0, drive = 0;
    bool converted = false; // an automatic that is a manual now (gt2formats/manual_swap.h)
    int cc = 0, rotors = 0;
    gt2::abs::State abs = gt2::abs::State::kFactory; // its anti-lock brakes
    int length = 0, width = 0, height = 0; // mm
    std::string engine, air; // "DOHC inline-6", "Turbo"
    std::vector<std::array<int, 3>> curve; // rpm, PS, Nm
};
std::optional<CarFigures> FiguresOf(const gt2::career::CareerData& data, const gt2::CarConfig& config, const CarTexts* texts);

struct CarSheet {
    uint32_t id = 0;
    std::string make, name, whole; // the name without the make and with it
    std::string place; // the red tag: where the page was opened
    bool gt4 = false;
    int year = 0;
    CarFigures factory;
    std::optional<CarFigures> mine; // of a garage car
    bool turnedBack = false; // the clock: a red dot, as on the gauges
    int km = 0;
    int quarterMs = 0; // its best quarter mile, 0 = none
    // The panel at the foot on the right.
    int price = 0, newPrice = 0, worth = 0, owned = 0; // newPrice: of a used car
    bool afford = true, used = false;
    std::vector<uint16_t> chips; // the colours, 15 bits
    int paint = 0;
    std::string paintName, message;
    uint32_t messageColour = 0;
    int money = 0;
    std::string hints;
};

constexpr int kSheetX = 16, kSheetY = 96, kSheetW = 836, kSheetH = 390; // the 3D car's cell; the picture is drawn for it
constexpr size_t kSheetLines = 5;

// What changes its gears: "", "manual", "semi-automatic" or "AUTOMATIC" (gt2formats/semi_auto.h); and with their number.
const char* BoxOf(uint32_t id, const std::string& name);
std::string GearsOf(uint32_t id, const std::string& name, int gears, bool converted = false);
std::string_view StoryOf(uint32_t id, std::string_view name); // empty: the car has none
std::vector<std::string> SheetStory(std::string_view story); // broken into the lines of the page
std::vector<uint32_t> DrawCarSheet(const CarSheet& sheet);

} // namespace gt2game

#pragma once
// The Banger Cup: who may start, what everybody must have on, who the rivals are and what they get. The race is in tools/gt2game/banger_screen.cpp.
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "game/career/garage.h"
#include "gt2formats/car_info.h"

namespace gt2::career::banger {
constexpr int kMostValue = 2500, kLaps = 5, kHome = 250, kBorder = 117; // $ used; PS of the stock car between the two groups, 115 hp
struct Group { const char *id, *name, *track, *course; std::array<int, 6> prizes; }; // track: on the disc
inline constexpr std::array<Group, 2> kGroups{{
    {"banger-rusty", "Rusty", "mini", "Autumn Ring Mini", {1000, 600, 400, 300, 200, 150}},
    {"banger-quick", "Rusty but Quick", "autumn", "Autumn Ring", {1500, 900, 600, 400, 300, 200}},
}};

int ValueOf(const CarParamTables& tables, uint32_t carId); // $ used, 0 = not in the catalogue
bool Eligible(const CarParamTables& tables, uint32_t carId);
int MustHave(const CarParamTables& tables, const CarConfig& config); // the backyard mod: the friend's map, or the distributor by ear or the fuel screw; -1 = there is none for it
int GroupOf(const CarParamTables& tables, uint32_t carId);           // by the stock car, so that no mod moves it
bool FromShop(const CarParamTables& tables, uint32_t carId, const CarConfig& config); // a part of the Tuning Shop is on, other than tyres

struct Need { enum What { kValue, kShop, kTyres, kMod, kEngine } what; bool ok = false; int price = 0; int mod = -1; }; // price 0 and not ok = it stays out
std::vector<Need> Check(const CarParamTables& tables, const GarageCar& car);
// Fits what is missing and pays for it; false = something cannot be helped, or there is not enough money (nothing is done then).
bool FitTheLot(GarageBlock& garage, int slot, const CareerData& data, int day);

struct Rival { uint32_t id; CarConfig config; int power; };
// `count` different cars of the group near `power` PS, every one on part worn tyres with the same kind of mod, and now and then another.
std::vector<Rival> Rivals(const CarParamTables& tables, const CarInfoDirectory& cars, int group, uint32_t own, int power, size_t count, uint32_t seed);
int PowerOf(const CarParamTables& tables, const CarConfig& config);
} // namespace gt2::career::banger

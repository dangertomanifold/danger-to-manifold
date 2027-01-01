#pragma once
// Our own races on the GT4 courses, each after a real series. Entry rules, field, prizes; the best result of each is kept.
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "game/career/career_state.h"
#include "game/career/garage.h"
#include "gt2formats/car_info.h"

namespace gt2::career {

struct SpecialEvent {
    const char* id;      // of the store, for good
    const char* title;
    const char* about;   // what it is modelled on
    const char* track;   // GT4 course id
    const char* course;  // its name
    int laps;
    int maxPower;        // PS, 0 = open
    const char* cars;    // the makes or cars that may enter, separated by '|' (matched in the car's name), "" = any
    const char* entry;   // the same for the player to read
    int prize;           // for the win, Cr
    bool endurance;      // long: worth a B-Spec driver
    std::vector<const char*> field; // the opponents' cars, drawn from
};
const std::vector<SpecialEvent>& SpecialEvents();
const SpecialEvent* SpecialEventOf(const std::string& id); // null = another race

// Prize money of place 1..6.
int SpecialPrize(const SpecialEvent& event, int place);
enum class SpecialEntry { kOk, kWrongCar, kTooStrong };
SpecialEntry SpecialCheck(const SpecialEvent& event, const std::string& carName, int power);

void SetSpecialStore(const std::filesystem::path& path);
int SpecialBest(const std::string& id); // best place, 0 = never finished
void SpecialResult(const std::string& id, int place);

} // namespace gt2::career

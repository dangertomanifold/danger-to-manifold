#pragma once
// The player's own AI driver (B-Spec): it learns from every kilometre, in general, per course and per car.
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "game/sim/ai_driver.h"

namespace gt2::career::bspec {

struct Race { // one that the driver drove for the most part
    double km = 0; // the driver's kilometres after it
    int position = 0;
    uint32_t car = 0;
    std::string course;
};

struct Driver {
    double km = 0;
    int races = 0, wins = 0;
    std::map<std::string, double> courses; // km
    std::map<uint32_t, double> cars;       // km by car id
    std::vector<Race> log;                 // the last kLog races, the newest last
    static constexpr size_t kLog = 100;
};

struct Skill { // 0..1
    double general = 0, course = 0, car = 0, total = 0;
    int level = 1; // 1..50, from the general experience
};

int LevelAt(double km);                            // 1..50
double LevelKm(int level);                         // the kilometres at which a level begins
inline constexpr const char* kStrip = "Quarter mile";   // the drag strip is learnt by the run, not by the lap
Skill SkillOf(const Driver& driver, const std::string& course, uint32_t car);
// What the race's AI makes of it: a beginner brakes early and unevenly and leaves some speed in the corners.
sim::AiPersona PersonaOf(const Skill& skill, uint32_t seed);

// The driver of the save folder, kept in a text file; without a store only in memory.
void SetStore(const std::filesystem::path& path);
Driver Get();
void Learn(const std::string& course, uint32_t car, double km, int position); // a finished race; `position` 0 = not driven to the end

} // namespace gt2::career::bspec

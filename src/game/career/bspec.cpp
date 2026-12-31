#include "game/career/bspec.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <mutex>
#include <sstream>
#include <stdexcept>

#include "gt2formats/car_info.h"

namespace gt2::career::bspec {
namespace {
constexpr double kGeneralKm = 250, kCourseKm = 35, kCarKm = 60, kStripKm = 6; // after so many km 63 % is learnt
std::mutex storeMutex;
std::filesystem::path storePath;
Driver driver;
double Learnt(double km, double scale) { return 1 - std::exp(-std::max(km, 0.0) / scale); }
} // namespace

int LevelAt(double km) { return 1 + int(std::min(Learnt(km, kGeneralKm), .9999) * 50); }
double LevelKm(int level) { return -kGeneralKm * std::log(1 - std::clamp(level - 1, 0, 49) / 50.0); }

Skill SkillOf(const Driver& d, const std::string& course, uint32_t car) {
    Skill s;
    const auto onCourse = d.courses.find(course);
    const auto inCar = d.cars.find(car);
    s.general = Learnt(d.km, kGeneralKm);
    s.course = onCourse == d.courses.end() ? 0 : Learnt(onCourse->second, course == kStrip ? kStripKm : kCourseKm);
    s.car = inCar == d.cars.end() ? 0 : Learnt(inCar->second, kCarKm);
    s.total = .5 * s.general + .3 * s.course + .2 * s.car;
    s.level = LevelAt(d.km);
    return s;
}

sim::AiPersona PersonaOf(const Skill& s, uint32_t seed) {
    const double t = std::clamp(s.total, 0.0, 1.0);
    sim::AiPersona p;
    p.pace = int16_t(std::lround(0x1000 * (.93 + .09 * t))); // the best is 2 % faster in the corners than the game's own drivers
    p.consistency = int16_t(std::lround(0x333 + (0x1000 - 0x333) * t));
    p.error = int16_t(std::lround(0x4CC * (1 - t) * (1 - t)));
    p.seed = seed;
    return p;
}

void SetStore(const std::filesystem::path& path) {
    const std::lock_guard lock(storeMutex);
    storePath = path;
    driver = {};
    std::ifstream in(path);
    for (std::string line; std::getline(in, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::istringstream words(line);
        std::string what;
        double km = 0;
        words >> what >> km;
        if (!words || !std::isfinite(km) || km < 0) continue;
        std::string rest;
        std::getline(words >> std::ws, rest);
        if (what == "km") driver.km = km;
        else if (what == "races") driver.races = int(km);
        else if (what == "wins") driver.wins = int(km);
        else if (what == "course" && !rest.empty()) driver.courses[rest] = km;
        else if (what == "car" && rest.size() == 5) driver.cars[PackCarId(rest)] = km;
        else if (what == "race") { // place, car, course
            std::istringstream more(rest);
            Race race;
            std::string car;
            more >> race.position >> car >> std::ws;
            std::getline(more, race.course);
            if (car.size() != 5 || race.course.empty() || driver.log.size() >= Driver::kLog) continue;
            race.km = km, race.car = PackCarId(car);
            driver.log.push_back(race);
        }
    }
}

Driver Get() {
    const std::lock_guard lock(storeMutex);
    return driver;
}

void Learn(const std::string& course, uint32_t car, double km, int position) {
    const std::lock_guard lock(storeMutex);
    if (!(km > 0)) return;
    driver.km += km, driver.courses[course] += km, driver.cars[car] += km;
    if (position > 0) driver.races++, driver.wins += position == 1, driver.log.push_back({driver.km, position, car, course});
    if (driver.log.size() > Driver::kLog) driver.log.erase(driver.log.begin());
    if (storePath.empty()) return;
    std::error_code ignored;
    std::filesystem::create_directories(storePath.parent_path(), ignored);
    auto fresh = storePath;
    fresh += ".new";
    {
        std::ofstream out(fresh, std::ios::trunc);
        out << "km " << driver.km << "\nraces " << driver.races << "\nwins " << driver.wins << '\n';
        for (const auto& [name, value] : driver.courses) out << "course " << value << ' ' << name << '\n';
        for (const auto& [id, value] : driver.cars) out << "car " << value << ' ' << UnpackCarId(id) << '\n';
        for (const Race& r : driver.log) out << "race " << r.km << ' ' << r.position << ' ' << UnpackCarId(r.car) << ' ' << r.course << '\n';
        if (!out.flush()) throw std::runtime_error("cannot write " + fresh.string());
    }
    std::filesystem::rename(fresh, storePath);
}

} // namespace gt2::career::bspec

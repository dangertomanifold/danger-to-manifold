#pragma once
// What a car holds on the road: the shops drive it over a test pad, without a picture, before and after a
// change. The pad runs the race's own physics, the ones chosen on F10, so a part that does nothing there shows nothing here.
#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <string>

#include "gt2formats/car_params.h"

namespace gt2 {
class DiscImage;
class GtfsVolume;
}
namespace gt2game {
struct RaceData;

struct GripFigures {
    static constexpr int kSpeeds[2] = {60, 120}; // km/h
    bool measured = false;
    double corner[2] = {-1, -1}; // g held at kSpeeds; -1 = the car does not reach that speed
    double braking = -1;         // metres, 100-0 km/h
    double to100 = -1;           // seconds
    double throttle = -1;        // how far the pedal goes in first gear before the wheels spin, %; 100 = they never do
};

class GripPad {
public:
    // Loads the pad's course; throws when the disc has none.
    GripPad(const gt2::DiscImage& disc, const gt2::GtfsVolume& vol, const gt2::CarParamTables& tables);
    ~GripPad();
    // A car is driven once, then remembered. `tuned`: on the best map of its parts (dyno::BestMap), not on the one it has.
    const GripFigures& Of(const gt2::CarConfig& config, bool tuned = false);
    double TopSpeed(const gt2::CarConfig& config); // km/h on the flat; remembered too

private:
    static std::string Key(const gt2::CarConfig& config, bool tuned);
    void PutOnPad(const gt2::CarConfig& wanted, bool tuned);
    const gt2::GtfsVolume& vol_;
    const gt2::CarParamTables& tables_;
    std::unique_ptr<RaceData> data_;
    std::map<uint32_t, gt2::CarBodyDimensions> bodies_; // by the row of the racing modification
    std::map<std::string, GripFigures> known_;
    std::map<std::string, double> tops_;
};
} // namespace gt2game

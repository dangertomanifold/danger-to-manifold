#include "game/sim/race_flags.h"

#include <algorithm>
#include <cmath>

namespace gt2::sim {
namespace {
constexpr int kSecond = 30;
constexpr int kOffRoad = 4, kStanding = 3, kReact = 180; // points a step: the marshals react after 1.5 s off the road, 2 s standing
constexpr int kLongest = 25 * kSecond;         // of one flag: then the car counts as cleared away
constexpr int kRest = 20 * kSecond;            // before the same car may bring it out again
constexpr int kPenaltySteps = 10 * kSecond;
bool Racing(const CarBody& b) { return b.contactType == 0 && b.raceState == 0 && b.finishFlag == 0 && b.penaltyFrames == 0; }
double Speed(const CarBody& b) { return std::hypot(double(b.forwardSpeed), double(b.lateralSpeed)) / 4096; }
bool Off(const CarBody& b) {
    for (const auto& w : b.wheels) if (w.surface < 2 || w.surface > 6) return false;
    return true;
}
} // namespace

void RaceFlags::Update(std::span<const CarBody* const> cars, int32_t courseLength) {
    const size_t count = std::min(cars.size(), size_t(kCars));
    const double length = courseLength / 65536.0;
    // ---- who is in trouble
    for (size_t i = 0; i < count; i++) {
        const CarBody& b = *cars[i];
        if (rest_[i]) rest_[i]--;
        const double speed = Speed(b);
        // Two wheels on the grass at racing speed is racing; all four and slow, or standing, is an incident.
        const bool off = Racing(b) && Off(b) && speed < 12, standing = Racing(b) && speed < 3;
        if (off || standing) trouble_[i] = uint16_t(std::min(trouble_[i] + (off ? kOffRoad : kStanding), 0x7FFF));
        else trouble_[i] = 0;
        if (cause_ < 0 && !rest_[i] && trouble_[i] >= kReact) cause_ = int(i), shown_ = clear_ = 0;
    }
    if (cause_ >= 0) {
        const auto cause = size_t(cause_);
        clear_ = trouble_[cause] ? 0 : clear_ + 1;
        if (++shown_ > kLongest || clear_ > 4 * kSecond || !Racing(*cars[cause])) rest_[cause] = kRest, cause_ = -1;
    }
    // ---- where everybody is
    ahead_.fill(-1);
    if (cause_ >= 0) {
        const double place = cars[size_t(cause_)]->courseDistance / 65536.0;
        for (size_t i = 0; i < count; i++) {
            if (int(i) == cause_ || !Racing(*cars[i])) continue;
            double to = std::fmod(place - cars[i]->courseDistance / 65536.0 + length, length);
            if (to <= std::min(kZone, length / 4)) ahead_[i] = to;
        }
    }
    // ---- passing under yellow
    const auto behind = [&](size_t a, size_t b) { // a behind b, both near each other
        const double d = std::remainder((cars[b]->courseDistance - cars[a]->courseDistance) / 65536.0, length);
        return d > 0 && d < 60;
    };
    const auto wasPenalty = penalty_; // getting the place back is no pass
    for (size_t a = 0; a < count; a++) {
        if (penalty_[a]) {
            const auto other = size_t(passed_[a]);
            if (--penalty_[a] && (!Racing(*cars[a]) || !Racing(*cars[other]) || behind(a, other))) penalty_[a] = 0;
        }
        for (size_t b = 0; b < count; b++) {
            if (a == b) continue;
            const bool counts = ahead_[a] >= 0 && int(b) != cause_ && !wasPenalty[b] && Racing(*cars[b]) && Speed(*cars[b]) > 12;
            const bool was = before_[a][b];
            before_[a][b] = counts && ahead_[b] >= 0 && behind(a, b);
            // A clear car's length ahead of it now, not merely beside it.
            if (was && counts && !before_[a][b]) {
                const double d = std::remainder((cars[a]->courseDistance - cars[b]->courseDistance) / 65536.0, length);
                if (d >= 0 && d < 30) {
                    if (d < 3) before_[a][b] = true; // still beside
                    else if (!penalty_[a]) penalty_[a] = kPenaltySteps, passed_[a] = int8_t(b);
                }
            }
        }
    }
}

} // namespace gt2::sim

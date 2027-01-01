#pragma once
// The achievement for those who cannot brake without ABS: three lock-ups of one race, and off the road right after one of them.
#include <algorithm>

#include "game/sim/car_body.h"

namespace gt2game {
class LockWatch {
public:
    static constexpr int kLocks = 3, kHeld = 6, kSoon = 150; // 30 steps a second: a fifth of one counts as a lock-up, five to leave the road
    int Locks() const { return locks_; }
    // After each step of a race on tarmac. True once, when he has done it.
    bool Step(const gt2::sim::CarBody& b) {
        since_ = std::min(since_ + 1, 1 << 20);
        if (!b.lockUps || done_) return false;
        int still = 0, loose = 0;
        for (const auto& w : b.wheels) still += w.rimSpeed < b.forwardSpeed / 3, loose += w.surface >= 2;
        if (b.brake < 0xC00) held_ = 0, counted_ = false; // the pedal is up: the next one is another lock-up
        else if (b.forwardSpeed > 8 * 4096 && still && loose < 2) { // on the road, above 30 km/h
            if (++held_ >= kHeld && !counted_) counted_ = true, locks_++;
            if (counted_) since_ = 0;
        } else held_ = 0;
        return done_ = locks_ >= kLocks && loose >= 3 && since_ <= kSoon;
    }

private:
    int locks_ = 0, held_ = 0, since_ = 1 << 20;
    bool counted_ = false, done_ = false;
};
} // namespace gt2game

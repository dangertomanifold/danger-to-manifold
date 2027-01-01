#pragma once
// Watches the player's race for the moments of the film lines (game/career/movie_lines.h), a step of 1/30 s at a time. It only looks.
#include <algorithm>
#include <string>

#include "game/career/movie_lines.h"

namespace gt2game {
class RaceLines {
public:
    struct Now {
        std::string car;            // its model
        bool strip = false;         // the quarter mile
        bool own = true;            // the player drives
        bool dirt = false;          // a rally course
        double kmh = 0, rpm = 0, limitRpm = 0, throttle = 0; // throttle 0..1
        int gear = 0;
        bool manual = false;
        int loose = 0;              // wheels off the tarmac and the kerbs
        double done = 0, lap = 0, all = 0; // metres: driven, of a lap, of the race
        int place = 1, cars = 1;
        double behind = 1e9;        // seconds to the next car behind
        bool dead = false;          // a cylinder gave up, the computer holds the engine back, or it stopped
        bool hurt = false;          // the car is in a bad way
        bool finished = false;
        int home = 0;               // cars over the line
        bool red = false;           // a red light, by the player
    };
    void Reset() { *this = {}; }
    double Gap() const { return gap_; } // seconds between the first two over the line, < 0 = not yet

    void Step(const Now& n) {
        namespace lines = gt2::career::lines;
        step_++;
        if (n.home >= 1 && first_ < 0) first_ = step_;
        if (n.home >= 2 && gap_ < 0) gap_ = (step_ - first_) / 30.;
        if (step_ == 1) wasDead_ = n.dead, place_ = n.place, gear_ = n.gear;
        if (n.red && !red_) lines::Say(lines::kTooSoon);
        red_ = n.red;
        if (n.finished) {
            if (!finished_ && !n.strip) {
                if (took_ >= 0 && n.place == 1) lines::Say(lines::kHasta);
                else if (n.hurt) lines::Say(lines::kFlesh);
            }
            finished_ = true;
            return;
        }
        // The engine gives up, whoever drives.
        if (n.dead && !wasDead_) lines::Say(lines::kHouston);
        wasDead_ = n.dead;
        Shifts(n);
        if (!n.own) { off_ = 0, took_ = -1, followed_ = -1, place_ = n.place; return; }
        if (n.kmh > 300) lines::SayOnce(lines::kIAmSpeed, n.car);
        else if (n.kmh > 250) lines::SayOnce(lines::kNeedForSpeed, n.car);
        if (n.strip) return;
        off_ = !n.dirt && n.loose >= 3 && n.kmh > 30 ? off_ + 1 : 0;
        if (off_ == 30 * 4) lines::Say(lines::kRoads);
        if (n.cars > 1) Rivals(n);
        place_ = n.place;
    }

private:
    int step_ = 0, first_ = -1, gear_ = 0, place_ = 1, off_ = 0, short_ = 0, took_ = -1, apart_ = 0, since_ = 1000;
    double gap_ = -1, rpm_ = 0, followed_ = -1;
    bool wasDead_ = false, red_ = false, finished_ = false;
    double throttle_[8]{};

    // A change up long before the engine is done, with the foot down.
    void Shifts(const Now& n) {
        const double most = *std::max_element(std::begin(throttle_), std::end(throttle_));
        since_++;
        if (n.gear == gear_ + 1 && gear_ >= 1 && n.manual && n.own && n.limitRpm > 0 && most > .85 && since_ > 20) {
            const double at = rpm_ / n.limitRpm;
            if (n.strip ? at < .55 : at < .62) {
                if (n.strip) { if (!short_++) gt2::career::lines::Say(gt2::career::lines::kTooSoon); }
                else if (++short_ == 4) gt2::career::lines::Say(gt2::career::lines::kGranny);
            }
        }
        if (n.gear != gear_) since_ = 0;
        gear_ = n.gear, rpm_ = n.rpm, throttle_[step_ & 7] = n.throttle;
    }
    void Rivals(const Now& n) {
        // The lead taken in the last lap, and kept for a second.
        if (n.place == 1 && place_ > 1 && n.all - n.done <= std::min(n.lap, n.all / 2)) took_ = step_;
        if (n.place != 1) took_ = -1;
        if (took_ >= 0 && step_ - took_ >= 30) gt2::career::lines::Say(gt2::career::lines::kHasta), took_ = -1;
        // A rival on the bumper for a whole lap, two seconds of rest allowed.
        if (n.behind < 1.2) apart_ = 0;
        else apart_++;
        if (apart_ > 60 || n.place > place_ || n.kmh < 20) followed_ = -1;
        else if (followed_ < 0) { if (!apart_) followed_ = n.done; }
        else if (n.done - followed_ >= std::min(n.lap, 6000.) && n.lap > 0) gt2::career::lines::Say(gt2::career::lines::kShallNotPass), followed_ = -1;
    }
};
} // namespace gt2game

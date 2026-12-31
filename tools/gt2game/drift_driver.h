#pragma once
// B-Spec for a laugh: a driver who goes sideways through every corner. It drives the player's car the way a
// player does, with a stick, two pedals and the handbrake, on the Street physics; nothing about the car changes. Rivals, the
// ordinary B-Spec driver and every other mode know nothing of it.
#include <cstdint>
#include <span>
#include <vector>

#include "gt2formats/replay.h"
#include "game/sim/race_sim.h"

namespace gt2game::drift {

// The grip of the rear tyres in the show, for RaceSim::SetDriven: worn ones, so that any car goes sideways.
uint8_t LooseRear(const gt2::sim::CarBody& body);

struct Style {
    double angle = 32;        // degrees in a corner
    double grip = 0.92;       // the pace: the share of 1 g a corner is taken with
};

class Driver {
public:
    explicit Driver(const Style& style = {}) : style_(style) {}
    void Start(const gt2::sim::RaceSim& race, size_t car); // reads the course's driving line
    bool Ready() const { return !line_.empty(); }
    gt2::LogicalPad Pad(const gt2::sim::RaceSim& race, std::span<const uint16_t, 16> pedals); // once a step
    static constexpr int kEvery = 2; // steps it holds the pad still: hands are no faster, and a replay has room for a long race
    struct Seen { double want = 0, angle = 0, off = 0, pace = 0, kmh = 0; } seen; // for the checks

private:
    struct Hands { double stick = 0, gas = 0, brake = 0; bool handbrake = false, back = false; }; // the stick left positive, all 0..1
    Hands Drive(const gt2::sim::RaceSim& race);
    struct Point { double x = 0, y = 0, bend = 0, pace = 0; }; // metres, 1 / radius (left positive), m/s
    const Point& At(double metres) const;
    Style style_;
    size_t car_ = 0;
    std::vector<Point> line_;
    double length_ = 0, stick_ = 0, want_ = 0;
    int handbrake_ = 0, since_ = 1000, stuck_ = 0, back_ = 0, step_ = 0;
    gt2::LogicalPad pad_;
};
} // namespace gt2game::drift

#pragma once
// The width of the tyres, front and rear by themselves. The disc's own setup knows the width, but its tyres
// gain nothing from it: their grip follows the load in a straight line up to loads no road car reaches. Here a wider tyre
// grips more, as real ones do (the load on each centimetre is smaller), and weighs, turns and drags more. The sizes are
// counted from the tyres on the car, in steps of 10 mm, so each compound keeps the size it is sold in as its middle.
// CarConfig::byte4F keeps both numbers: the original stores the drivetrain row's torque split there (20..50 or 255) and
// never reads it. A car without a choice of its own is left exactly as it was.
#include <algorithm>
#include <cmath>
#include <cstdint>

#include "gt2formats/car_params.h"

namespace gt2::tyres {
constexpr int kNarrowest = -2, kWidest = 4, kSizes = kWidest - kNarrowest + 1; // steps of 10 mm
constexpr int kMark = 0x80;                                                    // + front + rear * kSizes, never the stock pair

constexpr int Pair(int front, int rear) { return front - kNarrowest + (rear - kNarrowest) * kSizes; }
constexpr bool Chosen(uint8_t b) { return b >= kMark && b < kMark + kSizes * kSizes; }
constexpr int Steps(const CarConfig& c, int axle) {
    if (!Chosen(c.byte4F)) return 0;
    const int pair = c.byte4F - kMark;
    return (axle ? pair / kSizes : pair % kSizes) + kNarrowest;
}
constexpr void Fit(CarConfig& c, int axle, int steps) {
    const int front = axle ? Steps(c, 0) : steps, rear = axle ? steps : Steps(c, 1);
    c.byte4F = uint8_t(front || rear ? kMark + Pair(front, rear) : 0xFF);
}

struct Size { int mm = 0, profile = 0, inches = 0; }; // 205/55 R16
// The size on the car, from its record and its configuration. The record keeps the size the tyres are sold in: the wheel
// stays as tall as it was, and the steps of the profile are too coarse to say so there.
inline Size SizeOf(const sim::CarParams& p, const CarConfig& c, int axle) {
    const int sold = p.rimCode[axle] * 10 + 5, mm = std::max(125, sold + Steps(c, axle) * 10), profile = p.tyreAspectCode[axle] * 5;
    return {mm, std::max(20, int(std::lround(profile * double(sold) / mm / 5)) * 5), p.tyreWidthCode[axle]};
}

// The grip of a tyre against one of another width at the same load: a tenth wider holds about 3 % more.
inline double Grip(double ratio) { return std::cbrt(ratio); }

inline void Apply(sim::CarParams& p, const CarConfig& c) {
    if (!Chosen(c.byte4F)) return;
    int all = 0;
    for (int axle = 0; axle < 2; axle++) {
        const int sold = p.rimCode[axle] * 10 + 5, mm = SizeOf(p, c, axle).mm;
        if (mm == sold) continue;
        const int steps = (mm - sold) / 10, grip = p.tyreGripPercent[axle] ? p.tyreGripPercent[axle] : 100;
        p.tyreGripPercent[axle] = uint8_t(std::clamp<long>(std::lround(grip * Grip(double(mm) / sold)), 1, 255));
        p.wheelInertia[axle] = uint8_t(std::clamp<long>(std::lround(p.wheelInertia[axle] * (1 + .01 * steps)), 1, 255));
        all += steps;
    }
    p.weightKg = int16_t(p.weightKg + std::lround(all * 1.2)); // 600 g of tyre and rim a wheel
    p.dragCoefficient100 = uint8_t(std::clamp<long>(p.dragCoefficient100 + std::lround(all * .15), 1, 255));
}
} // namespace gt2::tyres

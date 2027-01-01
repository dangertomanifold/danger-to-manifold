#pragma once
// Ours: what the large motor of the player's pad gets from the road. The original sends it CarBody::loadSoundLevel, which also holds the plain pull and the plain braking
// of the front wheels: with front or four wheel drive that is 20..85 of 255 for as long as the throttle is open. The DualShock's heavy motor hardly turned at that; the pads
// of today buzz without a break, and a worn driveshaft cannot be told from it. So only what happens counts here: bumps, kerbs, walls, wheels that spin or lock.
#include <algorithm>
#include <cmath>
#include <cstdint>

#include "game/sim/car_body.h"

namespace gt2::sim {
constexpr double kRumbleSteady = 30;                 // of 255: what the dampers do on a smooth road
constexpr double kRumbleSlip = .15, kRumbleFull = .5; // slip ratio: from here a wheel slides, from there it is all of kRumbleSlide
constexpr double kRumbleSlide = 90;
constexpr double kRumbleKerb = 2; // it used to come on top of the pull: as strong as before without it

inline uint8_t PadRumble(const CarBody& body) {
    double road = 0, kerb = 0, slip = 0;
    for (size_t i = 0; i < 4; i++) {
        const Wheel& w = body.wheels[i];
        if (w.load == 0) continue;
        slip = std::max(slip, std::abs(w.slipRatio) / 4096.);
        if (body.scriptedControl != 0) continue;
        road += std::clamp(w.damperForce / 12., 0., 4096.) / 16; // as in UpdateWheelEffects
        if (i < 2 && w.surface == 1) kerb += std::min(std::abs(w.load / 8. * (body.forwardSpeed / 64.)) / 4096, 1024.) / 16;
    }
    double level = road <= kRumbleSteady ? 0 : (road - kRumbleSteady) * 255 / (255 - kRumbleSteady);
    level += kRumbleKerb * kerb;
    if (std::abs(body.forwardSpeed) > 2 * 4096) level = std::max(level, kRumbleSlide * std::clamp((slip - kRumbleSlip) / (kRumbleFull - kRumbleSlip), 0., 1.));
    if (body.impactHold != 0) level = std::max(level, (body.impactHold * 8 + 0x400) / 16.);
    return uint8_t(std::lround(std::min(level, 255.)));
}
} // namespace gt2::sim

#pragma once
#include "platform/input/steering_feedback.h"
#include "game/sim/car_body.h"
#include "game/sim/car_setup.h"
#include "platform/input/wheel_mixer.h"
#include <cmath>
#include <cstring>

namespace gt2game {
inline gt2::input::wheel::FeedbackFrame WheelFeedbackOf(const gt2::sim::CarBody& body, bool street = false) {
    using namespace gt2::input::wheel;
    FeedbackFrame frame;
    constexpr float radians = 6.28318530717958647692f / 4096.f;
    frame.roadWheelLockRadians = std::abs(float(body.steerLock)) * radians;
    gt2::sim::AxleTyreBlock tyre;
    static_assert(sizeof(tyre) == sizeof(body.tyres[0]));
    std::memcpy(&tyre, &body.tyres[0], sizeof(tyre));
    float slope = 0, peak = 0;
    const size_t count = std::min<size_t>(tyre.slipAngleCount, 8);
    for (size_t i = 0; i < count; ++i) {
        const float factor = std::max(0.f, tyre.slipAngleYs[i] / 4096.f);
        peak = std::max(peak, factor);
        if (slope == 0 && tyre.slipAngleXs[i] > 0 && factor > 0)
            slope = factor / (tyre.slipAngleXs[i] * radians);
    }
    for (size_t i = 0; i < frame.front.size(); ++i) {
        const auto& source = body.wheels[i]; auto& target = frame.front[i];
        target.grounded = source.load > 0 && !(source.contactFlags & 1);
        // Setup uses 4 mass units/kg and weight = mass*9.8: forces are 4 units/N.
        target.loadN = source.load * .25f;
        target.nominalLoadN = (body.sprungWeightPerAxle[0] * .5f + body.suspension[0].staticLoad) * .25f;
        target.lateralForceN = source.lateralForce * .25f;
        const float gripN = std::max(0.f, source.gripForce * .25f);
        // Our physics keeps the sideways share of a combined slip there, the disc's the limit of the curve (street_physics.h).
        const float across = std::max(0.f, source.slipRatioGrip / 4096.f);
        target.lateralCapacityN = gripN * (street ? peak * across : std::min(peak, across));
        target.corneringStiffness = gripN * slope;
        const float steer = source.steerAngle * radians;
        const float forward = source.contactForwardSpeed / 4096.f, lateral = source.contactLateralSpeed / 4096.f;
        target.rollingSpeed = std::cos(steer) * forward - std::sin(steer) * lateral;
        target.slipRadians = std::remainder(steer - std::atan2(-lateral, forward), 3.14159265358979323846f);
    }
    return frame;
}
// What the road and the front tyres tell the hands besides the steering torque.
inline gt2::input::wheel::RoadFeel RoadFeelOf(const gt2::sim::CarBody& body, bool grinds) {
    gt2::input::wheel::RoadFeel road;
    constexpr float radians = 6.28318530717958647692f / 4096.f;
    road.speed = std::hypot(float(body.forwardSpeed), float(body.lateralSpeed)) / 4096.f;
    gt2::sim::AxleTyreBlock tyre;
    std::memcpy(&tyre, &body.tyres[0], sizeof(tyre));
    float peak = 0, peakAngle = 0;
    for (size_t i = 0; i < std::min<size_t>(tyre.slipAngleCount, 8); ++i)
        if (tyre.slipAngleYs[i] > peak) peak = tyre.slipAngleYs[i], peakAngle = tyre.slipAngleXs[i] * radians;
    peakAngle = std::clamp(peakAngle, .07f, .2f);
    float slip = 0;
    for (size_t i = 0; i < 2; ++i) {
        const auto& wheel = body.wheels[i];
        if (wheel.load <= 0 || (wheel.contactFlags & 1)) continue;
        if (wheel.surface == 1) road.kerb[i] = 1;
        else if (wheel.surface > 1) road.loose += .5f;
        const float steer = wheel.steerAngle * radians;
        slip = std::max(slip, std::abs(std::remainder(steer - std::atan2(-float(wheel.contactLateralSpeed), float(wheel.contactForwardSpeed)), 3.14159265358979323846f)));
    }
    if (road.speed > 3) road.slide = std::clamp((slip / peakAngle - 1) / 1.5f, 0.f, 1.f);
    road.bump = (body.wheels[0].travelVelocity - body.wheels[1].travelVelocity) / 4096.f;
    if (body.contactFlags & 3) road.hit = std::clamp(road.speed / 15, .2f, 1.f);
    road.grind = grinds;
    return road;
}
}

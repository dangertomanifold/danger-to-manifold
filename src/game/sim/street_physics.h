#pragma once
// The "Street" physics: one tyre model for grip, the limit and the drift, for the cars driven with a pad.
// The original evaluates the slip ratio and the slip angle by themselves: a tyre keeps its whole side grip at any angle, and
// loses it suddenly once the wheel spins. Here both slips share one friction circle. Up to the peak each direction follows
// the car's own curves, so the grip, the stiffness and the braking of a car stay its own; past the peak the force turns
// smoothly against the direction the tyre slides in and drops a little. Wheelspin therefore costs side grip gradually and
// the throttle sets the angle of a slide. The car never steers for the driver.
// The AI, licence tests, time trials, the quarter mile and network races keep the original (RaceSim::SetStreetPhysics).
// Only + - * / and square roots, so a recorded input always gives the same race.
#include <algorithm>
#include <cmath>
#include <cstdint>

#include "game/sim/car_body.h"
#include "game/sim/drivetrain.h"
#include "game/sim/fixed.h"
#include "game/sim/trig.h"
#include "game/sim/tyres.h"

namespace gt2::sim::street {
constexpr double kPeakAngle = 108;       // 9.5 degrees: the slip angle of the largest side force (angle units, 4096 per turn)
constexpr double kPeakTangent = 0.1673;  // its tangent
constexpr double kSideGrip = 0.95;       // the original corners a little below its curve: the lap times stay comparable
constexpr double kSideDrop = 0.12, kDriveDrop = 0.15; // the share of the force lost in a full slide
constexpr double kSpinDrop = 0.5;        // the same for a wheel the engine spins: hot rubber on its own smoke, a quarter less at five peak slips
constexpr double kRearOnGas = 0.1;       // what a light brake does to the rear wheels while the engine drives them
constexpr double kDropWidth = 4;         // how slowly it goes, in peak slips
constexpr double kSlideFrom = 57, kSlideFull = 160; // 5 and 14 degrees at the rear axle: from grip to a slide
constexpr double kCaster = 0.25;         // how far the wheels lean into a slide by themselves; the rest is the driver's
constexpr double kCounterReach = 60;     // 5 degrees: how far past the slide a full stick turns the wheels; more swings the car over
constexpr double kHomeRate = 2;          // how much faster the wheels come back and catch a slide than they turn in
constexpr double kSwingDamping = 2;      // the share of the swing damped a second in a full slide
constexpr double kSwingGrip = 0.5;       // how much of that while the car grips: it settles after a turn-in

constexpr double kTransfer = 2.1;        // the weight that moves on the brakes, in the original's: it has the centre of gravity at 0.2 m, not 0.5
constexpr double kGasTransfer = 1.6;     // the same on the gas: with all of it these tyres hook up and the throttle opens no slide any more
constexpr double kRearSide = 0.95;       // the side grip of the rear tyres: what the weight on the gas gives them, so the balance of a car stays its own
// A front-wheel drive car pulls itself round and runs wide on the gas; its light rear follows and only loosens a little off
// the throttle or on the brakes. The original's tyres and the transfer above would swing it like a rear-wheel drive car.
constexpr double kPullSide = 0.88;       // the side grip of the front tyres
constexpr double kPullOnGas = 0.15;      // what a full throttle takes of it, besides the friction circle
constexpr double kFollowSide = 1.0;      // the side grip of the rear tyres
constexpr double kPullTransfer = 1.6;    // the weight that moves on the brakes
constexpr double kDive = 1.4;            // how much of it goes through the springs and shows on the body; the arms carry the difference at once
constexpr int kShowLock = 626;             // 55 degrees for the B-Spec driver's drift show
constexpr double kLaunchPull = 0.05;     // the drive that is left over before a braked axle at rest breaks loose, of the brakes

inline double Curve(const CurveS16& c, double x) {
    if (x <= c.xs[0]) return c.ys[0];
    for (uint32_t k = 1; k < c.count; k++)
        if (x < c.xs[k]) return c.ys[k - 1] + (x - c.xs[k - 1]) * (c.ys[k] - c.ys[k - 1]) / (c.xs[k] - c.xs[k - 1]);
    return c.ys[c.count - 1];
}
// What is left of the peak force at `slip` peak slips.
inline double Falloff(double slip, double drop) { return slip <= 1 ? 1 : 1 - drop * (slip - 1) / (slip - 1 + kDropWidth); }

inline bool PulledByFront(const CarBody& body) { return body.driveType == 1 && body.looseRear == 0; } // the B-Spec drift show swings any car

// The forces of the four tyres, in place of physics_core's passes C and D (the creep at standstill stays there).
inline void TyreForces(CarBody& body, CarScratch& block, const AxleTyreCurves curves[2]) {
    const bool pulled = PulledByFront(body);
    const double front = pulled ? kPullSide - kPullOnGas * std::clamp(body.effectiveThrottle / 4096., 0., 1.) : 1, rear = pulled ? kFollowSide : kRearSide;
    for (uint32_t w = 0; w < 4; w++) {
        Wheel& wheel = body.wheels[w];
        WheelScratch& record = block.wheels[w];
        const AxleTyreCurves& axle = curves[w >> 1];
        const AxleTyreParams& tyre = body.tyres[w >> 1];
        const bool spins = record.slipMode >= 0;
        const double peakRatio = std::max(200., std::abs(double(spins ? tyre.peakSlipRatioNeg : tyre.peakSlipRatioPos)));
        const double along = std::abs(double(record.slipRatio)) / peakRatio;
        // The side slip against the faster of the road and the rim: a spinning wheel slides mostly along itself.
        const double c = record.steerCos / 4096., s = record.steerSin / 4096.;
        const double road = c * wheel.contactForwardSpeed - s * wheel.contactLateralSpeed;
        const double side = s * wheel.contactForwardSpeed + c * wheel.contactLateralSpeed;
        const double reference = std::max({std::abs(road), std::abs(double(wheel.rimSpeed)), 4096.});
        const double across = std::abs(side) / reference / kPeakTangent;
        const double slip = std::sqrt(along * along + across * across);
        double drive = 0, lateral = 0;
        if (slip > 1e-9) {
            const double reach = std::min(slip, 1.);
            drive = Curve(axle.slipRatioForce, (record.slipRatio < 0 ? -1 : 1) * reach * peakRatio) * Falloff(slip, spins ? kSpinDrop : kDriveDrop) * along / slip;
            lateral = Curve(axle.slipAngleForce, reach * kPeakAngle) * Falloff(slip, kSideDrop) * across / slip;
        }
        const double grip = w >= 2 && body.looseRear != 0 ? wheel.gripForce * (body.looseRear / 200.) : wheel.gripForce;
        lateral *= wheel.slipBlend / 4096. * kSideGrip * (w < 2 ? front : rear);
        record.slipForce = int16_t(drive);
        wheel.slipRatioAbs = int16_t(std::abs(int(record.slipRatio)));
        wheel.slipRatioGrip = int16_t(4096 * (slip > 1e-9 ? across / slip : 1));
        wheel.lateralFactorAbs = int16_t(lateral);
        const int32_t force = int32_t(drive / 4096 * grip) * (record.slipSign < 0 ? -1 : 1);
        const int32_t scaled = Mul12Wide(wheel.slipScale, force);
        record.driveForce = spins ? scaled : 0, record.brakeForce = spins ? 0 : scaled;
        wheel.driveForce = spins ? force : 0, wheel.brakeForce = spins ? 0 : force;
        wheel.lateralForce = int32_t(lateral / 4096 * grip) * (side < 0 ? -1 : 1);
    }
}

// 0 = the car grips, 1 = it slides: from the slip angle of the rear axle.
inline double Slide(const CarBody& body) {
    if (body.forwardSpeed < 3 * 4096) return 0;
    const double angle = std::abs(body.wheels[2].slipAngle + body.wheels[3].slipAngle) / 2.;
    const double t = std::clamp((angle - kSlideFrom) / (kSlideFull - kSlideFrom), 0., 1.);
    return t * t * (3 - 2 * t);
}

// The stick's steering, after UpdatePlayerInput has read the rest of the pad. `before` is the wheel angle of the last step.
// The driver steers. Into the corner the stick has the original's range, the limit of the speed, sliding or not. To the other
// side the range reaches past the direction the front tyres move in, so there is always enough lock to catch a slide, and
// somebody has to ask for it. A released stick leaves only the caster: the wheels lean into the slide a little.
inline void Steer(CarBody& body, const PadRecord& pad, int32_t stepTime, const InputTuning& tuning, const CurveS16& limits, int before) {
    const double speed = std::abs(double(body.forwardSpeed)) * 461 / 4096;
    const double limit = Curve(limits, std::min(speed, 32767.));
    const double slide = Slide(body), lock = std::max(body.steerRate, int16_t(body.looseRear != 0 ? kShowLock : 478)); // 42 degrees; an angle kit has 60
    double front = (body.wheels[0].slipAngle + body.wheels[1].slipAngle) / 2.;
    if (body.forwardSpeed < 3 * 4096) front = 0;
    const double centre = std::clamp(front * kCaster * slide, -lock, lock);
    const double left = std::clamp(std::max(limit, front + kCounterReach), centre, lock), right = std::clamp(std::min(-limit, front - kCounterReach), -lock, centre);
    double stick = pad.steer;
    if (pad.flags & 1) {
        const double x = std::min(1., std::abs(stick) / 4096);
        const double curved = pad.flags & 8 ? InterpolateS16(tuning.steerCurve, int16_t(std::abs(int(pad.steer)))) / 4096. : x * x;
        const bool counter = stick * front > 0; // finer into the corner, direct against a slide
        stick = (curved + (x - curved) * (counter ? slide : 0)) * (stick < 0 ? -1 : 1);
    } else {
        stick = stick > 0 ? 1 : stick < 0 ? -1 : 0;
    }
    const double target = centre + (stick > 0 ? left - centre : centre - right) * stick;
    // Digital steering builds up over about a quarter of a second, the stick turns the wheels at 130 degrees a second, and
    // faster back to the middle and against a slide: that is where the driver is in a hurry.
    const bool home = std::abs(target) < std::abs(double(before)) || target * front > 0;
    const double rate = (pad.flags & 1 ? 1479 : 700) * (home ? kHomeRate : 1) * (lock / 478);
    const double step = rate * stepTime / 65536;
    body.steerAngle = int16_t(std::clamp(target, before - step, before + step));
    body.steerLimitPos = int16_t(left), body.steerLimitNeg = int16_t(right);
    body.steerBlend = int16_t(4096 * slide);
}

// A slide grows and swings back in the driver's time: the yaw that turns the car against its own path is damped, whichever
// way it goes. It holds no angle and picks no direction, it only leaves time for the hands.
inline void DampSwing(CarBody& body, int32_t stepTime) {
    const double slide = std::max(Slide(body), kSwingGrip), u = body.forwardSpeed / 4096., v = body.lateralSpeed / 4096.;
    if (u < 3 || body.airborne != 0) return;
    const double path = -(u * body.lateralAccel - v * body.forwardAccel) / 4096 / (u * u + v * v); // rad a second
    const double swing = body.yawRate - path * 128 * 4096 / 6.283185307179586;
    body.yawRate = int32_t(body.yawRate - swing * std::min(1., kSwingDamping * slide * stepTime / 65536));
}

// The weight goes to the front wheels on the brakes and to the rear ones on the gas. The springs carry kDive of it (race_sim.cpp
// gives them the longer lever for the time of the suspension pass), this is the rest: at once, without moving the body.
inline void ShiftWeight(CarBody& body, int16_t lever) {
    double shift = ((body.netLongitudinalForce > body.externalLongForce ? kGasTransfer : PulledByFront(body) ? kPullTransfer : kTransfer) - kDive) * lever / 4096 * (body.netLongitudinalForce - body.externalLongForce); // per wheel, to the rear
    auto& w = body.wheels;
    if (body.airborne != 0) return;
    const double spare = std::max(0., double(shift > 0 ? std::min(w[0].load, w[1].load) : std::min(w[2].load, w[3].load)));
    shift = std::clamp(shift, -.8 * spare, .8 * spare);
    for (int k = 0; k < 4; k++) if (w[k].load > 0) w[k].load += int32_t(k < 2 ? -shift : shift);
}

// Gas and a light brake together, rear-wheel drive: the front wheels hold the car, the rear ones may go on spinning. The original's
// rear brakes are three times as strong as real ones, which only its anti-lock hides; under the engine a touch of them stalls the wheels.
// A full pedal has all of them.
inline double RearBrakeOnGas(const CarBody& body) {
    if (body.driveType != 0) return 1;
    const double gas = std::clamp(body.effectiveThrottle / 2048., 0., 1.), pedal = std::clamp(body.brake / 4096., 0., 1.);
    return 1 - gas * (1 - kRearOnGas) * (1 - pedal * pedal);
}

// The original holds a braked axle at rest whatever the engine does, so a touch of the brake ends a burnout. Here it only holds as
// long as the brakes are stronger: past that the axle gets the first turn, and the brakes take their part from there.
inline void BreakLoose(CarBody& body, int32_t brakes) {
    const uint32_t axle = body.primaryAxle & 1;
    if (body.axleSpeed[axle] != 0 || body.clutchState == 0 || body.effectiveThrottle < 0x400 || body.forwardGears < 3) return;
    const double drive = body.effectiveThrottle / 4096. * body.engineTorque * std::abs(body.gearRatio[body.gear]) / 4096;
    if (drive * (1 - kLaunchPull) > brakes) body.axleSpeed[axle] = body.wheels[axle * 2].rimSpeed = body.wheels[axle * 2 + 1].rimSpeed = body.gear == 0 ? -64 : 64;
}

// For the drift scores to come: the angle between where the car points and where it goes, in degrees, left positive.
inline double DriftAngle(const CarBody& body) {
    if (std::abs(body.forwardSpeed) + std::abs(body.lateralSpeed) < 2 * 4096) return 0;
    return Atan2(-body.lateralSpeed, body.forwardSpeed) * 360. / 4096;
}
} // namespace gt2::sim::street

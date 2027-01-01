#pragma once
// What a racing wheel's motor does between two steps of the physics. The steering torque comes 30 times a second and is drawn
// out into a smooth line; kerbs, the road, sliding tyres and a grinding gearbox are added on top, several hundred times a second.
// Free of Windows: wheel_hardware.cpp sends the result to the motor.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace gt2::input::wheel {
struct WheelFeel { // per cent
    int minimum = 4;  // the motor's weakest push that still moves the rim
    int kerbs = 50, road = 35, slip = 40;
};
// The surface and the tyres in one step of the race.
struct RoadFeel {
    float speed = 0;                     // m/s
    std::array<float, 2> kerb{};         // left and right front wheel: 0 or the share of its load on a kerb
    float loose = 0;                     // the share of the front wheels on grass, sand or gravel
    float bump = 0;                      // the difference of the front wheels' spring travel speed, m/s; + = the left one is pushed up
    float slide = 0;                     // 0 = the front tyres grip, 1 = they slide
    float hit = 0;                       // a wall or another car, 0..1
    bool grind = false;                  // teeth on teeth in the gearbox
};
enum class MixerSource { Torque, Minimum, Kerbs, Road, Slip };

class ForceMixer {
public:
    void Reset() { *this = ForceMixer(); }
    // A new step of the race. `torque` -1..1 of the motor's full force before the strength; beyond .7 it is bent to stay below 1.
    // `stiffness`: how much of it a rim turned by 450 degrees would change with the tyres as they are now.
    void Step(float torque, const RoadFeel& road, float stiffness = 0) {
        stiffness_ = std::isfinite(stiffness) ? std::clamp(stiffness, 0.f, 40.f) : 0.f;
        from_ = at_, to_ = std::isfinite(torque) ? std::clamp(torque, -4.f, 4.f) : 0.f, since_ = 0, age_ = 0;
        road_ = road, hit_ = std::max(hit_, std::clamp(road.hit, 0.f, 1.f));
        running_ = true;
    }
    void Try(MixerSource source) { tried_ = source, trial_ = kTrial; }
    bool Trying() const { return trial_ > 0; }
    bool Running() const { return running_ || trial_ > 0; }
    // `position` of the rim in shares of the car's lock (beyond 1: past it), `velocity` in turns of 450 degrees a second. gain, damping: per cent.
    float Mix(float dt, float position, float velocity, const WheelFeel& feel, int gain, int damping) {
        dt = std::clamp(dt, 0.f, .05f);
        since_ += dt, age_ += dt, clock_ += dt;
        if (age_ > kStale) running_ = false; // the race stands still: nothing may hold the rim
        float torque = 0, shake = 0;
        if (trial_ > 0) {
            trial_ -= dt;
            const float ease = std::clamp(std::min(trial_, kTrial - trial_) * 8, 0.f, 1.f);
            RoadFeel road; road.speed = 25;
            if (tried_ == MixerSource::Torque) torque = .8f * std::sin(6.2832f * (kTrial - trial_) / kTrial);
            if (tried_ == MixerSource::Minimum) torque = .02f * (std::fmod(trial_, .5f) < .25f ? 1.f : -1.f);
            if (tried_ == MixerSource::Kerbs) road.kerb = {1, 1};
            if (tried_ == MixerSource::Road) road.loose = 1;
            if (tried_ == MixerSource::Slip) road.slide = 1;
            torque *= ease, shake = ease * Shake(road, feel, dt);
            velocity = 0;
        } else if (running_) {
            at_ = from_ + (to_ - from_) * std::min(1.f, since_ / kStep);
            // The torque belongs to a rim a few hundredths of a second ago. Left like that it would push a rim let go further and further;
            // what the hands did since then is known here, so the part of it that follows from them comes at once.
            torque = at_ - std::clamp(stiffness_ * velocity * kLate, -.8f, .8f), shake = Shake(road_, feel, dt);
        } else {
            at_ *= std::max(0.f, 1 - 12 * dt);
            torque = at_, hit_ = 0;
        }
        const float strength = std::clamp(gain, 0, 100) * .01f;
        if (strength <= 0) return 0;
        float force = Soft(torque + shake) * strength;
        // The smallest force lifts all the others over the friction of gears and belts; through the middle it fades in, or the rim would rattle.
        const float least = std::clamp(feel.minimum, 0, 30) * .01f, size = std::abs(force);
        if (least > 0 && size > 0) force = (force < 0 ? -1.f : 1.f) * (least * std::min(1.f, size / (strength * .015f)) + size * (1 - least));
        force -= std::clamp(velocity, -8.f, 8.f) * std::clamp(damping, 0, 100) * .002f * strength * 4;
        // The end of the car's lock is an end for the hands, too.
        if (const float over = std::abs(position) - 1; over > 0 && running_) force += (position > 0 ? -1.f : 1.f) * std::min(1.f, over * 12) * std::max(strength, .3f);
        return std::clamp(force, -1.f, 1.f);
    }
    // Forces near the motor's end come closer to it ever more slowly: a limit that was simply cut off would feel like nothing at all.
    static float Soft(float force) {
        const float size = std::abs(force);
        return size <= .7f ? force : (force < 0 ? -1.f : 1.f) * (.7f + .3f * std::tanh((size - .7f) / .3f));
    }
    static constexpr float kStep = 1.f / 30, kStale = .2f, kLate = .065f, kTrial = 1.2f;
private:
    float Shake(const RoadFeel& r, const WheelFeel& feel, float dt) {
        const float rolling = std::clamp(r.speed / 4, 0.f, 1.f);
        const auto wave = [&](int k, float hertz) { phase_[size_t(k)] = std::fmod(phase_[size_t(k)] + hertz * dt, 1.f); return std::sin(6.2832f * phase_[size_t(k)]); };
        float out = 0;
        // Kerbs: a ridge every 0.6 m, each side pulls its own way first.
        const float left = r.kerb[0], right = r.kerb[1], kerb = std::max(left, right);
        const float ridge = wave(0, std::clamp(r.speed / .6f, 6.f, 42.f));
        if (kerb > 0) out += feel.kerbs * .01f * rolling * std::min(1.5f, kerb) * (.5f * ridge + .12f * (right - left));
        // Off the road: uneven, slow. On it only what the springs do.
        const float rough = .6f * wave(1, std::clamp(r.speed * .55f, 4.f, 19.f)) + .4f * wave(2, std::clamp(r.speed * .83f, 5.f, 27.f));
        out += feel.road * .01f * (.45f * std::clamp(r.loose, 0.f, 1.f) * rolling * rough + std::clamp(r.bump * .8f, -.5f, .5f));
        // Rubber that slides stutters.
        out += feel.slip * .01f * .3f * std::clamp(r.slide, 0.f, 1.f) * rolling * wave(3, 24);
        if (r.grind) out += .22f * wave(4, 31);
        if (hit_ > 0) out += feel.road * .01f * 1.2f * hit_ * wave(5, 17), hit_ = std::max(0.f, hit_ - dt * 4);
        return out;
    }
    float from_ = 0, to_ = 0, at_ = 0, since_ = 0, age_ = 0, clock_ = 0, hit_ = 0, trial_ = 0, stiffness_ = 0;
    std::array<float, 6> phase_{};
    RoadFeel road_;
    MixerSource tried_ = MixerSource::Torque;
    bool running_ = false;
};
}

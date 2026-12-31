#pragma once
// Ours: the right stick looks around the car while driving. The stick's direction is the direction of the view (right =
// look right, down = look behind) and the camera returns behind the car when the stick is released. Display only: it turns
// the finished projection of a frame, so the camera object, the physics, replays and the other cars never see it.
#include "game/camera/race_camera.h"
#include "platform/input/ps1_pad.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>

namespace gt2game {

// Is the right stick free on this pad? `table` = the key table in use (ps1_pad.h, 11 functions): a player who steers or
// brakes with that stick in the original's key configuration keeps it.
inline bool RightStickInKeyTable(std::span<const uint8_t> table) {
    return std::any_of(table.begin(), table.end(), [](uint8_t e) { return e >= 0x80 && (e & 0x1F) < 2; });
}

class LookAround {
public:
    static constexpr float kPi = 3.14159265f;
    // The view angle the stick asks for: 0 ahead, positive to the right, +-pi behind. A light push turns part of the way.
    static float Target(const gt2::input::Ps1PadFrame& pad) {
        if (pad.type != gt2::input::kTypeAnalog && pad.type != gt2::input::kTypeAnalogJoystick) return 0;
        const float x = (float(pad.analog[0]) - 128) / 127, y = (float(pad.analog[1]) - 128) / 127;
        const float push = std::clamp((std::hypot(x, y) - kDeadZone) / (kFullPush - kDeadZone), 0.f, 1.f);
        return push > 0 ? std::atan2(x, -y) * push * push * (3 - 2 * push) : 0;
    }
    void Reset() { yaw_ = speed_ = 0; arm_ = 1; }
    void Update(float target, float seconds) {
        seconds = std::clamp(seconds, 0.f, .1f);
        // The short way round: a stick rolled through "down" goes on turning, and a release returns by the nearer side.
        yaw_ = std::remainder(yaw_, 2 * kPi);
        const float goal = yaw_ + std::remainder(target - yaw_, 2 * kPi);
        // A critically damped spring, exact for any frame time.
        const float offset = yaw_ - goal, push = speed_ + kStiffness * offset, decay = std::exp(-kStiffness * seconds);
        yaw_ = goal + (offset + push * seconds) * decay;
        speed_ = (speed_ - kStiffness * push * seconds) * decay;
        if (target == 0 && std::abs(yaw_) < .002f && std::abs(speed_) < .02f) yaw_ = speed_ = 0;
        seconds_ = seconds;
    }
    bool Active() const { return yaw_ != 0; }
    float Yaw() const { return yaw_; }
    bool Behind() const { return std::abs(std::remainder(yaw_, 2 * kPi)) > kPi / 2; }

    // A view fixed to the car (cockpit, bonnet): the head turns where it is, about the car's own up axis.
    void TurnHead(gt2::camera::CameraProjection& p, const float model[16]) const {
        const Vec up = Unit({model[4], model[5], model[6]});
        const Vec eye = Of(p.eye), right = Turn(Of(p.right), up), top = Turn(Of(p.up), up), forward = Turn(Of(p.forward), up);
        Set(p, eye, right, top, forward);
    }

    // A chase view: the camera swings round the car. `height(x, y, z, out)` gives the course's height at a point (metres),
    // false where there is none, i.e. behind a wall; the camera stays on the course's side of it and above the ground.
    template<class Height>
    void Orbit(gt2::camera::CameraProjection& p, const float model[16], Height height) {
        const Vec pivot{model[12], model[13], model[14]}, axis = Of(p.up);
        const Vec offset = Sub(Of(p.eye), pivot);
        const float lift = Dot(offset, axis);
        const Vec post = Add(pivot, axis, lift), reach = Turn(Add(offset, axis, -lift), axis);
        float free = 1, ground = 0;
        if (height(pivot[0], pivot[1], pivot[2], ground)) {
            constexpr int kProbes = 12;
            for (int i = 1; i <= kProbes; ++i) {
                const float at = float(i) / kProbes;
                const Vec point = Add(pivot, reach, at);
                if (height(point[0], point[1], point[2], ground)) continue;
                free = float(i - 1) / kProbes;
                break;
            }
        }
        // Fades in with the angle: straight behind the car the camera is exactly the game's own.
        const float share = std::min(1.f, std::abs(std::remainder(yaw_, 2 * kPi)) / .5f);
        const float wanted = std::max(free, kShortestArm);
        arm_ += (wanted - arm_) * (1 - std::exp(-(wanted < arm_ ? 14.f : 4.f) * seconds_));
        Vec eye = Add(post, reach, std::lerp(1.f, arm_, share));
        if (height(eye[0], pivot[1], eye[2], ground)) eye[1] += share * std::max(0.f, ground + kClearance - eye[1]);
        const Vec forward = Turn(Of(p.forward), axis);
        // A level horizon, like the game's own chase cameras.
        const Vec right = Unit(Cross(forward, {0, 1, 0}));
        Set(p, eye, right, Cross(right, forward), forward);
        seconds_ = 0; // one frame's worth of easing per Update
    }

private:
    using Vec = std::array<float, 3>;
    static constexpr float kDeadZone = .25f, kFullPush = .85f, kStiffness = 11.f, kShortestArm = .5f, kClearance = .7f;
    float yaw_ = 0, speed_ = 0, arm_ = 1, seconds_ = 0;

    static Vec Of(const float v[3]) { return {v[0], v[1], v[2]}; }
    static float Dot(const Vec& a, const Vec& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
    static Vec Add(const Vec& a, const Vec& b, float s) { return {a[0] + b[0] * s, a[1] + b[1] * s, a[2] + b[2] * s}; }
    static Vec Sub(const Vec& a, const Vec& b) { return Add(a, b, -1); }
    static Vec Cross(const Vec& a, const Vec& b) { return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}; }
    static Vec Unit(const Vec& a) { return Add({}, a, 1 / std::sqrt(std::max(1e-12f, Dot(a, a)))); }
    // Clockwise seen from above, i.e. to the driver's right.
    Vec Turn(const Vec& v, const Vec& axis) const {
        const float c = std::cos(yaw_), s = -std::sin(yaw_);
        return Add(Add(Add({}, v, c), Cross(axis, v), s), axis, Dot(axis, v) * (1 - c));
    }
    // New axes and eye; what the rows hold besides them (the window's scale and centre) is kept.
    static void Set(gt2::camera::CameraProjection& p, const Vec& eye, const Vec& right, const Vec& up, const Vec& forward) {
        for (auto& row : p.rows) {
            const Vec old{row[0], row[1], row[2]};
            const float r = Dot(old, Of(p.right)), u = Dot(old, Of(p.up)), f = Dot(old, Of(p.forward));
            for (int k = 0; k < 3; ++k) row[k] = r * right[k] + u * up[k] + f * forward[k];
            row[3] = -(row[0] * eye[0] + row[1] * eye[1] + row[2] * eye[2]);
        }
        for (int k = 0; k < 3; ++k) p.eye[k] = eye[k], p.right[k] = right[k], p.up[k] = up[k], p.forward[k] = forward[k];
    }
};

} // namespace gt2game

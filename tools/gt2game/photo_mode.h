#pragma once
// Ours: the photo mode of the pause. The race stands still, the display is gone, and the camera goes round the car: the
// right stick turns it, the left one moves what it looks at, the triggers bring it closer. Display only, like LookAround:
// it replaces the finished projection of a frame; the camera object, the simulation and the replay never see it.
#include "game/camera/race_camera.h"
#include "platform/input/ps1_pad.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace gt2game {

class PhotoCamera {
public:
    using Vec = std::array<float, 3>;
    struct Move { float turn = 0, tilt = 0, side = 0, lift = 0, zoom = 0; }; // -1..1: view right, view up, picture right, up, closer
    static constexpr float kNearest = 3, kFarthest = 14, kWide = 240, kTele = 720, kClearance = .25f, kLowest = -.45f, kHighest = 1.35f, kReach = 3;

    static Move Read(const gt2::input::Ps1PadFrame& pad) {
        Move m;
        const auto stick = [&](size_t at, float& x, float& y) {
            const float a = (float(pad.analog[at]) - 128) / 127, b = (float(pad.analog[at + 1]) - 128) / 127, push = std::hypot(a, b);
            const float on = std::clamp((push - .2f) / .75f, 0.f, 1.f);
            if (on > 0) x = a / push * on * on, y = -b / push * on * on; // gentle at first: a photo wants small corrections
        };
        if (pad.type == gt2::input::kTypeAnalog || pad.type == gt2::input::kTypeAnalogJoystick) stick(0, m.turn, m.tilt), stick(2, m.side, m.lift);
        using namespace gt2::input::ps1;
        const auto trigger = [&](uint8_t travel, uint16_t button) { return pad.pressure ? std::clamp((float(travel) - 20) / 220, 0.f, 1.f) : pad.buttons & button ? 1.f : 0.f; };
        m.zoom = trigger(pad.pressureR2, kR2) - trigger(pad.pressureL2, kL2);
        return m;
    }
    // From ahead of the car and a little to its side. `facing`: the way the car points.
    void Open(const Vec& facing) {
        yaw_ = std::atan2(facing[0], -facing[2]) + 3.14159265f + .6f, pitch_ = .16f, distance_ = 6, zoom_ = kWide, aim_ = {}, eased_ = {};
    }
    void Update(const Move& wanted, float seconds) {
        const float ease = 1 - std::exp(-12 * seconds);
        const auto follow = [&](float& now, float to) { now += (std::clamp(to, -1.f, 1.f) - now) * ease; if (to == 0 && std::abs(now) < .002f) now = 0; };
        follow(eased_.turn, wanted.turn), follow(eased_.tilt, wanted.tilt), follow(eased_.side, wanted.side), follow(eased_.lift, wanted.lift), follow(eased_.zoom, wanted.zoom);
        const float slow = kWide / zoom_; // a narrow view turns and moves less
        yaw_ = std::remainder(yaw_ + eased_.turn * 1.9f * slow * seconds, 2 * 3.14159265f);
        pitch_ = std::clamp(pitch_ - eased_.tilt * 1.2f * slow * seconds, kLowest, kHighest);
        const float step = distance_ * .45f * slow * seconds;
        aim_[0] += std::cos(yaw_) * eased_.side * step, aim_[2] += std::sin(yaw_) * eased_.side * step;
        aim_[1] = std::clamp(aim_[1] + eased_.lift * step, -.4f, 2.f);
        if (const float out = std::hypot(aim_[0], aim_[2]); out > kReach) aim_[0] *= kReach / out, aim_[2] *= kReach / out;
        // Closer: first the camera comes up to the car, then its lens grows longer; and back the same way.
        const float by = std::exp(eased_.zoom * 1.3f * seconds);
        if (by > 1) {
            const float to = std::max(kNearest, distance_ / by);
            zoom_ = std::min(kTele, zoom_ * by * to / distance_), distance_ = to;
        } else {
            const float to = std::max(kWide, zoom_ * by);
            distance_ = std::min(kFarthest, distance_ / by * to / zoom_), zoom_ = to;
        }
    }
    // `hit(from, to)`: how far along the way (0..1) something of the course stands. `ground(point, height)`: the course's height below a point.
    template<class Hit, class Ground>
    void Apply(gt2::camera::CameraProjection& p, const Vec& car, Hit hit, Ground ground) {
        const Vec middle{car[0], car[1] + .5f, car[2]};
        Vec aim = Add(middle, aim_, 1);
        if (const float free = hit(middle, aim); free < 1) aim = Add(middle, aim_, std::max(0.f, free - .1f));
        float height = 0;
        if (ground(aim, height)) aim[1] = std::max(aim[1], height + kClearance);
        const float c = std::cos(pitch_);
        Vec forward{std::sin(yaw_) * c, -std::sin(pitch_), -std::cos(yaw_) * c};
        Vec eye = Add(aim, forward, -distance_);
        if (ground({eye[0], std::max(eye[1], aim[1]) + .5f, eye[2]}, height) && eye[1] < height + kClearance) { // it slides over the road, still turned to the car
            eye[1] = height + kClearance;
            forward = Unit(Add(aim, eye, -1));
            pitch_ = std::max(pitch_, std::min(kHighest, std::asin(std::clamp(-forward[1], -1.f, 1.f)))); // the stick answers at once the other way
        }
        const Vec back = Add(eye, aim, -1);
        const float length = std::sqrt(Dot(back, back));
        if (const float free = hit(aim, eye); free < 1) eye = Add(aim, back, std::max(.8f, length * free - .3f) / length); // a wall: in front of it
        if (ground({eye[0], eye[1] + .5f, eye[2]}, height)) eye[1] = std::max(eye[1], height + kClearance);
        Set(p, eye, forward);
    }
    float Distance() const { return distance_; }
    float Pitch() const { return pitch_; }
    float Zoom() const { return zoom_; }

private:
    float yaw_ = 0, pitch_ = 0, distance_ = 6, zoom_ = kWide;
    Vec aim_{}; // from the car's middle
    Move eased_{};

    static float Dot(const Vec& a, const Vec& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
    static Vec Add(const Vec& a, const Vec& b, float s) { return {a[0] + b[0] * s, a[1] + b[1] * s, a[2] + b[2] * s}; }
    static Vec Cross(const Vec& a, const Vec& b) { return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}; }
    static Vec Unit(const Vec& a) { return Add({}, a, 1 / std::sqrt(std::max(1e-12f, Dot(a, a)))); }
    void Set(gt2::camera::CameraProjection& p, const Vec& eye, const Vec& forward) const {
        const Vec right = Unit(Cross(forward, {0, 1, 0})), up = Cross(right, forward);
        for (auto& row : p.rows) {
            const Vec old{row[0], row[1], row[2]};
            const float r = Dot(old, {p.right[0], p.right[1], p.right[2]}), u = Dot(old, {p.up[0], p.up[1], p.up[2]}), f = Dot(old, {p.forward[0], p.forward[1], p.forward[2]});
            for (size_t k = 0; k < 3; ++k) row[k] = r * right[k] + u * up[k] + f * forward[k];
            row[3] = -(row[0] * eye[0] + row[1] * eye[1] + row[2] * eye[2]);
        }
        for (size_t k = 0; k < 3; ++k) p.eye[k] = eye[k], p.right[k] = right[k], p.up[k] = up[k], p.forward[k] = forward[k];
        p.H = zoom_;
    }
};

// A turning wheel in the picture: the shutter stays open for 1/60 s, as a photographer's does for a car on the move, and the
// wheels turn on meanwhile. The picture is the average of kDraws draws of the same scene (AccumulateScene), each with the
// wheels a little further; a wheel that stands, or is locked by the brakes, stays sharp.
struct WheelShutter {
    static constexpr int kDraws = 48;
    static constexpr float kOpen = 1.f / 60, kLeast = .01f; // seconds; radians: below it nothing is seen
    // How far a wheel of `speed` (rad/s) turns while the shutter is open; a whole turn is as blurred as it gets.
    static float Sweep(float speed) { return std::min(std::abs(speed) * kOpen, 6.2831853f); }
    // Where in its sweep the wheel stands in draw `n`: even steps round the angle it was paused at, in an order that looks
    // blurred from the first few draws on. The first draw is the paused picture (within half a step).
    static float Turn(float speed, int n) { return Sweep(speed) * ((float((n * 29 + kDraws / 2) % kDraws) + .5f) / float(kDraws) - .5f); }
    // `model` (column-major) turned about the wheel's own axle, its first column.
    static void Apply(std::array<float, 16>& model, float turn) {
        const float k = std::cos(turn), q = std::sin(turn);
        for (size_t r = 0; r < 3; ++r) {
            const float up = model[4 + r], back = model[8 + r];
            model[4 + r] = up * k - back * q, model[8 + r] = up * q + back * k;
        }
    }
};

} // namespace gt2game

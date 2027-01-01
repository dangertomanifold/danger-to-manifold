#pragma once
// The motor's mixer, the quick setup of an unknown wheel and the presets (wheel_checks.cpp runs them).
#include "platform/input/wheel.h"
#include "../tools/gt2game/wheel_gearbox.h"
#include <cmath>
#include <cstdio>

// A rim let go at speed: the tyres pull it back, the motor follows with its own inertia and friction. It has to come to rest.
inline float RimLeftAlone(float motorNm, float inertia, float friction, gt2::input::wheel::Settings s, float full) {
    namespace w = gt2::input::wheel;
    w::ForceMixer mixer;
    w::RoadFeel road; road.speed = 42;
    float angle = .5236f, speed = 0, swing = 0; // 30 degrees
    constexpr float dt = .004f, half = 7.854f;
    float since = 1;
    for (int i = 0; i < 1500; ++i) {
        if ((since += dt) >= 1.f / 30) since = 0, mixer.Step(-std::clamp(angle / full, -1.f, 1.f) * 1.1f, road, std::abs(angle) < full ? 1.1f / full * half : 0);
        const float force = mixer.Mix(dt, angle / half, speed / half, s.feel, s.gain, s.damping) * motorNm;
        float drag = friction * (speed > 0 ? 1.f : -1.f);
        if (std::abs(speed) < .02f && std::abs(force) < friction) speed = 0, drag = force;
        speed += (force - drag) / inertia * dt, angle += speed * dt;
        if (i > 1000) swing = std::max(swing, std::abs(angle));
    }
    return swing * 57.3f;
}

template <class CheckFn> void WheelRigChecks(CheckFn&& Check) {
    namespace w = gt2::input::wheel;
    {
        w::ForceMixer m; w::WheelFeel none{0, 0, 0, 0};
        Check(m.Mix(.004f, 0, 0, none, 100, 0) == 0 && !m.Running(), "no race, no force");
        m.Step(.5f, {});
        float last = 0, jump = 0;
        for (int i = 0; i < 10; ++i) { const float f = m.Mix(.004f, 0, 0, none, 100, 0); jump = std::max(jump, std::abs(f - last)), last = f; }
        Check(std::abs(last - .5f) < .001f && jump < .07f, "a step of the torque becomes a slope");
        for (int i = 0; i < 100; ++i) last = m.Mix(.004f, 0, 0, none, 100, 0);
        Check(!m.Running() && std::abs(last) < .05f, "a race that stands still lets the rim go");
        m.Reset(), m.Step(9, {}), m.Mix(.05f, 0, 0, none, 40, 0);
        Check(std::abs(m.Mix(.004f, 0, 0, none, 40, 0) - .4f) < .001f, "the strength caps the force");
        m.Reset(), m.Step(.02f, {}), m.Mix(.05f, 0, 0, none, 50, 0);
        w::WheelFeel lifted = none; lifted.minimum = 10;
        const float plain = m.Mix(.001f, 0, 0, none, 50, 0), raised = m.Mix(.001f, 0, 0, lifted, 50, 0);
        Check(plain < .02f && raised > .1f, "the minimum force lifts the small ones");
        m.Reset(), m.Step(0, {});
        Check(m.Mix(.004f, 1.2f, 0, none, 50, 0) < -.3f && m.Mix(.004f, -1.2f, 0, none, 50, 0) > .3f, "the end of the lock pushes back");
        const auto shakes = [&](w::RoadFeel r, w::WheelFeel f) { w::ForceMixer q; float top = 0; for (int i = 0; i < 300; ++i) { if (i % 8 == 0) q.Step(0, r); top = std::max(top, std::abs(q.Mix(.004f, 0, 0, f, 100, 0))); } return top; };
        w::RoadFeel kerb; kerb.speed = 30, kerb.kerb = {1, 1};
        w::RoadFeel slide; slide.speed = 30, slide.slide = 1;
        w::RoadFeel grass; grass.speed = 20, grass.loose = 1;
        w::RoadFeel grind; grind.grind = true;
        Check(shakes(kerb, {0, 100, 0, 0}) > .3f && shakes(kerb, {0, 0, 100, 100}) == 0, "kerbs have a slider of their own");
        Check(shakes(slide, {0, 0, 0, 100}) > .2f && shakes(slide, {0, 100, 100, 0}) == 0, "so have sliding tyres");
        Check(shakes(grass, {0, 0, 100, 0}) > .2f && shakes(grass, {0, 100, 0, 100}) == 0, "and the road");
        Check(shakes(grind, none) > .1f, "grinding gears are felt");
        kerb.speed = 0; Check(shakes(kerb, {0, 100, 0, 0}) == 0, "a car parked on a kerb does not shake");
        for (auto source : {w::MixerSource::Torque, w::MixerSource::Minimum, w::MixerSource::Kerbs, w::MixerSource::Road, w::MixerSource::Slip}) {
            w::ForceMixer q; q.Try(source); float top = 0, f = 0;
            for (int i = 0; i < 400; ++i) f = q.Mix(.004f, 0, 0, w::WheelFeel{}, 50, 10), top = std::max(top, std::abs(f));
            Check(top > .03f && top <= .5f && !q.Trying() && std::abs(f) < .001f, "an effect can be tried from the settings and ends by itself");
        }
    }
    {
        const struct { const char* name; w::Drive drive; float nm, inertia, friction; } motors[] = {
            {"gears", w::Drive::Gear, 2.2f, .045f, .25f}, {"belt", w::Drive::Belt, 4, .045f, .2f}, {"direct 8 Nm", w::Drive::Direct, 8, .05f, .05f}, {"direct 20 Nm", w::Drive::Direct, 20, .06f, .08f}};
        for (const auto& motor : motors) {
            w::Settings s; w::UsualFeel(s, motor.drive);
            for (const float full : {.44f, .7f, 1.2f}) { // the rim's turn that brings all of the torque
                const float swing = RimLeftAlone(motor.nm, motor.inertia, motor.friction, s, full);
                std::printf("wheel rig: rim let go, %s, all of the torque at %.0f degrees: %.1f degrees after 4 s\n", motor.name, double(full * 57.3f), double(swing));
                Check(swing < 6, "a rim let go comes to rest");
            }
        }
    }
    {
        w::DeviceState d; d.id = "odd", d.name = "Odd wheel", d.vendor = 0x1234, d.product = 1, d.online = d.driving = d.forceCapable = true, d.buttonCount = 12;
        for (int a : {0, 1, 2, 5}) d.available[size_t(a)] = true;
        d.axes[1] = d.axes[5] = 32767; d.axes[2] = 0; // two inverted pedals, a clutch the base has not heard of yet
        w::Settings s;
        std::vector<w::DeviceState> all{d};
        Check(w::NeedsSetup(d) && w::NewWheel(s, all) == &all[0], "an unknown wheel asks to be set up");
        w::QuickSetup q; q.Start(all);
        const auto hold = [&](int n) { for (int i = 0; i < n; ++i) q.Sample(all); };
        const auto move = [&](int axis, int to) { const int from = all[0].axes[size_t(axis)]; for (int i = 1; i <= 20; ++i) all[0].axes[size_t(axis)] = from + (to - from) * i / 20, q.Sample(all); };
        const auto press = [&](int b) { all[0].buttons[size_t(b)] = true, hold(2), all[0].buttons[size_t(b)] = false, hold(2); };
        hold(30); Check(q.At() == w::QuickSetup::TurnLeft, "nothing moves, nothing is learned");
        move(0, -9000), hold(10); Check(q.At() == w::QuickSetup::Gas, "a turn to the left is the steering");
        move(0, 0); move(1, -32768), hold(5); Check(q.At() == w::QuickSetup::Gas, "a pedal still pressed is not learned");
        move(1, 32767), hold(20); Check(q.At() == w::QuickSetup::BrakePedal, "pressed and let go: the accelerator");
        move(1, -20000), move(1, 32767), hold(20); Check(q.At() == w::QuickSetup::BrakePedal, "the accelerator is not the brake");
        move(5, -32700), move(5, 32700), hold(20); Check(q.At() == w::QuickSetup::ClutchPedal && q.CanSkip(), "the brake");
        all[0].axes[2] = 32767, hold(1); move(2, -32768), move(2, 32767), hold(20); Check(q.At() == w::QuickSetup::PaddleUp, "the clutch of a base that woke up late");
        press(4), press(4); Check(q.At() == w::QuickSetup::PaddleDown, "one paddle counts once");
        press(5), press(0), press(1); Check(q.At() == w::QuickSetup::Done, "all buttons");
        Check(q.ApplyTo(s, all), "the setup applies");
        all[0].axes[0] = -32768, all[0].axes[1] = -32768;
        auto state = w::Resolve(s, all, true);
        Check(state.ready && state.steering == -1 && state.throttle == 1 && state.brake == 0 && state.clutch == 0, "left is left, full gas is full gas");
        all[0].axes[0] = 16384; Check(std::abs(w::Resolve(s, all, true).steering - .5f) < .01f, "half a turn is half of the lock");
        Check(s.gearbox == 1 && s.useClutch && s.feedback && !s.automatic && w::NewWheel(s, all) == nullptr, "a learned wheel does not ask again");
        s.lockDegrees = 450; Check(std::abs(w::Resolve(s, all, true).steering - 1) < .01f, "the lock can come earlier than the rim's end");
        s.feel = {7, 11, 13, 17}, s.crunch = false, s.asked = "a b", s.firstRig = false;
        const auto again = w::Settings::Parse(s.Serialize());
        Check(again.Serialize() == s.Serialize() && again.lockDegrees == 450 && again.feel.slip == 17 && !again.crunch && again.asked == "a b", "the new settings survive save and reload");
        // Both pedals on one axis that rests in the middle.
        w::DeviceState c; c.id = "old", c.online = c.driving = true; c.available[0] = c.available[1] = true;
        all = {c}; q.Start(all); move(0, 9000), hold(10), move(0, 0);
        move(1, -32768), move(1, 0), hold(20); move(1, 32767), move(1, 0), hold(20);
        Check(q.At() == w::QuickSetup::ClutchPedal, "two pedals may share an axis");
        while (q.CanSkip()) q.Skip(all);
        w::Settings old; Check(q.ApplyTo(old, all) && !old.feedback && !old.useClutch && old.gearbox == 0, "clutch and buttons can be skipped");
        all[0].axes[0] = 32767, all[0].axes[1] = -32768; state = w::Resolve(old, all, true);
        Check(state.steering == -1 && state.throttle == 1 && state.brake == 0, "the shared axis splits");
        all[0].axes[1] = 32767; state = w::Resolve(old, all, true); Check(state.throttle == 0 && state.brake == 1, "and its other half brakes");
    }
    {
        w::DeviceState g29; g29.id = "g29", g29.vendor = 0x046d, g29.product = 0xc24f, g29.online = g29.driving = g29.forceCapable = true; g29.available.fill(true);
        for (size_t a = 1; a < g29.axes.size(); ++a) g29.axes[a] = 32767;
        w::Settings s; std::string status;
        Check(!w::NeedsSetup(g29) && w::AutoConfigure(s, {g29}, status) && s.gain == 85 && s.feel.minimum == 10 && !s.firstRig, "the first wheel brings the usual feel of its motor");
        s.gain = 40, s.axes[w::Brake].deadzone = 9;
        auto pedals = g29; pedals.id = "g29-again";
        w::AutoConfigure(s, {pedals}, status);
        Check(s.gain == 40 && s.axes[w::Brake].deadzone == 9, "the player's values stay when the wheel comes back under another name");
        w::DeviceState t; t.vendor = 0x044f, t.product = 0xb66d, t.online = true;
        Check(w::NeedsSetup(t) && w::DeviceName(t) == "Thrustmaster T300RS" && w::DriveOf(t) == w::Drive::Belt, "a wheel known by name only is named and learned");
        w::DeviceState pad; pad.vendor = 0x045e, pad.product = 0x028e, pad.online = true;
        Check(!w::NeedsSetup(pad), "a gamepad is no wheel");
    }
    {
        gt2::sim::CarBody car{}; car.transmissionMode = 1, car.forwardGears = 5, car.forwardSpeed = 20 * 4096, car.driveType = 0;
        car.axleSpeed[1] = 66 * 4096; // rad/s
        for (int g = 0; g < 6; ++g) car.gearRatio[g] = int((g == 0 ? 13. : 14. / g) * 4096);
        w::Settings s; s.gearbox = 2, s.useClutch = true, s.axes[w::Clutch] = {"wheel", 6, 32767, -32768};
        gt2game::WheelGearbox box;
        const auto rev = [&](int gear) { auto b = car; b.gear = uint8_t(gear); return gt2::sim::EngineSpeedFromWheels(b); };
        const auto shift = [&](int gate, int clutch) { gt2::LogicalPad pad; pad.wheel = true, pad.wheelGear = uint8_t(gate), pad.clutch = uint8_t(clutch); const bool grinds = box.Apply(pad, car, s); Check(grinds == (pad.wheelGear != gate), "grinding teeth stay in neutral"); return grinds; };
        car.engineSpeed = rev(2);
        Check(!shift(4, 0), "the first gear of a race is free");
        Check(!shift(1, 0) && shift(5, 0) && shift(5, 60), "third without the clutch grinds");
        Check(!shift(5, 255) && !shift(5, 0), "the clutch lets it in and it stays");
        Check(shift(6, 0) && !shift(1, 0) && !shift(5, 200), "straight from gate to gate grinds, too");
        car.engineSpeed = rev(2); Check(!shift(1, 0) && !shift(4, 0), "matched revs need no clutch");
        car.forwardSpeed = 0, car.engineSpeed = 5000; Check(!shift(1, 0) && !shift(3, 0), "a parked car takes first");
        car.forwardSpeed = 20 * 4096; s.crunch = false; Check(!shift(1, 0) && !shift(6, 0), "it can be turned off");
        s.crunch = true, s.useClutch = false; Check(!shift(1, 0) && !shift(6, 0), "no clutch pedal, no grinding");
        s.useClutch = true, s.axes[w::Clutch] = {}; Check(!shift(1, 0) && !shift(6, 0), "a clutch nobody showed, no grinding");
    }
}

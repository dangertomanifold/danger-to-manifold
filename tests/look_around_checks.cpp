// The right stick's look around (tools/gt2game/look_around.h).
#include "../tools/gt2game/look_around.h"
#include "../tools/gt2game/photo_mode.h"
#include <cstdio>
#include <vector>

namespace {
int failures = 0;
void Check(bool ok, const char* what) {
    if (!ok) { std::printf("FAILED: %s\n", what); ++failures; }
}
using gt2game::LookAround;
using gt2game::PhotoCamera;
using gt2game::PhotoShutter;
constexpr float kPi = LookAround::kPi;
gt2::input::Ps1PadFrame Pad(int x, int y) {
    gt2::input::Ps1PadFrame f;
    f.type = gt2::input::kTypeAnalog;
    f.analog[0] = uint8_t(x);
    f.analog[1] = uint8_t(y);
    return f;
}
bool Near(float a, float b, float e = .01f) { return std::abs(a - b) < e; }
// The game's chase camera behind a car at the origin heading -z, `lookBack` as its own button.
gt2::camera::CameraProjection Chase(bool lookBack, int pitch = 0) {
    gt2::camera::RaceCamera c{};
    gt2::camera::SetProjection(c, 216, 0, 0);
    gt2::camera::RotationFromAngles(c.view.m, lookBack ? 0x800 : 0, lookBack ? -pitch : pitch, 0);
    for (int i = 0; i < 3; ++i) c.view.t[i] = int32_t(std::lround(65536 * (1.8 * c.view.m[i][1] + 5.4 * c.view.m[i][2]) / 4096));
    return gt2::camera::ProjectionOf(c);
}
const float kCar[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
auto flat = [](float, float, float, float& h) { h = 0; return true; };
bool Same(const gt2::camera::CameraProjection& a, const gt2::camera::CameraProjection& b, float e) {
    for (int r = 0; r < 3; ++r)
        for (int k = 0; k < 4; ++k) if (!Near(a.rows[r][k], b.rows[r][k], e)) return false;
    return true;
}
void Hold(LookAround& look, float target, int frames = 240) { for (int i = 0; i < frames; ++i) look.Update(target, 1.f / 60); }
} // namespace

int main() {
    // The stick.
    Check(LookAround::Target(Pad(128, 128)) == 0 && LookAround::Target(Pad(150, 110)) == 0, "a resting or worn stick does nothing");
    Check(Near(LookAround::Target(Pad(255, 128)), kPi / 2), "right looks right");
    Check(Near(LookAround::Target(Pad(0, 128)), -kPi / 2), "left looks left");
    Check(Near(std::abs(LookAround::Target(Pad(128, 255))), kPi), "down looks behind");
    Check(Near(LookAround::Target(Pad(128, 0)), 0), "up looks ahead");
    const float half = LookAround::Target(Pad(190, 128));
    Check(half > .2f && half < 1.4f, "a light push turns part of the way");
    auto digital = Pad(255, 128);
    digital.type = gt2::input::kTypeDigital;
    Check(LookAround::Target(digital) == 0, "a pad without sticks does nothing");
    // The key tables.
    std::array<uint8_t, 11> table{0x82, 0x82, 0x84, 0x85, 11, 8, 12, 4, 10, 5, 10};
    Check(!gt2game::RightStickInKeyTable(table), "left stick and triggers leave the right stick free");
    table[2] = 0xA1;
    Check(gt2game::RightStickInKeyTable(table), "pedals on the right stick keep it");
    table[2] = 0x84; table[0] = 0x80;
    Check(gt2game::RightStickInKeyTable(table), "steering on the right stick keeps it");
    // Movement.
    LookAround look;
    Hold(look, 0);
    Check(!look.Active(), "at rest the game's camera is untouched");
    float last = 0, step = 0, over = 0;
    for (int i = 0; i < 120; ++i) { look.Update(kPi / 2, 1.f / 60); step = std::max(step, std::abs(look.Yaw() - last)); last = look.Yaw(); over = std::max(over, last); }
    Check(Near(last, kPi / 2) && over < kPi / 2 + .01f && step < .16f, "turns smoothly without overshoot");
    look.Update(0, 1.f / 60);
    Check(look.Yaw() > 1.4f, "a release does not jump");
    Hold(look, 0, 90);
    Check(!look.Active(), "a release returns behind the car within 1.5 s");
    LookAround slow, fast;
    for (int i = 0; i < 6; ++i) slow.Update(1, 1.f / 30);
    for (int i = 0; i < 48; ++i) fast.Update(1, 1.f / 240);
    Check(Near(slow.Yaw(), fast.Yaw(), .001f), "same speed at 30 and 240 frames");
    Hold(look, 3.0f);
    look.Update(-3.0f, 1.f / 60);
    look.Update(-3.0f, 1.f / 60);
    Check(std::abs(look.Yaw()) > 2.9f, "rolling the stick through down does not swing past the front");
    // The orbit equals the game's own look back at half a turn, also on a slope.
    for (int pitch : {0, 113, -113}) {
        LookAround back;
        Hold(back, kPi);
        auto p = Chase(false, pitch);
        back.Orbit(p, kCar, [](float, float, float, float& h) { h = -100; return true; });
        Check(Same(p, Chase(true, pitch), .02f), "half a turn is the game's look back");
    }
    {
        LookAround right;
        Hold(right, kPi / 2);
        auto p = Chase(false);
        right.Orbit(p, kCar, flat);
        Check(p.forward[0] > .99f && Near(p.eye[0], -5.4f, .03f) && Near(p.eye[1], 1.8f, .03f), "looking right stands on the car's left");
        Check(Near(p.up[1], 1, .001f), "the horizon stays level");
        // A wall 3 m to the left, then a bank higher than the camera.
        Hold(right, kPi / 2, 1);
        for (int i = 0; i < 120; ++i) { right.Update(kPi / 2, 1.f / 60); p = Chase(false); right.Orbit(p, kCar, [](float x, float, float, float& h) { h = 0; return x > -3; }); }
        Check(p.eye[0] > -3 && p.eye[0] < -2, "the camera stays on this side of a wall");
        p = Chase(false);
        right.Update(kPi / 2, 1.f / 60);
        right.Orbit(p, kCar, [](float x, float, float, float& h) { h = -x; return true; });
        Check(p.eye[1] >= -p.eye[0] + .69f, "the camera stays above the ground");
        p = Chase(false);
        right.TurnHead(p, kCar);
        Check(Near(p.eye[2], 5.4f, .02f) && p.forward[0] > .99f, "a view inside the car only turns the head");
    }
    { // the photo mode's camera
        PhotoCamera photo;
        const auto open = [](const std::array<float, 3>&, const std::array<float, 3>&) { return 1.f; };
        const auto road = [](const std::array<float, 3>&, float& h) { h = 0; return true; };
        const auto toCar = [](const gt2::camera::CameraProjection& q) { return -(q.eye[0] * q.forward[0] + (q.eye[1] - .5f) * q.forward[1] + q.eye[2] * q.forward[2]) / std::max(1e-6f, std::hypot(q.eye[0], q.eye[1] - .5f, q.eye[2])); };
        const auto run = [&](PhotoCamera::Move move, int fields) { for (int i = 0; i < fields; ++i) photo.Update(move, 1.f / 60); };
        photo.Open({0, 0, -1});
        auto p = Chase(false);
        photo.Apply(p, {0, 0, 0}, open, road);
        Check(p.eye[2] < -3 && p.eye[1] > .5f && toCar(p) > .999f, "it opens ahead of the car, looking at it");
        run({.tilt = 1}, 300); // as low as it goes
        for (int i = 0; i < 30; ++i) p = Chase(false), photo.Update({.tilt = 1}, 1.f / 60), photo.Apply(p, {0, 0, 0}, open, road);
        Check(p.eye[1] >= PhotoCamera::kClearance - .001f && toCar(p) > .999f, "it never goes under the road and keeps the car in the middle");
        run({.zoom = 1}, 600);
        Check(Near(photo.Distance(), PhotoCamera::kNearest, .01f) && Near(photo.Zoom(), PhotoCamera::kTele, .5f), "closest: near and a long lens");
        run({.zoom = -1}, 900);
        Check(Near(photo.Distance(), PhotoCamera::kFarthest, .01f) && Near(photo.Zoom(), PhotoCamera::kWide, .5f), "and back to far and wide");
        run({}, 60), p = Chase(false);
        photo.Apply(p, {0, 0, 0}, [](const std::array<float, 3>&, const std::array<float, 3>&) { return .5f; }, road);
        Check(std::hypot(p.eye[0], p.eye[2]) < 7, "a wall keeps it on the car's side");
        gt2::input::Ps1PadFrame pad;
        pad.type = gt2::input::kTypeAnalog;
        const auto still = PhotoCamera::Read(pad);
        Check(still.turn == 0 && still.tilt == 0 && still.side == 0 && still.lift == 0 && still.zoom == 0, "a released pad leaves it alone");
        pad.analog = {255, 128, 128, 0}, pad.pressure = true, pad.pressureR2 = 255;
        const auto moved = PhotoCamera::Read(pad);
        Check(moved.turn > .95f && std::abs(moved.tilt) < .02f && moved.lift > .95f && moved.zoom > .95f, "right stick turns, left stick lifts, right trigger brings closer");
    }
    { // the motion in a photo
        constexpr float open = 1.f / 60;
        Check(PhotoShutter::Sweep(0, open) == 0 && PhotoShutter::Sweep(300, gt2game::kPhotoMotions[0].wheels) == 0, "a standing wheel stays sharp, and every wheel with the motion off");
        const float slow = 30 / 3.6f / .3f, fast = 100 / 3.6f / .3f; // rad/s at 30 and 100 km/h
        Check(Near(PhotoShutter::Sweep(slow, open), .463f, .01f) && Near(PhotoShutter::Sweep(fast, open), 1.543f, .01f), "the blur grows with the speed");
        Check(PhotoShutter::Sweep(-fast, open) == PhotoShutter::Sweep(fast, open) && PhotoShutter::Sweep(1e6f, open) < 6.2832f, "backwards too, and no more than a whole turn");
        for (const float metres : {0.f, 1.5f, 6.f}) {
            const int n = PhotoShutter::Draws(metres);
            std::vector<float> at;
            for (int i = 0; i < n; ++i) at.push_back(PhotoShutter::At(i, n));
            Check(std::abs(at[0]) <= .51f / float(n), "the first draw is the paused picture");
            std::sort(at.begin(), at.end());
            bool even = Near(at.front(), -at.back(), .001f);
            for (int i = 1; i < n; ++i) even &= Near(at[size_t(i)] - at[size_t(i) - 1], 1 / float(n), .0001f);
            Check(even, "every part of the open time is drawn once");
        }
        bool grows = true;
        for (int i = 3; i < gt2game::kPhotoMotionCount; ++i) grows &= gt2game::kPhotoMotions[i].course > gt2game::kPhotoMotions[i - 1].course && gt2game::kPhotoMotions[i].wheels > gt2game::kPhotoMotions[i - 1].wheels;
        Check(grows && gt2game::kPhotoMotions[1].course == 0 && gt2game::kPhotoMotions[1].wheels > 0, "each motion is stronger than the one before");
        const float view[16] = {2, 0, 0, 0, 0, 3, 0, 0, 0, 0, 1, -1, 4, 5, 6, 7};
        const auto moved = PhotoShutter::Moved(view, {1, 2, 3});
        Check(moved[12] == 6 && moved[13] == 11 && moved[14] == 9 && moved[15] == 4 && moved[0] == 2, "a world moved before the camera sees it");
        std::array<float, 16> wheel{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 5, 6, 7, 1};
        PhotoShutter::Apply(wheel, 3.14159265f / 2);
        Check(wheel[0] == 1 && Near(wheel[6], -1, .001f) && Near(wheel[9], 1, .001f) && wheel[12] == 5 && wheel[13] == 6, "it turns about its own axle, where it is");
    }
    std::printf(failures ? "%d look around checks failed\n" : "look around checks passed\n", failures);
    return failures != 0;
}

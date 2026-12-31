#pragma once
// The driver at the wheel, seen from outside the car: a closed helmet, a racing suit, gloves on the rim. Untextured
// triangles in the car's model space (x right, y up, +z behind the car, metres), lit here and built again for every picture, because
// the hands follow the wheel and the head looks into the corner.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

#include "gt2view/cockpit_fit.h"
#include "gt2view/scene_types.h"

namespace gt2view {

class DriverFigure {
public:
    using Vec = std::array<float, 3>;
    static constexpr uint32_t kVertexBudget = 7200; // one car's driver at full detail, with the seat and the wheel

    struct Seat {
        Vec head{-.36f, .92f, .12f};  // the middle of the helmet
        Vec wheel{-.36f, .62f, -.36f}; // the middle of the steering wheel
        float radius = .175f;
        float scale = 1;              // low cars: a little smaller, never through the roof
        bool furniture = true;        // his own seat and wheel; a body with a real cabin has them
    };
    struct Look {
        Vec helmet{.05f, .16f, .62f}, suit{.05f, .16f, .62f};
    };

    // Where he sits in a cabin measured by cockpit_fit.h. The roof may be lower than the eye the cockpit view was given.
    static Seat SeatOf(const CockpitFit& fit) {
        Seat seat;
        const float side = fit.nativeWheel[3] > 0 ? fit.nativeWheel[0] : fit.eye[0];
        const float back = fit.nativeWheel[3] > 0 ? fit.nativeWheel[2] + .50f : fit.eye[2] + (fit.nativeInterior ? .02f : .14f);
        seat.head = {side, fit.eye[1] - .02f, back};
        if (!fit.openTop) {
            const float along = std::clamp((back - fit.roofFrontZ) / std::max(.1f, fit.roofRearZ - fit.roofFrontZ), 0.f, 1.f);
            const float roof = back < fit.roofFrontZ
                ? fit.windshieldY + (fit.roofFrontY - fit.windshieldY) * std::clamp((back - fit.windshieldZ) / std::max(.1f, fit.roofFrontZ - fit.windshieldZ), 0.f, 1.f)
                : fit.roofFrontY + (fit.roofRearY - fit.roofFrontY) * along;
            seat.head[1] = std::min(seat.head[1], roof - .05f - kHelmet[1]);
        }
        if (fit.nativeWheel[3] > 0) seat.wheel = {fit.nativeWheel[0], fit.nativeWheel[1], fit.nativeWheel[2]}, seat.radius = std::clamp(fit.nativeWheel[3], .13f, .21f);
        else seat.wheel = {side, seat.head[1] - .31f, back - .47f};
        seat.furniture = !fit.nativeInterior;
        return seat;
    }

    // steer: -1..1, + = right; light: towards the sun in the car's own axes, unit length; day: 0..1; detail: 2 near, 1, 0 far away.
    static std::vector<SceneVertex> Build(const Seat& seat, const Look& look, float steer, Vec light, float day, int detail) {
        Builder b{{}, light, day};
        b.out.reserve(kVertexBudget);
        steer = std::clamp(steer, -1.f, 1.f);
        const float k = seat.scale;
        const Vec dark{.045f, .045f, .05f}, glove{.10f, .10f, .11f};
        const int round = detail == 2 ? 14 : detail == 1 ? 10 : 7;

        // the head turns up to 25 degrees into the corner and leans a little with it
        const float yaw = steer * .44f, roll = -steer * .07f;
        const Vec head = seat.head;
        const auto turn = [&](Vec p) {
            const float x = p[0] * std::cos(roll) - p[1] * std::sin(roll), y = p[0] * std::sin(roll) + p[1] * std::cos(roll);
            return Vec{head[0] + k * (x * std::cos(yaw) - p[2] * std::sin(yaw)), head[1] + k * y, head[2] + k * (x * std::sin(yaw) + p[2] * std::cos(yaw))};
        };
        Helmet(b, turn, look.helmet, detail);

        // neck, shoulders, chest and waist, from the top down: centre x, y, z, half width, half depth
        const auto at = [&](float x, float y, float z) { return Vec{head[0] + k * x, head[1] + k * y, head[2] + k * z}; };
        struct Ring { float y, z, wide, deep; };
        constexpr Ring body[] = {{-.09f, .025f, .062f, .062f}, {-.150f, .035f, .070f, .066f}, {-.185f, .040f, .140f, .085f}, {-.225f, .045f, .195f, .105f},
                                 {-.30f, .045f, .205f, .125f}, {-.42f, .035f, .180f, .125f}, {-.56f, .02f, .165f, .125f}, {-.68f, .0f, .175f, .14f}};
        for (size_t ring = 0; ring + 1 < std::size(body); ring++)
            for (int j = 0; j < round; j++) {
                const auto point = [&](const Ring& r, int step) {
                    const float a = float(step) * 6.2831853f / float(round);
                    return at(std::cos(a) * r.wide, r.y, r.z + std::sin(a) * r.deep);
                };
                const auto normal = [&](const Ring& r, int step) {
                    const float a = float(step) * 6.2831853f / float(round);
                    return Unit({std::cos(a) / r.wide, ring < 4 ? 5.f : 0.f, std::sin(a) / r.deep});
                };
                const Ring &u = body[ring], &d = body[ring + 1];
                b.Quad(point(u, j), point(u, j + 1), point(d, j), point(d, j + 1), normal(u, j), normal(u, j + 1), normal(d, j), normal(d, j + 1), ring == 0 ? dark : look.suit);
            }
        if (detail) // the harness: two belts over the shoulders
            for (const float x : {-.085f, .085f}) {
                const Vec belt[] = {at(x * .9f, -.178f, .05f), at(x, -.205f, -.045f), at(x, -.30f, -.095f), at(x * .8f, -.44f, -.105f), at(x * .3f, -.60f, -.118f)};
                for (size_t i = 0; i + 1 < std::size(belt); i++) {
                    const Vec wide{.024f * k, 0, 0}, n = i == 0 ? Vec{0, 1, 0} : Vec{0, .2f, -.98f};
                    b.Quad(Sub(belt[i], wide), Add(belt[i], wide), Sub(belt[i + 1], wide), Add(belt[i + 1], wide), n, n, n, n, {.55f, .55f, .56f});
                }
            }

        // the wheel leans back towards him; the hands hold it at a quarter to three and stay on it
        const float turned = steer * 1.75f;
        const Vec up = Unit({0, .90f, .42f}), axis = Unit({0, .42f, -.90f}); // in the rim's plane; along the column
        const auto rim = [&](float a, float r) { return Add(seat.wheel, Add(Scale({1, 0, 0}, std::cos(a) * r), Scale(up, std::sin(a) * r))); };
        for (const float side : {-1.f, 1.f}) {
            const float a = (side > 0 ? .12f : 3.1415927f - .12f) - turned;
            const Vec hand = rim(a, seat.radius), shoulder = at(side * .19f, -.225f, .035f);
            // the elbow hangs down and out; both halves of the arm keep their length as well as the reach lets them
            const Vec reach = Sub(hand, shoulder);
            const float length = std::max(.05f, Length(reach)), half = .29f * k, drop = std::sqrt(std::max(.0025f, half * half - length * length / 4));
            Vec hang = {side * .55f, -1, .05f};
            hang = Unit(Sub(hang, Scale(reach, Dot(hang, reach) / (length * length))));
            const Vec elbow = Add(Add(shoulder, Scale(reach, .5f)), Scale(hang, std::min(drop, .2f * k)));
            const Vec wrist = Add(hand, Scale(Unit(Sub(elbow, hand)), .055f * k));
            const int sides = detail == 2 ? 9 : detail == 1 ? 7 : 5;
            b.Ball(shoulder, .068f * k, look.suit, sides);
            b.Tube(shoulder, elbow, .060f * k, .047f * k, look.suit, sides);
            b.Ball(elbow, .047f * k, look.suit, sides);
            b.Tube(elbow, wrist, .046f * k, .036f * k, look.suit, sides);
            b.Ball(hand, .047f * k, glove, sides);
        }
        if (!seat.furniture) return std::move(b.out);

        const int steps = detail == 2 ? 24 : 14;
        for (int i = 0; i < steps; i++) { // the rim, four-sided
            const float a = float(i) * 6.2831853f / float(steps), c = float(i + 1) * 6.2831853f / float(steps);
            constexpr float kThick = .014f;
            const auto corner = [&](float angle, int q) {
                return Add(rim(angle, seat.radius + (q == 0 ? kThick : q == 2 ? -kThick : 0)), Scale(axis, q == 1 ? kThick : q == 3 ? -kThick : 0));
            };
            for (int q = 0; q < 4; q++) {
                const Vec n = Unit(Sub(corner(a, q), rim(a, seat.radius)));
                b.Quad(corner(a, q), corner(a, (q + 1) & 3), corner(c, q), corner(c, (q + 1) & 3), n, n, n, n, dark);
            }
        }
        for (const float a : {-turned, 3.1415927f - turned, 4.712389f - turned}) b.Tube(seat.wheel, rim(a, seat.radius), .017f, .012f, dark, 5);

        // a bucket seat: the back with its wings, and the headrest
        const Vec cloth{.075f, .075f, .085f};
        const auto slab = [&](Vec lo, Vec hi, float lean) {
            const auto c = [&](int i) {
                const float y = i & 2 ? hi[1] : lo[1];
                return at(i & 1 ? hi[0] : lo[0], y, (i & 4 ? hi[2] : lo[2]) + lean * (y - lo[1]));
            };
            b.Quad(c(0), c(1), c(2), c(3), {0, 0, -1}, {0, 0, -1}, {0, 0, -1}, {0, 0, -1}, cloth);
            b.Quad(c(4), c(5), c(6), c(7), {0, 0, 1}, {0, 0, 1}, {0, 0, 1}, {0, 0, 1}, cloth);
            b.Quad(c(0), c(2), c(4), c(6), {-1, 0, 0}, {-1, 0, 0}, {-1, 0, 0}, {-1, 0, 0}, cloth);
            b.Quad(c(1), c(3), c(5), c(7), {1, 0, 0}, {1, 0, 0}, {1, 0, 0}, {1, 0, 0}, cloth);
            b.Quad(c(2), c(3), c(6), c(7), {0, 1, 0}, {0, 1, 0}, {0, 1, 0}, {0, 1, 0}, cloth);
        };
        slab({-.25f, -.72f, .10f}, {.25f, -.17f, .20f}, .12f);
        slab({-.27f, -.60f, -.02f}, {-.225f, -.22f, .19f}, .12f);
        slab({.225f, -.60f, -.02f}, {.27f, -.22f, .19f}, .12f);
        slab({-.13f, -.18f, .165f}, {.13f, .06f, .235f}, .08f);
        return std::move(b.out);
    }

    static constexpr Vec kPlayerHelmet{.03f, .17f, .78f}; // blue, in every car
    static constexpr Vec kHelmet{.128f, .138f, .155f}; // its half width, height and length

private:
    static Vec Add(Vec a, Vec b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2]}; }
    static Vec Sub(Vec a, Vec b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
    static Vec Scale(Vec a, float s) { return {a[0] * s, a[1] * s, a[2] * s}; }
    static float Dot(Vec a, Vec b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
    static float Length(Vec a) { return std::sqrt(Dot(a, a)); }
    static Vec Unit(Vec a) { return Scale(a, 1 / std::max(1e-6f, Length(a))); }
    static Vec Cross(Vec a, Vec b) { return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}; }

    struct Builder {
        std::vector<SceneVertex> out;
        Vec light;
        float day;

        SceneVertex Point(Vec p, Vec n, Vec colour, float shine) const {
            const float sun = std::max(0.f, Dot(n, light)), sky = .5f + .5f * n[1];
            const float lit = day * (.42f + .33f * sky + .70f * sun), glint = day * shine * std::pow(sun, 24.f);
            SceneVertex v{};
            for (size_t i = 0; i < 3; i++) v.pos[i] = p[i], v.color[i] = std::min(1.f, colour[i] * lit + glint);
            return v;
        }
        void Quad(Vec a, Vec b, Vec c, Vec d, Vec na, Vec nb, Vec nc, Vec nd, Vec colour, float shine = 0) {
            const SceneVertex p = Point(a, na, colour, shine), q = Point(b, nb, colour, shine), r = Point(c, nc, colour, shine), s = Point(d, nd, colour, shine);
            out.insert(out.end(), {p, q, r, q, s, r});
        }
        void Ball(Vec centre, float radius, Vec colour, int sides) {
            const int rows = std::max(3, sides / 2);
            const auto way = [&](int i, int j) {
                const float a = float(i) * 3.1415927f / float(rows), c = float(j) * 6.2831853f / float(sides);
                return Vec{std::sin(a) * std::cos(c), std::cos(a), std::sin(a) * std::sin(c)};
            };
            for (int i = 0; i < rows; i++)
                for (int j = 0; j < sides; j++) {
                    const Vec a = way(i, j), b = way(i, j + 1), c = way(i + 1, j), d = way(i + 1, j + 1);
                    Quad(Add(centre, Scale(a, radius)), Add(centre, Scale(b, radius)), Add(centre, Scale(c, radius)), Add(centre, Scale(d, radius)), a, b, c, d, colour);
                }
        }
        void Tube(Vec from, Vec to, float first, float last, Vec colour, int sides) {
            const Vec along = Unit(Sub(to, from)), x = Unit(Cross(along, std::abs(along[1]) < .9f ? Vec{0, 1, 0} : Vec{1, 0, 0})), y = Cross(along, x);
            const auto way = [&](int j) {
                const float a = float(j) * 6.2831853f / float(sides);
                return Add(Scale(x, std::cos(a)), Scale(y, std::sin(a)));
            };
            for (int j = 0; j < sides; j++) {
                const Vec a = way(j), b = way(j + 1);
                Quad(Add(from, Scale(a, first)), Add(from, Scale(b, first)), Add(to, Scale(a, last)), Add(to, Scale(b, last)), a, b, a, b, colour);
            }
        }
    };

    // A full-face helmet: the shell, a visor across the front, a pale stripe over the top, a chin bar that stands a little forward.
    template <class Turn>
    static void Helmet(Builder& b, const Turn& turn, Vec shell, int detail) {
        const int rows = detail == 2 ? 18 : detail == 1 ? 12 : 8, columns = detail == 2 ? 28 : detail == 1 ? 18 : 12;
        const Vec none = turn({0, 0, 0});
        const Vec band = shell[0] + shell[1] + shell[2] > 1.9f ? Vec{.10f, .12f, .20f} : Vec{.88f, .88f, .86f};
        // Rows at chosen heights, so that the visor has straight edges whatever the detail.
        const auto height = [&](int i) { // the angle from the crown
            constexpr float kTop = 1.22f, kBottom = 1.84f; // the visor's edges
            const float t = float(i) / float(rows), v0 = .40f, v1 = .62f;
            const float a = std::round(v0 * float(rows)) / float(rows), c = std::round(v1 * float(rows)) / float(rows);
            return t <= a ? kTop * t / a : t <= c ? kTop + (kBottom - kTop) * (t - a) / (c - a) : kBottom + (2.72f - kBottom) * (t - c) / (1 - c);
        };
        const auto place = [&](int i, int j, Vec& p, Vec& n) {
            const float a = height(i), c = float(j) * 6.2831853f / float(columns); // c = 0: the front
            const float front = std::max(0.f, std::cos(c)), low = std::clamp((a - 1.84f) / .5f, 0.f, 1.f);
            Vec q{std::sin(a) * std::sin(c), std::cos(a), -std::sin(a) * std::cos(c)};
            Vec shape{q[0] * kHelmet[0], q[1] * kHelmet[1], q[2] * kHelmet[2]};
            shape[2] -= .022f * front * front * low, shape[0] *= 1 - .10f * low;
            p = turn(shape);
            n = Unit(Sub(turn({q[0] / kHelmet[0], q[1] / kHelmet[1], q[2] / kHelmet[2]}), none));
        };
        for (int i = 0; i < rows; i++)
            for (int j = 0; j < columns; j++) {
                Vec p[4], n[4];
                place(i, j, p[0], n[0]), place(i, j + 1, p[1], n[1]), place(i + 1, j, p[2], n[2]), place(i + 1, j + 1, p[3], n[3]);
                const float a = (height(i) + height(i + 1)) / 2, c = std::remainder((float(j) + .5f) * 6.2831853f / float(columns), 6.2831853f);
                const bool visor = a > 1.22f && a < 1.84f && std::abs(c) < 1.35f;
                const bool stripe = !visor && a < 1.22f && std::abs(std::sin(a) * std::sin(c)) < .20f;
                const Vec colour = visor ? Vec{.03f, .035f, .045f} : stripe ? band : shell;
                b.Quad(p[0], p[1], p[2], p[3], n[0], n[1], n[2], n[3], colour, visor ? .55f : .35f);
            }
    }
};

} // namespace gt2view

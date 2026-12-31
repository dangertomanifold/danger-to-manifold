// The driver seen from outside the car (gt2view/driver_figure.h).
#include "gt2view/driver_figure.h"
#include <cstdio>

namespace {
int failures = 0;
void Check(bool ok, const char* what) {
    if (!ok) { std::printf("FAILED: %s\n", what); ++failures; }
}
using gt2view::DriverFigure;
const DriverFigure::Look kLook{DriverFigure::kPlayerHelmet, {.8f, .8f, .8f}};
const DriverFigure::Vec kLight{.44f, .80f, .41f};
bool Blue(const gt2view::SceneVertex& v) { return v.color[2] > .1f && v.color[2] > 1.4f * v.color[0]; }
}

int main() {
    gt2view::CockpitFit fit;
    fit.valid = true;
    for (const float roof : {1.0f, 1.15f, 1.6f}) for (const float eye : {.8f, .98f, 1.4f}) {
        fit.roofFrontY = fit.roofRearY = roof, fit.eye[1] = eye;
        const auto seat = DriverFigure::SeatOf(fit);
        for (const int detail : {0, 1, 2}) for (const float steer : {-3.f, -1.f, -.3f, 0.f, 1.f}) {
            const auto body = DriverFigure::Build(seat, kLook, steer, kLight, 1, detail);
            Check(!body.empty() && body.size() % 3 == 0 && body.size() <= DriverFigure::kVertexBudget, "whole triangles within the budget");
            float top = -9, blue = 0;
            bool finite = true, lit = true;
            for (const auto& v : body) {
                for (int k = 0; k < 3; k++) finite &= std::isfinite(v.pos[k]), lit &= v.color[k] >= 0 && v.color[k] <= 1;
                top = std::max(top, v.pos[1]), blue += Blue(v);
                finite &= std::abs(v.pos[0] - seat.head[0]) < .75f && std::abs(v.pos[2] - seat.head[2]) < .95f;
            }
            Check(finite, "no corner flies away");
            Check(lit, "colours between 0 and 1");
            Check(blue > 50, "the player's blue helmet");
            Check(top < std::max(roof, eye + .15f) && top < roof - .02f, "under the roof");
        }
    }
    { // the head looks into the corner, + = right (+x)
        const auto seat = DriverFigure::SeatOf(fit);
        const auto visor = [&](float steer) {
            float x = 0, n = 0;
            for (const auto& v : DriverFigure::Build(seat, kLook, steer, kLight, 1, 2)) // the helmet's most forward part
                if (v.pos[1] > seat.head[1] - .02f && v.pos[1] < seat.head[1] + .03f && v.pos[2] < seat.head[2] - .12f) x += v.pos[0] - seat.head[0], n++;
            return n ? x / n : 99.f;
        };
        Check(std::abs(visor(0)) < .01f, "straight ahead");
        Check(visor(1) > .02f && visor(1) < .2f, "into a right-hander");
        Check(visor(-1) < -.02f && visor(-1) > -.2f, "into a left-hander");
    }
    { // a real cabin keeps its own wheel and seat: he holds that wheel
        fit.nativeWheel = {.36f, .70f, -.40f, .18f}, fit.nativeInterior = true;
        const auto seat = DriverFigure::SeatOf(fit);
        Check(!seat.furniture && seat.head[0] == .36f && seat.wheel[1] == .70f, "right-hand drive cabin");
        const auto with = DriverFigure::Build(seat, kLook, 0, kLight, 1, 2);
        auto own = seat;
        own.furniture = true;
        Check(DriverFigure::Build(own, kLook, 0, kLight, 1, 2).size() > with.size(), "a painted cabin gets a seat and a wheel");
        int hands[2]{};
        for (const auto& v : with) for (int side = 0; side < 2; side++)
            hands[side] += std::hypot(v.pos[0] - (.36f + (side ? .18f : -.18f)), v.pos[1] - .72f, v.pos[2] + .39f) < .06f;
        Check(hands[0] > 30 && hands[1] > 30, "both hands on the wheel");
    }
    if (!failures) std::printf("driver: all passed\n");
    return failures != 0;
}

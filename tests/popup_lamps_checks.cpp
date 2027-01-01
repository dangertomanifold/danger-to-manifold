// Pop-up headlamps (popup_lamps.h): a housing built by turning a stowed lid about a known hinge must be found again, moved back onto the lid
// and left alone when a car's lamps only change their picture.
#include "gt2view/popup_lamps.h"
#include <cstdio>
#include <cstdlib>
using namespace gt2view::popup;
static void Check(bool ok, const char* what) { if (!ok) { std::fprintf(stderr, "popup lamps: %s\n", what); std::exit(1); } }
using P = std::array<float, 3>;
static void Quad(std::vector<Triangle>& out, P a, P b, P c, P d, bool raised) { out.push_back({{a, b, c}, raised}); out.push_back({{a, c, d}, raised}); }

int main() {
    // A lid 30 cm wide and 24 cm long on a falling bonnet, hinged at its rear edge; the nose is at -z.
    const P a{.45f, .62f, -1.75f}, b{.75f, .62f, -1.75f}, c{.75f, .67f, -1.51f}, d{.45f, .67f, -1.51f};
    Motion built;
    built.valid = built.turns = true, built.y = .66f, built.z = -1.50f, built.angle = -.6f;
    for (float sign : {1.f, -1.f}) {
        std::vector<Triangle> car;
        Quad(car, a, b, c, d, false);
        const auto up = [&](P p) { Motion back = built; back.angle = -built.angle * sign * sign; return back.At(p, 0); };
        const auto low = [&](P p) { p[1] -= .16f; return up(p); };
        Quad(car, up(a), up(b), up(c), up(d), true);
        Quad(car, up(a), up(b), low(b), low(a), true);
        Quad(car, up(a), up(d), low(d), low(a), true);
        Quad(car, {.5f, .45f, -1.9f}, {.7f, .45f, -1.9f}, {.7f, .5f, -1.9f}, {.5f, .5f, -1.9f}, true); // the indicator below stays
        if (sign < 0) for (auto& t : car) std::swap(t.p[1], t.p[2]); // wound the other way
        const Motion m = Fit(car);
        Check(m.valid && m.turns, "no hinge found");
        Check(std::abs(m.angle - built.angle) < .01f && std::hypot(m.y - built.y, m.z - built.z) < .01f, "another hinge");
        const P corners[4] = {a, b, c, d};
        for (const P& p : corners) {
            const P q = m.At(up(p), 0), r = m.At(up(p), 1);
            Check(std::hypot(q[0] - p[0], q[1] - p[1], q[2] - p[2]) < .01f, "the lid misses its place");
            Check(std::hypot(r[1] - up(p)[1], r[2] - up(p)[2]) < 1e-5f, "raised is not where the car has it");
        }
        float last = -1;
        for (int i = 0; i <= 20; i++) { const float y = m.At(up(a), i / 20.f)[1]; Check(y > last, "the front edge turns back"); last = y; }
        for (size_t i = 0; i < car.size(); i++) Check(car[i].moves == (i >= 2 && i < 8), "the wrong triangles move");
        Check(m.lens[1] > .67f, "the beam starts below the bonnet");
    }
    { // straight up
        std::vector<Triangle> car;
        const auto up = [](P p) { p[1] += .12f; return p; };
        Quad(car, a, b, c, d, false), Quad(car, up(a), up(b), up(c), up(d), true), Quad(car, up(a), up(b), b, a, true);
        const Motion m = Fit(car);
        Check(m.valid && !m.turns && std::abs(m.y + .12f) < .005f && std::abs(m.z) < .005f, "a straight drop");
    }
    { // ordinary lamps: the same glass, lit
        std::vector<Triangle> car;
        Quad(car, a, b, c, d, false), Quad(car, a, b, c, d, true);
        Check(!Fit(car).valid, "lit glass taken for a pop-up");
        for (const auto& t : car) Check(!t.moves, "lit glass moves");
    }
    { // the stowed lid is part of the body: the housing has to end up under it
        std::vector<Triangle> body, car;
        Quad(body, {.2f, .60f, -2.f}, {.9f, .60f, -2.f}, {.9f, .68f, -1.4f}, {.2f, .68f, -1.4f}, false);
        const P front{.45f, .76f, -1.72f}, back{.45f, .67f, -1.47f};
        const auto other = [](P p) { p[0] = .75f; return p; };
        const auto low = [](P p) { p[1] = .55f; return p; };
        Quad(car, front, other(front), other(back), back, true), Quad(car, front, other(front), low(other(front)), low(front), true);
        Quad(car, {.5f, .6405f, -1.7f}, {.6f, .6405f, -1.7f}, {.6f, .667f, -1.5f}, {.5f, .667f, -1.5f}, false); // repeated by both branches
        Quad(car, {.5f, .6405f, -1.7f}, {.6f, .6405f, -1.7f}, {.6f, .667f, -1.5f}, {.5f, .667f, -1.5f}, true);
        const Motion m = Fit(car, body);
        Check(m.valid && m.turns && m.angle < 0, "a lid kept in the body");
        const P q = m.At(front, 0);
        Check(q[1] < SurfaceAt(body, q[0], q[2]) + .01f, "the housing stays above the bonnet");
        for (size_t i = 0; i < car.size(); i++) Check(car[i].moves == (i < 4), "the repeated triangles move");
    }
    Check(!Fit({}).valid, "nothing to move");
    float t = 0;
    int frames = 0;
    while (t < 1) t = Step(t, true, 1 / 30.f), ++frames;
    Check(frames >= 22 && frames <= 24 && Ease(0) == 0 && Ease(1) == 1, "travel time");
    while (t > 0) t = Step(t, false, 1 / 30.f);
    std::puts("popup lamps: ok");
}

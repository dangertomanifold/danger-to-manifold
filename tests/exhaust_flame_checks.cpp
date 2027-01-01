// The fire at the exhaust tips: its life, its place behind the bumper and its share of the vertex buffer.
#include "gt2view/exhaust_flame.h"
#include "gt2view/tailpipe.h"
#include <cstdlib>
#include <iostream>
#include <stdexcept>
using gt2view::ExhaustFlame;
static void Check(bool ok, const char* what) { if (!ok) throw std::runtime_error(what); }
static void BothSides() { // one pipe on each side: now this one, now that one, now and then both
    ExhaustFlame flame;
    Check(!flame.BothSides(), "the E46 has both on the left");
    flame.Place(-.5f, .5f, .1f, 2.2f);
    Check(flame.BothSides() && flame.Tips()[0][0] < 0 && flame.Tips()[1][0] > 0, "a pipe on each side");
    int left = 0, right = 0, both = 0;
    for (int i = 0; i < 2000; i++) {
        flame.Reset(), flame.Light(.8f, i % 2 != 0);
        const bool l = flame.StrengthOf(0, 0) > 0, r = flame.StrengthOf(1, 0) > 0;
        Check(l || r, "no side burns");
        (l && r ? both : l ? left : right)++;
        bool drawnLeft = false, drawnRight = false;
        for (const auto& p : flame.Geometry(0)) if (p.pos[1] > 0 && p.pos[2] < 2.3f) (p.pos[0] < 0 ? drawnLeft : drawnRight) = true;
        Check(drawnLeft == l && drawnRight == r, "the fire is on the wrong side");
    }
    std::cout << "left " << left << ", right " << right << ", both " << both << " of 2000\n";
    Check(left > 600 && right > 600 && both > 300 && both < 700, "the shares of the sides");
    const std::array<ExhaustFlame::Tip, 4> four{{{-.6f, .1f, 2.2f}, {-.5f, .1f, 2.2f}, {.5f, .1f, 2.2f}, {.6f, .1f, 2.2f}}};
    flame.Place(four);
    size_t most = 0;
    for (int i = 0; i < 100; i++) flame.Reset(), flame.LightLong(45), most = std::max(most, flame.Geometry(.5f).size());
    Check(most > 0 && most <= ExhaustFlame::kVertexBudget, "four pipes stay in the budget");
    const std::array<ExhaustFlame::Tip, 2> right2{{{.5f, .1f, 2.2f}, {.6f, .1f, 2.2f}}};
    flame.Place(right2), flame.Reset(), flame.Light(1, false);
    Check(!flame.BothSides() && flame.StrengthOf(0, 0) > 0, "two on the right are one bank");
}

static void OnePipe() { // one pipe burns with one flame, from its middle
    ExhaustFlame one, two;
    one.Place(-.37f, -.33f, .14f, 2.2f), two.Place(-.4f, -.3f, .14f, 2.2f);
    one.Light(1, false), two.Light(1, false);
    Check(std::abs(one.Tips()[0][0] + .35f) < .001f && one.Tips()[0] == one.Tips()[1], "the flame is off the pipe");
    Check(two.Tips()[0] != two.Tips()[1] && one.Geometry(0).size() < two.Geometry(0).size(), "two pipes, two flames");
}

static void Long() {
    ExhaustFlame flame;
    flame.LightLong(45);
    int steps = 0;
    for (; flame.Strength(0) > 0; steps++) {
        if (steps == 10) flame.Light(1, false); // a shot on top does not end it
        Check(steps > 40 || flame.Strength(0) > .1f, "it goes out on the way");
        flame.Step();
    }
    Check(steps == 45, "a long one lasts a second and a half");
    flame.LightLong(45), flame.Step(), flame.Step(), flame.Cut();
    for (steps = 0; flame.Strength(0) > 0; steps++) flame.Cut(), flame.Step();
    Check(steps <= 3, "the throttle ends it");

    std::srand(1);
    for (const int degrees : {30, 35}) { // ten minutes of driving: 4 s on the throttle, 2 s off it at high revs
        gt2view::OverrunFlame overrun;
        int lit = 0, last = -1000;
        for (int i = 0; i < 18000; i++) {
            const int s = overrun.Step(true, degrees, i % 180 >= 120, .8f, std::rand() % 100);
            if (!s) continue;
            Check(s >= 30 && s <= 54 && i - last >= gt2view::OverrunFlame::kPause, "its length and its pause");
            lit++, last = i;
        }
        std::cout << degrees << " degrees: " << lit << " long flames in ten minutes, 100 times off the throttle\n";
        Check(lit >= 3 && lit <= 25, "how often");
        gt2view::OverrunFlame quiet;
        for (int i = 0; i < 18000; i++) Check(!quiet.Step(false, 20, i % 180 >= 120, .8f, 0) && !gt2view::OverrunFlame{}.Step(true, 35, true, .3f, 0), "fire with little overrun");
    }
}

static void Pipes() { // small cards at the back of a body
    const auto card = [](float x, float wide, float z) {
        std::vector<gt2view::PipeCorner> c;
        const float h = .035f, a = x - wide / 2, b = x + wide / 2;
        for (const auto& [px, py] : {std::pair{a, .1f - h}, {b, .1f - h}, {a, .1f + h}, {b, .1f - h}, {b, .1f + h}, {a, .1f + h}}) c.push_back({px, py, z, (px - a) / wide, (py - .1f + h) / (2 * h)});
        return c;
    };
    Check(gt2view::FindPipeCards({}).empty(), "a pipe out of nothing");
    std::vector<gt2view::PipeCorner> body;
    for (const auto& [px, py] : {std::pair{-.9f, -.1f}, {.9f, -.1f}, {-.9f, 1.f}, {.9f, -.1f}, {.9f, 1.f}, {-.9f, 1.f}}) body.push_back({px, py, 2.2f, px, py});
    Check(gt2view::FindPipeCards({body}).empty(), "the bumper is no pipe");
    const auto one = gt2view::FindPipeCards({body, card(-.5f, .08f, 2.2f)});
    Check(one.size() == 1 && std::abs(one[0][0] + .5f) < .01f && std::abs(one[0][1] - .1f) < .01f, "one pipe");
    const auto two = gt2view::FindPipeCards({body, card(.5f, .08f, 2.2f), card(-.5f, .08f, 2.2f)});
    Check(two.size() == 2 && two[0][0] < 0 && two[1][0] > 0, "one on each side, the left one first");
    Check(gt2view::FindPipeCards({body, card(.5f, .18f, 2.2f), card(-.5f, .18f, 2.2f)}).size() == 4, "two on each card");
    Check(gt2view::FindPipeCards({body, card(-.5f, .155f, 2.2f)}).size() == 1, "one oval pipe");
    Check(gt2view::FindPipeCards({body, card(-.5f, .08f, 2.2f), card(-.45f, .2f, 2.13f)}).size() == 1, "the silencer behind a pipe is none");
    std::vector<gt2view::PipeCorner> box = card(-.5f, .08f, 2.2f); // a tube of any shape that a square card closes
    for (const float x : {-.54f, -.46f}) for (int k = 0; k < 3; k++) for (const auto& [y, z] : {std::pair{.065f, 2.1f}, {.065f, 2.2f}, {.135f, 2.1f}}) box.push_back({x, y, z, y, z});
    Check(gt2view::FindPipeCards({body, box}).size() == 1, "a tube with a square mouth");
}

int main() try {
    BothSides(), OnePipe(), Long(), Pipes();
    gt2view::ExhaustFlame flame;
    Check(flame.Geometry(0).empty(), "fire without a pop");
    for (const float power : {.25f, .6f, 1.f})
        for (const bool antilag : {false, true}) {
            flame.Reset(), flame.Light(power, antilag);
            const auto v = flame.Geometry(0);
            Check(!v.empty() && v.size() % 3 == 0 && v.size() <= gt2view::ExhaustFlame::kVertexBudget, "the vertices");
            for (const auto& p : v) {
                Check(p.pos[0] > -1.8f && p.pos[0] < .8f && p.pos[1] > -.46f && p.pos[1] < .7f && p.pos[2] > 1.4f && p.pos[2] < 3.65f, "a vertex leaves its place");
                for (const float c : p.color) Check(c >= 0 && c <= 1, "a colour");
            }
            int steps = 0;
            for (float last = flame.Strength(0); flame.Strength(0) > 0; steps++) { flame.Step(); Check(flame.Strength(0) < last, "it fades"); last = flame.Strength(0); }
            Check(steps >= (antilag ? 5 : 3) && steps <= 7 && flame.Geometry(0).empty(), "its life");
        }
    std::cout << "exhaust flame passed\n";
    return 0;
} catch (const std::exception& e) { std::cerr << "FAIL " << e.what() << "\n"; return 1; }

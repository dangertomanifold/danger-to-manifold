// The fire at the exhaust tips: its life, its place behind the bumper and its share of the vertex buffer.
#include "gt2view/exhaust_flame.h"
#include <iostream>
#include <stdexcept>
static void Check(bool ok, const char* what) { if (!ok) throw std::runtime_error(what); }
int main() try {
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

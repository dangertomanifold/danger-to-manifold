// The rubber on the road (gt2view/tyre_marks.h): where strips begin and end, and that the oldest make room.
#include <cstdio>
#include <cstdlib>
#include "gt2view/tyre_marks.h"
using gt2view::TyreMarks;

static void Check(bool ok, const char* what) {
    if (ok) return;
    std::printf("FAILED: %s\n", what);
    std::exit(1);
}

int main() {
    const auto flat = [](const TyreMarks::Vec&) { return 2.f; };
    const auto drive = [&](TyreMarks& marks, size_t wheel, float from, int steps, float pace, float slide) {
        for (int i = 0; i < steps; i++) marks.Step(wheel, {{from + float(i) * pace, 2.f, 0.f}, 0, 1, .2f, slide}, flat);
        return from + float(steps) * pace;
    };
    Check(TyreMarks::Level(0) == 0 && TyreMarks::Level(.15f) == 0 && TyreMarks::Level(1) == 1 && TyreMarks::Level(.4f) > 0, "level");
    TyreMarks marks;
    float x = drive(marks, 0, 0, 20, 1, 0);
    Check(marks.Empty(), "a rolling tyre leaves nothing");
    x = drive(marks, 0, x, 10, 1, 1);
    Check(marks.Pieces() == 8, "one piece a step, one step late");
    x = drive(marks, 0, x, 10, 1, 0);
    const int closed = marks.Pieces();
    Check(closed == 10, "a strip runs out and ends");
    drive(marks, 0, x + 50, 3, 1, 1);
    Check(marks.Pieces() == closed + 1, "no strip across a jump");
    drive(marks, 1, 0, 50, .001f, 1);
    Check(marks.Pieces() == closed + 1, "a car that stands still adds nothing");
    for (int i = 0; i < 40; i++) marks.Step(2, {{float(i), 2.f, 9.f}, 0, 1, .2f, i < 20 ? 1.f : 1.f}, [](const TyreMarks::Vec&) { return -1e9f; });
    Check(marks.Pieces() > closed + 30, "no road found: the tyre's own height");
    for (size_t w = 0; w < 8; w++) drive(marks, w, 100, 3000, 1, 1);
    Check(marks.Pieces() <= int(gt2view::SceneRendererState::kTyreMarkPieces) && marks.Pieces() > int(gt2view::SceneRendererState::kTyreMarkPieces) - 64 - 1, "a fixed number of pieces");
    marks.Reset();
    Check(marks.Empty(), "a new race has a clean road");
    const float all[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 10};
    Check(TyreMarks::Visible({-1, -1, -1}, {1, 1, 1}, all) && !TyreMarks::Visible({11, 0, 0}, {12, 1, 1}, all), "what the picture shows");
    std::printf("tyre marks: OK\n");
}

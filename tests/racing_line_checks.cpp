// The racing line (gt2view/racing_line.h): where it says brake, and what it draws.
#include <cstdio>
#include <cstdlib>
#include "gt2view/racing_line.h"
using gt2view::RacingLine;

static void Check(bool ok, const char* what) {
    if (ok) return;
    std::printf("FAILED: %s\n", what);
    std::exit(1);
}

int main() {
    // 900 m round, flat out but for one corner at 600..660 m that takes 20 m/s; the car stops from 40 m/s in 80 m.
    const auto course = [](size_t from, size_t to) {
        std::vector<RacingLine::Point> points(300);
        for (size_t i = 0; i < points.size(); i++) {
            auto& p = points[i];
            const float z = float(i) * RacingLine::kStep;
            p.left = {-.5f, 1, z}, p.right = {.5f, 1, z}, p.road = true, p.length = RacingLine::kStep, p.braking = .05f;
            if (i >= from && i < to) p.limit = 20;
        }
        return points;
    };
    RacingLine line;
    Check(line.Empty() && line.Build(0, 30, RacingLine::kFull).empty(), "nothing without a course");
    line.Set(course(200, 220), false);
    Check(line.Allowed(210) == 20 && line.Allowed(199) > 20 && line.Allowed(220) > 100, "the corner, and free after it");
    const float road = (40 * 40 - 20 * 20) * .05f * RacingLine::kReserve; // from 40 to 20 m/s
    const size_t brake = 200 - size_t(road / RacingLine::kStep);
    Check(line.Allowed(brake - 3) > 40 && line.Allowed(brake + 3) < 40, "the braking point of a car at 40 m/s");
    for (size_t i = 120; i < 200; i++) Check(line.Allowed(i) >= line.Allowed(i + 1), "slower and slower up to the corner");
    line.Set(course(0, 10), false);
    Check(line.Allowed(299) < 30, "a corner right after the start line is seen from the lap before");
    line.Set(course(0, 10), true);
    Check(line.Allowed(299) > 100, "but not on a road that ends there");
    auto ended = course(200, 220);
    for (size_t i = 190; i < ended.size(); i++) ended[i].road = false;
    line.Set(ended, true);
    Check(line.Allowed(189) > 100 && line.Build(540, 40, RacingLine::kFull).size() < 2 * 54 * 12, "nothing after the end of a road, and no braking for it");

    Check(RacingLine::Heat(20, 40) == 0 && RacingLine::Heat(40, 40) == 1 && RacingLine::Heat(50, 40) == 2, "green, yellow, red");
    line.Set(course(200, 220), false);
    Check(line.Build(0, 30, RacingLine::kOff).empty(), "off");
    Check(line.Build(0, 30, RacingLine::kBraking).empty(), "only where to brake: nothing on a straight");
    const auto all = line.Build(0, 30, RacingLine::kFull), red = line.Build(510, 45, RacingLine::kBraking);
    Check(!all.empty() && all.size() % 6 == 0 && all.size() <= RacingLine::kVertices, "all of it");
    const auto& green = all[all.size() / 2 + 1].color;
    Check(green[1] > green[0] * 3, "a straight is green");
    Check(!red.empty(), "a fast car before the corner");
    const auto& hot = red[red.size() / 2 + 1 + 36 * 6].color;
    Check(hot[0] > hot[1] * 3, "and that is red");
    for (const auto& v : all) Check(v.pos[2] > 0 && v.pos[2] < RacingLine::Reach(30) + 2 * RacingLine::kStep && v.pos[1] > 1 && v.pos[1] < 1.1f, "on the road ahead");
    Check(!line.Build(890, 30, RacingLine::kFull).empty(), "over the start line");
    for (float at = 0; at < 900; at += 7) Check(line.Build(at, 120, RacingLine::kFull).size() <= RacingLine::kVertices, "never more than its place");
    for (const float aside : {-6.f, -1.f, .5f, 4.f}) { // the way from the grid to the line
        const float over = RacingLine::StartLength(aside);
        Check(RacingLine::StartShare(0, aside) == 1 && RacingLine::StartShare(over, aside) == 0 && RacingLine::StartShare(over + 50, aside) == 0, "from under the car to the line");
        for (float at = 0; at < over; at += 1) {
            const float step = RacingLine::StartShare(at, aside) - RacingLine::StartShare(at + 1, aside);
            Check(step >= 0 && step * std::abs(aside) < .1f, "gently");
        }
    }
    std::printf("racing line: OK\n");
}

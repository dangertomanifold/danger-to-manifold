#include "gt2formats/lap_delta.h"
#include <cmath>
#include <cstdio>
#include <stdexcept>
using gt2::LapDelta;
static void Check(bool ok, const char* what) { if (!ok) throw std::runtime_error(what); }
int main() try {
    const auto file = std::filesystem::temp_directory_path() / "gt2-lap-delta" / "course_car.txt";
    std::filesystem::remove(file);
    constexpr double length = 3004;
    LapDelta d;
    double at = length - 40, clock = 0, lineAt = 0;
    int lap = 0, last = -1; // the grid is before the line
    // Drives at `speed` (m/s) until the line is crossed, checks the difference on the way.
    auto drive = [&](double speed, bool own, auto&& check) {
        const int start = lap;
        for (int i = 0; i < 100000 && lap == start; i++) {
            clock += 1000 / 30.0, at += speed / 30;
            if (at >= length) {
                at -= length;
                const double crossed = clock - at / speed * 1000;
                if (lap > 0) last = int(std::lround(crossed - lineAt));
                lineAt = crossed, lap++;
            }
            d.Step(lap, at, int(clock - lineAt), last, own);
            if (lap == start) check(at);
        }
    };
    auto none = [&](double) { Check(!d.Difference(), "no best lap, no difference"); };
    d.Start(length, file);
    drive(20, true, none);
    drive(50, true, none);
    Check(d.BestMs() > 59900 && d.BestMs() < 60200, "the first lap is the best one");
    drive(40, true, [&](double m) { if (m > 20) Check(d.Difference() && std::abs(*d.Difference() - (m / 40 - m / 50)) < .05, "behind, growing"); });
    Check(d.BestMs() < 60200, "a slower lap is not the best");
    drive(60, false, [&](double m) { if (m > 20) Check(std::abs(*d.Difference() - (m / 60 - m / 50)) < .05, "ahead"); });
    Check(d.BestMs() > 59900, "the hired driver's lap does not count");
    for (int i = 0; i < 2; i++) drive(60, true, [](double) {}); // the player takes over after the line, so the next lap counts
    Check(d.BestMs() > 49900 && d.BestMs() < 50200, "a faster lap replaces it");
    for (int i = 0; i < 90; i++) { clock += 1000 / 30.0, at = std::max(0.0, at - 1); d.Step(lap, at, int(clock - lineAt), last, true); } // backwards
    Check(d.Difference() && std::isfinite(*d.Difference()), "going backwards");
    LapDelta next;
    next.Start(length, file);
    Check(next.BestMs() == d.BestMs(), "kept for the next race");
    next.Start(length + 500, file);
    Check(next.BestMs() == -1, "another layout starts anew");
    d.Start(length, file), at = 0, lap = 1, lineAt = clock;
    d.Step(1, 5, 100, -1, true), d.Step(1, 2000, 200, -1, true), d.Step(1, 2990, 300, -1, true), d.Step(2, 1, 0, 400, true);
    Check(d.BestMs() > 49900, "a jump over the course is no lap");
    std::filesystem::remove_all(file.parent_path());
    std::puts("lap delta passed");
} catch (const std::exception& e) { std::fprintf(stderr, "FAILED: %s\n", e.what()); return 1; }

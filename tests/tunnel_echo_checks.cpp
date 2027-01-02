// The echo of tunnels: where a course has one (gt2view/tunnel_map.h) and what it does to the sound (game/audio/tunnel_echo.h).
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <initializer_list>
#include <vector>
#include "game/audio/tunnel_echo.h"
#include "gt2view/tunnel_map.h"

static int failed = 0;
static void Check(bool ok, const char* what) { if (!ok) failed++, std::printf("FAILED: %s\n", what); }

int main() {
    using gt2view::TunnelMap;
    const auto course = [](std::initializer_list<std::array<int, 2>> roofs) { // metres from, to
        std::vector<float> r(1000, 0.f);
        for (const auto& t : roofs) for (int m = t[0]; m < t[1]; m += 3) r[size_t((m / 3) % 1000)] = 6;
        return r;
    };
    TunnelMap map;
    map.Set(course({{600, 900}, {1200, 1206}, {1500, 1530}}), false);
    Check(map.Tunnels().size() == 2, "a gantry is no tunnel");
    Check(map.At(300) == 0 && map.At(1203) == 0, "silent in the open");
    Check(map.At(750) > .95f, "whole echo deep in a long tunnel");
    Check(map.At(1515) > .1f && map.At(1515) < .6f, "a short one has less");
    Check(map.At(594) > 0 && map.At(594) < map.At(603) && map.At(603) < map.At(615), "it grows through the mouth");
    Check(map.At(750 + 3000) == map.At(750), "the next lap is the same");
    map.Set(course({{2900, 3100}}), false);
    Check(map.Tunnels().size() == 1 && map.At(0) > .9f, "one tunnel over the finish line");
    map.Set(course({{600, 700}, {707, 800}}), false);
    Check(map.Tunnels().size() == 1, "a hole in the roof does not end it");
    map.Set(std::vector<float>(1000, 6.f), false);
    Check(map.Tunnels().size() == 1 && map.At(1500) > .9f, "a roof all the way round");
    map.Set({}, false);
    Check(map.At(10) == 0, "no course");

    gt2::audio::TunnelEcho echo;
    const auto run = [&](float amount, double seconds, bool sound) { // the energy the echo adds, the highest sample
        echo.Set(amount);
        std::array<double, 2> r{};
        static uint32_t seed = 1;
        for (int block = 0; block < int(seconds * 100); block++) {
            float dry[882], wet[882];
            for (float& s : dry) seed = seed * 1664525 + 1013904223, s = sound ? float(int32_t(seed)) / 2147483648.f * .3f : 0;
            std::copy(dry, dry + 882, wet);
            echo.Mix(wet, 441);
            for (int i = 0; i < 882; i++) r[0] += double(wet[i] - dry[i]) * (wet[i] - dry[i]), r[1] = std::max(r[1], double(std::fabs(wet[i])));
        }
        r[0] /= seconds * 88200;
        return r;
    };
    Check(run(0, 1, true)[0] == 0, "untouched in the open");
    run(1, 2, true);
    const auto full = run(1, 2, true), later = run(1, 20, true);
    const double dry = .3 * .3 / 3;
    std::printf("echo against the sound: %.1f dB\n", 10 * std::log10(full[0] / dry));
    Check(full[1] < .91, "no crackling");
    Check(full[0] > dry * .05 && full[0] < dry * .7, "heard, but under the sound itself");
    Check(later[0] < full[0] * 1.2, "it does not build up");
    const auto tail = run(1, .2, false), end = run(1, 2, false), gone = run(1, 1, false);
    Check(tail[0] > full[0] * .02, "it rings on");
    Check(end[0] < tail[0] && gone[0] < full[0] * 1e-4, "and dies");
    run(1, 1, true);
    run(0, 4, true);
    Check(echo.Silent() && run(0, 1, true)[0] == 0, "left behind in the open");
    std::printf(failed ? "%d failed\n" : "tunnel echo: all passed\n", failed);
    return failed != 0;
}

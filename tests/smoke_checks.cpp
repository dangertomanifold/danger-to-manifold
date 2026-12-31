// Our smoke (gt2view/smoke.h), what makes the exhaust smoke and the film's warning (gt2formats/exhaust_smoke.h).
#include "gt2formats/exhaust_smoke.h"
#include "gt2view/smoke.h"
#include "gt2game/manifold_board.h"
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <stdexcept>
static void Check(bool ok, const char* what) { if (!ok) throw std::runtime_error(what); }
int main(int argc, char** argv) try {
    using gt2view::SmokeCloud;
    const float eye[3] = {0, 1.5f, 8}, right[3] = {1, 0, 0}, up[3] = {0, 1, 0}, forward[3] = {0, 0, -1};
    const auto pictures = SmokeCloud::Textures();
    for (int n = 0; n < SmokeCloud::kTextures; n++)
        for (int i = 0; i < SmokeCloud::kTexture; i++)
            for (int at : {i, i * SmokeCloud::kTexture, (SmokeCloud::kTexture - 1) * SmokeCloud::kTexture + i})
                Check(pictures[size_t(n) * SmokeCloud::kTexture * SmokeCloud::kTexture + size_t(at)] >> 24 < 20, "a picture reaches its edge");
    { // the slides of a Viper in the game: rolling, pulling away, burning its tyres, braking, drifting, parked askew
        using gt2view::TyreSlide;
        Check(TyreSlide(-.04f, 2, 30) == 0 && TyreSlide(-.1f, 0, 5) == 0, "a rolling tyre smokes");
        Check(TyreSlide(-.46f, 0, 0) == 1 && TyreSlide(-.25f, 0, 15) > .3f, "a burnout without smoke");
        Check(TyreSlide(.18f, 0, 15) > .1f && TyreSlide(.6f, 0, 20) == 1, "locked wheels");
        Check(TyreSlide(0, 20, 20) > .6f && TyreSlide(0, -160, 20) > .6f && TyreSlide(0, 40, 0) == 0, "a drift");
    }
    size_t most[2] = {};
    for (const bool hard : {false, true}) {
        SmokeCloud c;
        for (int i = 0; i < 120; i++) {
            c.Step();
            for (size_t w = 0; w < 24; w++) c.Tyre(w, {float(w), 0, -float(i) * .6f}, hard ? 1.f : .2f, 0);
            for (float ahead : {0.f, .5f, 1.f}) {
                const auto v = c.Geometry(eye, right, up, forward, ahead, {1, 1, 1}, 1000);
                Check(v.size() % 6 == 0 && v.size() <= size_t(SmokeCloud::kPuffs) * 6, "the vertex budget");
                for (const auto& p : v) Check(p.coverage > 0 && p.coverage <= .7f && std::isfinite(p.pos[0] + p.pos[1] + p.pos[2]) && p.pos[1] > -.9f, "a vertex");
            }
            most[hard] = std::max(most[hard], c.Count());
        }
        for (int i = 0; i < 120; i++) c.Step();
        Check(c.Count() == 0, "it clears");
    }
    Check(most[0] > 20 && most[1] > most[0], "a hard slide smokes more");

    { // the budget: what six smoking cars cover, and that a lower quality covers less without the smoke going away
        SmokeCloud c;
        const float lens = 2.2f, aspect = 16.f / 9;
        const float projection[16] = {lens / aspect, 0, 0, 0, 0, -lens, 0, 0, 0, 0, 0, -1, 0, lens * 1.5f, .1f + 0, 8};
        const auto covered = [&](const std::vector<gt2view::SceneVertex>& v) { // whole pictures, by clipping each square's box
            float all = 0;
            for (size_t i = 0; i < v.size(); i += 6) {
                const std::vector<gt2view::SceneVertex> square(v.begin() + ptrdiff_t(i), v.begin() + ptrdiff_t(i) + 6);
                const auto a = SmokeCloud::Area(square, projection);
                all += std::max(0.f, a[2] - a[0]) * std::max(0.f, a[3] - a[1]);
            }
            return all;
        };
        float high = 0, medium = 0, low = 0;
        for (int i = 0; i < 240; i++) {
            c.Step();
            for (size_t w = 0; w < 24; w++) c.Tyre(w, {-4 + 1.6f * float(w % 6), 0, 2 - float(w / 6) * 3 - .1f * float(i % 7)}, 1, 0);
            float now[3];
            for (int q = 0; q < 3; q++) {
                const auto v = c.Geometry(eye, right, up, forward, 1, {1, 1, 1}, 1000, SmokeCloud::Quality(q, lens, aspect));
                for (const auto& p : v) Check(p.coverage > 0 && p.coverage <= .85f, "a budgeted vertex");
                now[q] = covered(v);
            }
            if (i < 60) continue;
            low += now[0], medium += now[1], high += now[2];
        }
        std::printf("whole pictures of smoke: high %.1f, medium %.1f, low %.1f\n", high / 180, medium / 180, low / 180);
        Check(high > medium && medium > low && low > 180 * 2, "each quality covers less, none is empty");
        Check(medium < 180 * 12 * 2.2f && low < 180 * 6 * 2.2f, "the limits"); // the boxes of turned squares are up to twice their area
    }
    using gt2::wear::Wear;
    const auto run = [](Wear w, bool turbo, bool diesel, float afr, bool lift) {
        gt2::ExhaustSmoke s;
        for (int i = 0; i < 60; i++) s.Step(w, turbo, diesel, 1, .9f, afr);
        if (lift) for (int i = 0; i < 8; i++) s.Step(w, turbo, diesel, 0, .8f, afr);
        return std::pair{s.oil, s.soot};
    };
    Wear fresh, tired; tired.turbo = .85;
    Check(run(fresh, true, false, 12, true).first == 0, "a healthy car is clean");
    Check(run(tired, true, false, 12, true).first > .7f && run(tired, true, false, 12, true).first > 2 * run(tired, true, false, 12, false).first, "off the throttle it smokes most");
    Check(run(tired, false, false, 12, true).first == 0, "no turbo, no seals");
    Wear rings; rings.engine = .85;
    Check(run(rings, false, false, 12, false).first > .3f, "worn rings");
    Check(run(fresh, true, true, 15.5f, false).second > .6f && run(fresh, true, true, 20, false).second < .05f && run(fresh, true, false, 11, false).second == 0, "soot is a rich diesel's");

    { // the smoke map, over a clean map: when it smokes and how much
        const auto drive = [&](int smoke, float revs, int shiftAt) {
            gt2::ExhaustSmoke s;
            std::vector<float> soot;
            for (int i = 0; i < 180; i++) {
                const bool on = i >= 30 && i < 150;
                s.Step(fresh, false, true, on ? 1.f : 0.f, revs, 20, smoke, i >= shiftAt && i < shiftAt + 6);
                soot.push_back(s.soot);
            }
            return soot;
        };
        for (int level = 0; level <= 2; level++) {
            const auto s = drive(level, .4f, 110);
            std::printf("smoke map %d: idle %.2f, tip-in %.2f, steady %.2f, after a shift %.2f, off the throttle %.2f\n", level, s[29], *std::max_element(s.begin() + 30, s.begin() + 50), s[109], *std::max_element(s.begin() + 116, s.begin() + 130), s[175]);
            const float press = *std::max_element(s.begin() + 30, s.begin() + 50), shift = *std::max_element(s.begin() + 116, s.begin() + 130);
            Check(s[29] < .02f && s[175] < .05f, "smoke without throttle");
            if (level == 0) Check(s[109] < .05f, "a clean map smokes with the smoke map off");
            if (level == 1) Check(press > .7f && s[109] > .1f && s[109] < .35f && shift > 2 * s[109], "light: a cloud, then a haze");
            if (level == 2) Check(press > 1.1f && s[109] > .7f && press > 1.3f * s[109], "strong: always thick, most from low revs");
        }
        const auto low = drive(2, .25f, 999), high = drive(2, .9f, 999);
        Check(*std::max_element(low.begin(), low.end()) > *std::max_element(high.begin(), high.end()) + .2f, "low revs smoke more");
        gt2::ExhaustSmoke petrol, puff;
        for (int i = 0; i < 60; i++) petrol.Step(fresh, true, false, 1, .5f, 0, 2);
        Check(petrol.soot == 0, "a petrol engine has no smoke map");
        puff.Puff(1), puff.Step(fresh, true, true, 0, .5f, 20);
        Check(puff.soot > .25f, "a diesel's pop");
    }

    gt2::ManifoldWarning m;
    int shown = 0, times = 0;
    for (int i = 0; i < 30 * 60 * 5; i++) { const bool was = m.Shown(); m.Step(tired, true, 1, .95f); shown += m.Shown(), times += m.Shown() && !was; }
    std::cout << "manifold: " << times << " warnings in 5 minutes, " << shown / 30 << " s\n";
    Check(times >= 20 && times <= 40 && shown < 30 * 200, "the warning is often there, not always");
    Wear half; half.engine = .45;
    m.Reset();
    for (int i = 0; i < 900; i++) { m.Step(half, true, 1, .95f); Check(!m.Shown(), "not worn enough for the warning"); }
    m.Reset();
    for (int i = 0; i < 900; i++) { m.Step(fresh, true, 1, .95f); Check(!m.Shown(), "a healthy manifold"); }
    m.Reset();
    for (int i = 0; i < 900; i++) { m.Step(tired, true, .5f, .95f); Check(!m.Shown(), "half throttle"); }
    if (argc > 1) {
        const auto board = gt2game::ManifoldBoard();
        std::ofstream(argv[1], std::ios::binary).write(reinterpret_cast<const char*>(board.data()), std::streamsize(board.size() * 4));
    }
    std::cout << "smoke passed (" << most[0] << " / " << most[1] << " puffs)\n";
    return 0;
} catch (const std::exception& e) { std::cerr << "FAIL " << e.what() << "\n"; return 1; }

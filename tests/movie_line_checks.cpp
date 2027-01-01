// The film lines: when they come, and that they do not come too often.
#include <cstdio>
#include <filesystem>
#include <memory>
#include <set>
#include <string>

#include "no_drift.h"
#include "game/career/achievements.h"
#include "game/career/career_state.h"
#include "gt2export/png_writer.h"
#include "line_sticker.h"
#include "race_lines.h"

namespace lines = gt2::career::lines;
namespace feats = gt2::career::feats;
static int failures = 0, checks = 0;
static void Check(bool ok, const std::string& what) { checks++; if (!ok) failures++, std::printf("FAILED: %s\n", what.c_str()); }
static int Said() { const auto id = lines::Take(); return lines::Reset(), id.value_or(-1); }

int main(int argc, char** argv) {
    feats::SetStore({});
    using N = gt2game::RaceLines::Now;
    const auto fresh = [] { feats::SetStore({}), lines::Reset(); };

    // The results.
    std::set<std::string> middle;
    for (int i = 0; i < 64; i++) middle.insert(lines::AfterRace(2 + i % 4, 6));
    Check(middle == std::set<std::string>{lines::Text(lines::kAlmost), lines::Text(lines::kFirstOrLast)}, "second to fifth: one of the two");
    lines::Reset();
    Check(lines::Say(lines::kHouston) && !lines::AfterRace(3, 6).empty() && !lines::Take() && !lines::Say(lines::kHouston), "the results silence the picture");
    lines::Reset(), lines::Comment("x");
    Check(!lines::Say(lines::kHouston) && !lines::Take() && lines::TakeComment() == "x" && !lines::TakeComment(), "a comment, once and alone");
    lines::Reset();
    for (int i = 0; i < 9; i++) Check(lines::AfterRace(6, 6) == lines::Text(lines::kSerious) && lines::AfterRace(2, 2) == lines::Text(lines::kSerious), "last");
    Check(lines::AfterRace(1, 6, .3) == lines::Text(lines::kInch) && lines::AfterRace(1, 6, .8).empty() && lines::AfterRace(1, 6).empty() && lines::AfterRace(0, 6).empty(), "a close win, a clear one, given up");
    Check(lines::AfterRace(1, 6, .3, true) == lines::Text(lines::kMoney) && lines::AfterRace(1, 6, .3, true) == lines::Text(lines::kInch), "a big prize, every second time");
    Check(lines::PrizeIsBig(10000, 900000) && lines::PrizeIsBig(3000, 5000) && !lines::PrizeIsBig(3000, 50000) && !lines::PrizeIsBig(1000, 0), "what is big");

    // Over the picture.
    fresh();
    Check(lines::Say(lines::kAfford) && !lines::Say(lines::kHouston) && Said() == lines::kAfford, "one at a time");
    Check(!lines::Say(lines::kAfford) && !lines::Say(lines::kAfford) && lines::Say(lines::kAfford), "not every time");
    lines::Reset();
    Check(lines::SayOnce(lines::kIAmSpeed, "a") && Said() == lines::kIAmSpeed && !lines::SayOnce(lines::kIAmSpeed, "a") && lines::SayOnce(lines::kIAmSpeed, "b"), "once for a car");
    fresh(), lines::on = false;
    Check(!lines::Say(lines::kHouston) && lines::AfterRace(2, 6).empty(), "switched off");
    lines::on = true, fresh();
    for (int i = 1; i <= 20; i++) lines::AfterQuarter(13000, "x"), Check(Said() == (i % 10 ? -1 : int(lines::kQuarter)), "every tenth run");
    lines::AfterQuarter(10900, "x"), Check(Said() == lines::kTenSecond, "under 11 s");
    lines::AfterDuel(false, false, 250), Check(Said() == lines::kAlmost, "lost by a whisker");
    lines::AfterDuel(true, false, 250), Check(Said() == lines::kInch, "won by one");
    lines::AfterDuel(false, false, 350), lines::AfterDuel(false, true, 10), Check(Said() == -1, "not close, or red");
    auto car = std::make_unique<gt2::career::GarageCar>();
    car->weightDrive = 600 | 1 << 13, lines::Bought(*car, 1500), Check(Said() == lines::kFriend, "a small car");
    car->weightDrive = 1400, lines::Bought(*car, 1500), car->weightDrive = 600, lines::Bought(*car, 30000), Check(Said() == -1, "a big one, a dear one");

    // The race: 3 laps of 2 km, 30 steps a second.
    N base;
    base.car = "car", base.kmh = 120, base.rpm = 5000, base.limitRpm = 7000, base.throttle = 1, base.gear = 3, base.manual = true, base.lap = 2000, base.all = 6000, base.place = 3, base.cars = 6;
    const auto race = [&](auto&& change) { // what was said during it
        fresh();
        gt2game::RaceLines watch;
        std::multiset<int> said;
        for (int i = 0; i < 5500; i++) {
            N n = base;
            n.done = i / 30. * 120 / 3.6;
            if (n.done >= n.all) n.finished = true, n.home = n.place;
            change(n, i);
            watch.Step(n);
            if (const int id = Said(); id >= 0) said.insert(id);
        }
        return said;
    };
    using S = std::multiset<int>;
    Check(race([](N&, int) {}) == S{}, "an ordinary race");
    Check(race([](N& n, int i) { n.kmh = i > 900 && i < 1200 ? 260 : i >= 1200 && i < 1500 ? 310 : 120; }) == S{lines::kNeedForSpeed, lines::kIAmSpeed}, "fast and faster");
    Check(race([](N& n, int i) { n.dead = i > 900; }) == S{lines::kHouston}, "the engine");
    Check(race([](N& n, int) { n.dead = true; }) == S{}, "it was broken before");
    Check(race([](N& n, int) { n.hurt = true; }) == S{lines::kFlesh}, "home in a wreck");
    Check(race([](N& n, int i) { n.loose = i > 900 && i < 1040 ? 4 : 0; }) == S{lines::kRoads}, "through the fields");
    Check(race([](N& n, int i) { n.loose = i > 900 && i < 1000 ? 4 : 0; }) == S{}, "a short trip");
    Check(race([](N& n, int i) { n.dirt = true, n.loose = i > 900 ? 4 : 0; }) == S{}, "a rally");
    Check(race([](N& n, int i) { n.behind = i > 600 && i < 2500 ? (i % 200 < 40 ? 1.5 : .8) : 9; }) == S{lines::kShallNotPass}, "on the bumper for a lap");
    Check(race([](N& n, int i) { n.behind = .8, n.place = i % 1500 < 750 ? 3 : 4; }) == S{}, "he passes now and then");
    Check(race([](N& n, int i) { n.place = i < 4500 ? 2 : 1; }) == S{lines::kHasta}, "the lead in the last lap");
    Check(race([](N& n, int i) { n.place = i < 2000 ? 2 : 1; }) == S{}, "the lead long before");
    Check(race([](N& n, int i) { n.place = i >= 4500 && i < 4515 ? 1 : 2; }) == S{}, "and lost at once");
    const auto shifts = [](double at) { return [at](N& n, int i) { n.gear = 2 + i / 60 % 2, n.rpm = i % 60 > 56 ? at : 5000; }; };
    Check(race(shifts(4000)) == S{lines::kGranny}, "short shifts");
    Check(race(shifts(6500)) == S{}, "good ones");
    Check(race([&](N& n, int i) { shifts(4000)(n, i), n.manual = false; }) == S{}, "the gearbox does it");
    Check(race([&](N& n, int i) { n.strip = true, n.gear = i < 90 ? 1 : 2, n.rpm = i < 90 ? 3000 : 2500; }) == S{lines::kTooSoon}, "far too early on the strip");
    Check(race([&](N& n, int i) { n.strip = true, n.red = i > 20; }) == S{lines::kTooSoon}, "a red light");
    gt2game::RaceLines close;
    for (int i = 0; i < 60; i++) { N n = base; n.home = i < 20 ? 0 : i < 26 ? 1 : 2; close.Step(n); }
    Check(close.Gap() > .19 && close.Gap() < .21, "the gap over the line");

    if (argc > 1)
        for (int i = 0; i < lines::kCount; i++) {
            const auto b = gt2game::LineSticker(lines::Text(i), 1);
            for (int y = 0; y < b.H; y++) Check(!(b.px[size_t(y * b.W)] >> 24) && !(b.px[size_t(y * b.W + b.W - 1)] >> 24), "it fits");
            gt2::WritePngRgba(std::string(argv[1]) + "/line-" + std::to_string(i) + ".png", b.W, b.H, {reinterpret_cast<const uint8_t*>(b.px.data()), b.px.size() * 4});
        }
    for (const auto language : {gt2::lang::Language::kPolish, gt2::lang::Language::kEnglish}) { // the remarks on a four-wheel drive car
        gt2::lang::Use(language);
        std::string last;
        for (int i = 0; i < 12; i++) {
            const std::string words = gt2game::FourWheelWords();
            Check(!words.empty() && words != last, "another remark"), last = words;
            const auto b = gt2game::LineSticker(words, 1);
            for (int y = 0; y < b.H; y++) Check(!(b.px[size_t(y * b.W)] >> 24) && !(b.px[size_t(y * b.W + b.W - 1)] >> 24), "a remark fits");
            if (argc > 1) gt2::WritePngRgba(std::string(argv[1]) + "/awd-" + (language == gt2::lang::Language::kPolish ? "pl-" : "en-") + std::to_string(i) + ".png", b.W, b.H, {reinterpret_cast<const uint8_t*>(b.px.data()), b.px.size() * 4});
        }
    }
    std::printf("film lines: %d checks, %d failed\n", checks, failures);
    return failures != 0;
}

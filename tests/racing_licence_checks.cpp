// The Racing Licence: its rules, its medals in the career, its pages; with a disc the laps themselves: [out folder] [disc] [margin].
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <memory>

#include "game/career/career_state.h"
#include "game/career/results.h"
#include "gt2export/png_writer.h"
#include "gt2formats/car_info.h"
#include "gt2formats/gtmode_tables.h"
#include "race_common.h"
#include "racing_licence.h"

using namespace gt2;
using namespace gt2game;
namespace rl = career::racing_licence;
using rl::Judge;
namespace {
int failed = 0;
void Check(bool ok, const std::string& what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    failed += !ok;
}
Judge Drive(unsigned rules, std::initializer_list<std::pair<double, Judge::Sample>> parts) {
    Judge j(rules);
    for (const auto& [seconds, at] : parts) for (int i = 0; i < int(std::lround(seconds * 30)); i++) j.Step(at, 1 / 30.0);
    return j;
}
void Laps(const char* disc_, double) {
    DiscImage disc(disc_);
    GtfsVolume vol(disc);
    const auto tables = CarParamTables::Load(vol);
    for (const rl::Test& t : rl::Tests()) {
        RaceData rd;
        LoadRaceTrack(disc, vol, t.track, DataOptions{}, rd);
        const uint32_t id = PackCarId(t.car);
        const auto config = CatalogueCarConfig(tables, id);
        Check(config.has_value(), std::string(t.car) + " is in the catalogue");
        if (!config) continue;
        AddCarRecord(vol, tables, id, *config, 0, rd);
        rd.gridSlots.assign(1, 0);
        RaceOptions race;
        race.laps = 99, race.aiPlayer = true;
        sim::RaceSim sim;
        SetupRace(sim, rd, 1, race);
        const rl::Test free{t.grade, t.number, t.name, t.track, t.course, t.car, t.kind, 0, t.chip, t.what, t.times, t.splits};
        licence::Lap lap(free);
        sim::PadRecord pad{};
        double spin = 0, longest = 0;
        int off = 0, wall = 0, steps = 0, run = 0;
        for (; steps < 30 * 400 && lap.judge.Now() == Judge::State::kRunning; steps++) {
            sim.Step(&pad), lap.After(sim);
            const auto& b = sim.CarAt(0).body;
            off += std::all_of(std::begin(b.wheels), std::end(b.wheels), [](const auto& w) { return w.surface >= 2; }), wall += b.contactFlags & 1;
            double now = 0;
            for (int i = 0; i < 4; i++) if (b.wheels[i].contactFlags & 0xC) now = std::max(now, double(b.wheels[i].slipRatio) / std::min<int>(-1, b.tyres[i / 2].peakSlipRatioNeg));
            if (b.forwardSpeed > 45000) spin = std::max(spin, now), run = now > Judge::kSpinRatio ? run + 1 : 0, longest = std::max(longest, run / 30.0);
        }
        std::printf("%d-%d %-20s %-24s %s: the AI %.3f s, sectors", t.grade, t.number + 1, t.name, t.course, t.car, lap.judge.Time() / 1000.0);
        for (int s : lap.Splits()) std::printf(" %d", s);
        std::printf(", length %.0f m, off %d, wall %d steps, spin up to %.1f, longest %.2f s, clean %d; gold %.3f\n", rd.extras.courseLength / 65536.0, off, wall, spin, longest, lap.judge.Clean(), t.times[0] / 1000.0);
        Check(lap.judge.Now() == Judge::State::kDone && lap.judge.Time() > 20000, "  the lap is finished and timed");
        int lines = 0;
        for (int s : t.splits) lines += s > 0;
        Check(lines == int(lap.Splits().size()), "  the gold lap has the course's sector lines");
    }
}
} // namespace

int main(int argc, char** argv) try {
    const Judge::Sample road{90}, grass{90, true}, wall{90, false, true}, smoke{90, false, false, 3}, start{20, false, false, 5};
    using W = Judge::Why;
    Check(Drive(rl::kStayOn, {{30, road}, {.034, grass}, {5, road}}).Now() == Judge::State::kRunning, "one moment over a kerb is not the grass");
    Check(Drive(rl::kStayOn, {{30, road}, {.2, grass}}).Reason() == W::kOff, "off the road ends a lap that asks for it");
    Check(Drive(rl::kNoContact, {{30, road}, {1, grass}, {9, road}}).Now() == Judge::State::kRunning, "... and not the others");
    Check(Drive(rl::kNoContact, {{30, road}, {.034, wall}}).Reason() == W::kContact, "a wall ends a lap without contact");
    Check(Drive(rl::kManual, {{30, road}, {.1, wall}, {5, road}}).Now() == Judge::State::kRunning && !Drive(rl::kManual, {{30, road}, {.1, wall}}).Clean(), "elsewhere it only costs the clean lap");
    Check(Drive(rl::kManual, {{30, road}, {5, grass}}).Reason() == W::kLost, "no short cuts on any lap");
    Check(Drive(rl::kNoSpin, {{4, start}, {30, road}}).Now() == Judge::State::kRunning, "the start may spin the wheels");
    Check(Drive(rl::kNoSpin, {{5, road}, {.3, smoke}, {5, road}, {.3, smoke}, {5, road}}).Now() == Judge::State::kRunning, "a short chirp is forgiven");
    Check(Drive(rl::kNoSpin, {{5, road}, {1, smoke}}).Reason() == W::kSpin, "a long one is not");

    auto kept = std::make_unique<career::CareerState>();
    career::CareerState& s = *kept;
    for (auto& licence : s.licences) for (auto& test : licence) career::InitLicenceTestRecord(test);
    Check(rl::MarkOf(s, 0, 0).medal == 0 && rl::Open(s, 0) && !rl::Open(s, 1) && !rl::Held(s, 0), "a new career has nothing, and only the first grade open");
    const auto tests = rl::Tests();
    Check(tests.size() == 5, "five laps so far");
    for (const rl::Test& t : tests) Check(t.times[0] < t.times[1] && t.times[1] < t.times[2] && t.splits[0] < t.times[0], std::string(t.name) + ": gold is quicker than silver and bronze");
    auto k = rl::Keep(s, tests[0], tests[0].times[1], true);
    Check(k.medal == 2 && k.better && k.quicker && !k.won && rl::MarkOf(s, 0, 0).best == tests[0].times[1] && rl::MarkOf(s, 0, 0).clean, "a silver lap is kept with its time");
    k = rl::Keep(s, tests[0], tests[0].times[2], false);
    Check(k.medal == 1 && !k.better && !k.quicker && rl::MarkOf(s, 0, 0).medal == 2 && rl::MarkOf(s, 0, 0).clean, "a slower one takes nothing away");
    k = rl::Keep(s, tests[1], 359999, false);
    Check(k.medal == 0 && rl::MarkOf(s, 0, 1).best == 359999 && s.licences[5][0].passed == 0, "a lap without a medal keeps its time; the classic tests are untouched");
    for (int i = 1; i < 5; i++) k = rl::Keep(s, tests[size_t(i)], tests[size_t(i)].times[2], false);
    Check(k.won && career::LicenceHeld(s, 5) && rl::Open(s, 1) && !career::LicenceAllGold(s, 5), "five medals earn the licence, without gold in the classic tests");
    s.licences[5][3].passed = 4;
    rl::AllGold(s);
    Check(rl::MarkOf(s, 0, 4).medal == 3 && rl::MarkOf(s, 0, 0).best == tests[0].times[1] && s.licences[5][3].passed == 4, "the cheat gives gold and leaves the times");

    if (argc > 1) {
        const auto save = [&](const char* name, const std::vector<uint32_t>& px) {
            std::vector<uint8_t> rgba(px.size() * 4);
            std::memcpy(rgba.data(), px.data(), rgba.size());
            WritePngRgba((std::filesystem::path(argv[1]) / name).string(), 1280, 720, rgba);
        };
        licence::Centre c;
        c.driver = "ADRIAN", c.number = "000 041", c.issued = "41", c.races = 37, c.wins = 14, c.money = 48200, c.grade = 0, c.medals[0] = 3, c.medals[1] = 1, c.medals[2] = 1, c.clean = 4, c.next = "B-5  B Exam", c.nextInfo = "Deep Forest, Clean + manual";
        for (int i = 0; i < 5; i++) c.rows[0].medals[i] = i % 3 + 1;
        c.rows[0].held = c.rows[0].open = c.rows[0].ready = c.rows[1].open = true, c.rows[1].classic = 4;
        save("rl-1.png", licence::Draw(c));
        licence::Tests g;
        g.money = 48200, g.selected = 3;
        for (int i = 0; i < 3; i++) g.marks[i] = {3 - i, true, 83210 + i * 5000};
        save("rl-2.png", licence::Draw(g));
        licence::Before b;
        b.test = &tests[4], b.car = "Honda Civic Type R '97", b.power = 185, b.kg = 1070, b.drive = 1, b.mark = {2, true, 92340};
        for (int i = 0; i < 60; i++) b.course.line.push_back({float(900 * std::cos(i * .10472)), float((300 + 90 * std::cos(i * .3)) * std::sin(i * .10472))});
        b.course.lapKm = 3.6;
        save("rl-3.png", licence::Draw(b));
        licence::After a;
        a.test = &tests[4], a.ms = tests[4].times[0] + 640, a.best = a.ms, a.kept = {2, true, true, false}, a.clean = a.hasNext = true, a.sectors = {28410, 33290, 38940}, a.gaps = {-120, 880, -120};
        a.comment = rl::Comment(tests[4], W::kNone, 2, true, a.gaps, 0);
        save("rl-4.png", licence::Draw(a));
        a.why = W::kContact, a.ms = 0, a.kept = {}, a.sectors.resize(1), a.gaps.resize(1), a.comment = rl::Comment(tests[4], W::kContact, 0, false, {}, 0);
        save("rl-5.png", licence::Draw(a));
        save("rl-6.png", [&] { auto px = licence::Lap(tests[3]).Board(); px.resize(1280 * 720); return px; }());
    }
    if (argc > 2) Laps(argv[2], 0);
    std::printf("%s\n", failed ? "FAILED" : "all ok");
    return failed != 0;
} catch (const std::exception& e) {
    std::printf("FAIL  %s\n", e.what());
    return 1;
}

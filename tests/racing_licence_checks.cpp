// The Racing Licence: its rules, its medals in the career, its pages; with a disc the laps themselves: [out folder] [disc] [margin].
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <memory>

#include "game/career/career_state.h"
#include "game/career/results.h"
#include "drift_driver.h"
#include "game/career/fuel_tank.h"
#include "game/sim/street_physics.h"
#include "gt2export/png_writer.h"
#include "gt2formats/car_info.h"
#include "gt2formats/gtmode_tables.h"
#include "page_canvas.h"
#include "race_common.h"
#include "racing_licence.h"

using namespace gt2;
using namespace gt2game;
namespace rl = career::racing_licence;
using rl::Judge;
namespace {
int failed = 0;
int Canvas(const char* text) { return page::Canvas::Width(page::font::kSmall, text); }
void Check(bool ok, const std::string& what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    failed += !ok;
}
Judge Drive(unsigned rules, std::initializer_list<std::pair<double, Judge::Sample>> parts) {
    Judge j(rules);
    for (const auto& [seconds, at] : parts) for (int i = 0; i < int(std::lround(seconds * 30)); i++) j.Step(at, 1 / 30.0);
    return j;
}
// The game's own driver on every lap (`only`: "IC-3" or "all"; `free`: whatever it breaks). A lap that asks for restraint gets it: `ease` is the share of the
// engine's torque, or of the revs it changes up at. The drift lap is driven by the show's driver.
void Laps(const char* disc_, const std::string& only, double ease, bool free) {
    DiscImage disc(disc_);
    GtfsVolume vol(disc);
    const auto tables = CarParamTables::Load(vol);
    for (int grade = 0; only.empty() && grade < rl::kGrades; grade++) { // the car for five golds
        const auto data = career::CareerData::Load(disc, vol);
        auto won = std::make_unique<career::CareerState>();
        for (auto& licence : won->licences) for (auto& test : licence) career::InitLicenceTestRecord(test);
        const std::string none = licence::WinPrizeCar(vol, *won, data, grade, 1);
        rl::AllGold(*won);
        const int before = int(won->garage.count);
        const std::string car = licence::WinPrizeCar(vol, *won, data, grade, 1), again = licence::WinPrizeCar(vol, *won, data, grade, 1);
        std::printf("prize %s\n", car.c_str());
        Check(none.empty() && !car.empty() && again.empty() && int(won->garage.count) == before + 1, std::string(rl::GradeOf(grade).mark) + ": one prize car, " + car);
    }
    if (only.empty()) { // the cheat, on a save that had it before: five records of each licence say the car was given
        const auto data = career::CareerData::Load(disc, vol);
        auto save = std::make_unique<career::CareerState>();
        for (auto& licence : save->licences) for (auto& test : licence) test.passed = 4;
        rl::AllGold(*save);
        const auto first = licence::MissingPrizeCars(vol, *save, data, 1), again = licence::MissingPrizeCars(vol, *save, data, 1);
        Check(first.added == 6 && first.left == 0 && save->garage.count == 6 && again.added == 0 && again.left == 0, "the cheat adds the six prize cars, and none twice");
        career::RemoveCar(save->garage, 2);
        Check(licence::MissingPrizeCars(vol, *save, data, 1).added == 1 && save->garage.count == 6, "... and the one that is missing");
        save->garage.count = int16_t(career::GaragePurchaseCapacity() - 2);
        for (int i = 0; i < save->garage.count; i++) career::GarageCarAt(save->garage, i).carId = 1;
        const auto full = licence::MissingPrizeCars(vol, *save, data, 1);
        Check(full.added == 2 && full.left == 4 && save->garage.count == career::GaragePurchaseCapacity(), "... as many as the garage takes");
    }
    const auto pedals = PedalTable(disc);
    {
        sim::RaceShellState shell; // the intro's music asked for a longer start than the gold lap was driven with
        shell.holdInitial = shell.hold = 540, shell.startTimer = 540 + 240;
        sim::SetStartHold(shell, 180);
        Check(shell.hold == 180 && shell.holdInitial == 180 && shell.startTimer == 180 + 240, "the lights turn green when the gold lap moves off");
    }
    for (const rl::GoldLap& gold : rl::GoldLaps()) { // the laps to watch: raced again from their pads they still earn the gold, to the millisecond
        const rl::Test& t = *rl::TestOf(gold.grade, gold.number);
        const std::string label = std::string(rl::GradeOf(t.grade).mark) + "-" + std::to_string(t.number + 1);
        if (!only.empty() && only != "all" && only != label) continue;
        RaceData rd;
        licence::LoadLap(disc, vol, tables, t, rd);
        rd.constants.tyreHeat = false;
        RaceOptions race;
        race.laps = 99, race.manual = (t.rules & (rl::kManual | rl::kThird)) != 0;
        rd.transmissions.assign(1, uint8_t(race.manual));
        auto sim = std::make_unique<sim::RaceSim>();
        SetupRace(*sim, rd, licence::CarsOf(t), race);
        if (t.Points()) sim->SetStreetPhysics(true);
        sim->Shell().State().hold = uint16_t(gold.hold);
        ReplayDriver driver;
        driver.pedalTable = pedals;
        driver.StartPlayback(gold.pads, rd.constants.gameMode), driver.Attach(*sim);
        licence::Lap lap(t, rd.extras.courseLength, rd.course.dirtCourse);
        std::vector<sim::PadRecord> pads(sim->CarCount());
        while (!driver.ended && lap.judge.Now() == Judge::State::kRunning) lap.Before(*sim, pads[0]), sim->Step(pads.data()), lap.After(*sim);
        Check(lap.judge.Now() == Judge::State::kDone && lap.judge.Clean() && lap.judge.Time() == gold.ms && rl::MedalFor(t, gold.ms) == 3,
              label + ": the gold lap, " + std::to_string(lap.judge.Time()) + " of " + std::to_string(gold.ms) + ", gold " + std::to_string(t.times[0]) + " " + rl::Verdict(lap.judge.Reason()));
    }
    for (const rl::Test& t : rl::Tests()) {
        const std::string label = std::string(rl::GradeOf(t.grade).mark) + "-" + std::to_string(t.number + 1);
        if (!only.empty() && only != "all" && only != label) continue;
        RaceData rd;
        licence::LoadLap(disc, vol, tables, t, rd);
        RaceOptions race;
        race.laps = 99, race.aiPlayer = !t.Points();
        auto held = std::make_unique<sim::RaceSim>();
        sim::RaceSim& sim = *held;
        SetupRace(sim, rd, licence::CarsOf(t), race);
        licence::Lap lap(t, rd.extras.courseLength, rd.course.dirtCourse);
        if (free) lap.judge = Judge(t.rules & (rl::kFuel | rl::kCool), t.amount);
        std::vector<sim::PadRecord> pads(sim.CarCount());
        auto& b = sim.CarAt(0).body;
        drift::Driver driver;
        if (t.Points()) sim.SetStreetPhysics(true), sim.SetDriven(0, true, {}, drift::LooseRear(b)), driver.Start(sim, 0);
        if (ease < 1 && t.rules & rl::kFuel) for (auto& y : b.engineTorqueYs) y = int16_t(y * ease);
        if (ease < 1 && t.rules & rl::kCool) b.upshiftRpm = int16_t(b.upshiftRpm * ease);
        double hot = 0, turned = 0, litres = 0, locked = 0;
        int off = 0, wall = 0, rival = 0, steps = 0, revs = 0, gears = 0;
        for (; steps < 30 * 400 && lap.judge.Now() == Judge::State::kRunning; steps++) {
            if (t.Points()) pads[0] = PadOfFrame(FrameOfPad(driver.Pad(sim, pedals)), pedals);
            lap.Before(sim, pads[0]);
            sim.Step(pads.data());
            if (sim.HoldFrames() > 0) { steps--; if (revs < b.engineRpm) revs = b.engineRpm; if (++gears > 3000) break; continue; }
            lap.After(sim);
            off += std::all_of(std::begin(b.wheels), std::end(b.wheels), [](const auto& w) { return w.surface >= 2; }), wall += b.contactFlags & 1, rival += (b.contactFlags & 2) != 0;
            hot = std::max(hot, lap.judge.Heat()), locked = std::max(locked, lap.judge.Locked());
            if (b.forwardSpeed > 20000) turned = std::max(turned, std::abs(sim::street::DriftAngle(b)));
            litres += career::tank::Burnt(b, false, 12.6, false, 1 / 30.0);
        }
        std::printf("%-5s %-20s %-24s %s: %d %s", label.c_str(), t.name, t.course, t.car, lap.judge.Time(), lap.judge.Now() == Judge::State::kDone ? "done" : rl::Verdict(lap.judge.Reason()));
        std::printf(" at %.1f s, lap %d, sectors", steps / 30.0, lap.LapMs());
        for (int s : lap.Splits()) std::printf(" %d", s);
        std::printf(", off %d, wall %d, cars %d, spin %.0f deg, clean %d, %.2f l, %.0f C, locked %.1f, pair %d, revs at the lights %d; gold %d\n", off, wall, rival, turned, lap.judge.Clean(), litres, hot, locked, lap.LapGap(), revs, t.times[0]);
        std::fflush(stdout);
        // The driver of the game knows nothing of the rules: a lap he loses to one of them is a lap judged, not a fault.
        Check(lap.judge.Now() == Judge::State::kDone || (!free && lap.judge.Now() == Judge::State::kOver), "  the lap is finished, or ended by a rule");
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
    Check(Drive(rl::kNoSpin, {{5, road}, {1.5, smoke}, {5, road}, {1.5, smoke}, {5, road}}).Now() == Judge::State::kRunning, "the tyres stand some wheelspin");
    Check(Drive(rl::kNoSpin, {{5, road}, {2.5, smoke}, {30, road}, {2.5, smoke}}).Reason() == W::kSpin, "what is gone does not grow back");

    auto kept = std::make_unique<career::CareerState>();
    career::CareerState& s = *kept;
    for (auto& licence : s.licences) for (auto& test : licence) career::InitLicenceTestRecord(test);
    Check(rl::MarkOf(s, 0, 0).medal == 0 && rl::Open(s, 0) && !rl::Open(s, 1) && !rl::Held(s, 0), "a new career has nothing, and only the first grade open");
    const auto tests = rl::Tests();
    Check(tests.size() == 30, "thirty laps");
    for (int i = 0; i < 5; i++) Check(rl::GoldLapOf(tests[size_t(i)]) != nullptr, std::string(tests[size_t(i)].name) + ": a gold lap to watch");
    for (const rl::Test& t : tests) {
        const int way = t.Points() ? -1 : 1;
        Check(way * t.times[0] < way * t.times[1] && way * t.times[1] < way * t.times[2] && t.splits[0] < t.times[0] && t.splits[0] <= std::max(t.splits[1], t.splits[0]), std::string(t.name) + ": gold is better than silver and bronze");
        Check(Canvas(t.what) <= 574, std::string(t.name) + ": the rule fits its line");
    }
    auto k = rl::Keep(s, tests[0], tests[0].times[1], true);
    Check(k.medal == 2 && k.better && k.quicker && !k.won && rl::MarkOf(s, 0, 0).best == tests[0].times[1] && rl::MarkOf(s, 0, 0).clean, "a silver lap is kept with its time");
    k = rl::Keep(s, tests[0], tests[0].times[2], false);
    Check(k.medal == 1 && !k.better && !k.quicker && rl::MarkOf(s, 0, 0).medal == 2 && rl::MarkOf(s, 0, 0).clean, "a slower one takes nothing away");
    k = rl::Keep(s, tests[1], 359999, false);
    Check(k.medal == 0 && rl::MarkOf(s, 0, 1).best == 359999 && s.licences[5][0].passed == 0, "a lap without a medal keeps its time; the original's tests are untouched");
    for (int i = 1; i < 5; i++) k = rl::Keep(s, tests[size_t(i)], tests[size_t(i)].times[2], false);
    Check(k.won && career::LicenceHeld(s, 5) && rl::Open(s, 1) && !career::LicenceAllGold(s, 5), "five medals earn the licence and open the next grade");
    Check(!rl::PrizeDue(s, 0), "no prize car for five bronzes");
    for (int i = 0; i < 5; i++) Check(!rl::PrizeDue(s, 0), "no prize car before the fifth gold"), k = rl::Keep(s, tests[size_t(i)], tests[size_t(i)].times[0], false);
    Check(rl::PrizeDue(s, 0) && !k.won, "five golds: the prize car");
    rl::PrizeGiven(s, 0);
    Check(!rl::PrizeDue(s, 0) && rl::Held(s, 0) && rl::MarkOf(s, 0, 4).medal == 3, "... once");
    for (auto& test : s.licences[4]) test.passed = 2;
    Check(rl::Held(s, 1) && rl::Open(s, 2) && !rl::Held(s, 2), "a licence of the original's tests still counts");
    for (auto& test : s.licences[3]) test.passed = 4;
    for (int i = 10; i < 15; i++) k = rl::Keep(s, tests[size_t(i)], tests[size_t(i)].times[0], false);
    Check(!k.won && !rl::PrizeDue(s, 2), "nor is a prize car of theirs given again");
    s.licences[2][0].passed = 1;
    for (int i = 15; i < 20; i++) k = rl::Keep(s, tests[size_t(i)], tests[size_t(i)].times[2], false);
    Check(k.won && rl::Open(s, 4), "a licence begun in the original's tests is earned in the new ones alone");
    s.licences[5][3].passed = 4;
    rl::AllGold(s);
    Check(rl::MarkOf(s, 0, 4).medal == 3 && rl::MarkOf(s, 0, 0).best == tests[0].times[0] && s.licences[5][3].passed == 4, "the cheat gives gold and leaves the times");

    if (argc > 1) {
        const auto save = [&](const char* name, const std::vector<uint32_t>& px) {
            std::vector<uint8_t> rgba(px.size() * 4);
            std::memcpy(rgba.data(), px.data(), rgba.size());
            WritePngRgba((std::filesystem::path(argv[1]) / name).string(), 1280, 720, rgba);
        };
        licence::Centre c;
        c.driver = "PLAYER", c.number = "000 041", c.issued = "41", c.races = 37, c.wins = 14, c.money = 48200, c.grade = 0, c.medals[0] = 3, c.medals[1] = 1, c.medals[2] = 1, c.clean = 4, c.next = "B-5  B Exam", c.nextInfo = "Deep Forest, Clean + manual";
        for (int i = 0; i < 5; i++) c.rows[0].medals[i] = i % 3 + 1;
        c.rows[0].held = c.rows[0].open = c.rows[0].ready = c.rows[1].open = true;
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
        for (int i = 0; i < 50; i++) { // the tyres of B-4, half gone
            static licence::Lap spun(tests[3]);
            spun.judge.Step({90, false, false, 3}, 1 / 30.0);
            if (i == 49) save("rl-7.png", [&] { auto px = spun.Board(); px.resize(1280 * 720); return px; }());
        }
        save("rl-6.png", [&] { auto px = licence::Lap(tests[3]).Board(); px.resize(1280 * 720); return px; }());
    }
    if (argc > 2) Laps(argv[2], argc > 3 ? argv[3] : "", argc > 4 ? std::atof(argv[4]) : 1, argc > 5);
    std::printf("%s\n", failed ? "FAILED" : "all ok");
    return failed != 0;
} catch (const std::exception& e) {
    std::printf("FAIL  %s\n", e.what());
    return 1;
}

// The quarter-mile test: <disc.raw2352> [out folder]. The run drives itself, always the same way, and its times go into the car's history.
#include <cmath>
#include <cstdio>
#include <filesystem>

#include "game/career/car_history.h"
#include "game/career/career_state.h"
#include "game/career/championship.h"
#include "game/career/events.h"
#include "gt2export/png_writer.h"
#include "gt2formats/car_info.h"
#include "gt2formats/car_params.h"
#include "gt2formats/gtmode_tables.h"
#include "gt2vfs/disc_image.h"
#include "gt2vfs/gtfs.h"
#include "quarter_mile.h"
#include "race_common.h"

using namespace gt2;
using namespace gt2game;
namespace {
int failed = 0;
void Check(bool ok, const std::string& what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    failed += !ok;
}
} // namespace

int main(int argc, char** argv) try {
    if (argc < 2) return std::printf("usage: gt2quartermilechecks <disc> [out folder]\n"), 2;
    DiscImage disc(argv[1]);
    GtfsVolume vol(disc);
    const auto tables = CarParamTables::Load(vol);
    const auto cars = career::CareerData::Load(disc, vol);
    const RaceEvent event = cars.race.EventAt(size_t(cars.race.FindEvent(kQuarterMileEvent)));
    std::array<uint8_t, kLicenseSettingsSize> settings{};
    std::copy(event.settings.begin(), event.settings.end(), settings.begin());
    sim::ShellState shell;
    shell.modeFlag5D = 0, shell.modeFlag60 = 1, shell.modeFlag65 = 1, shell.gameMode = 7;
    DataOptions options;
    options.shell = &shell, options.eventSettings = &settings;
    RaceData track;
    LoadRaceTrack(disc, vol, event.course, options, track);
    const auto pedals = PedalTable(disc);
    RaceOptions race;
    race.laps = 1;

    quarter::Run viper;
    const auto run = [&](const char* id, uint8_t manual) {
        RaceData d = track;
        AddCarRecord(vol, tables, PackCarId(id), CatalogueCarConfig(tables, PackCarId(id)).value(), 0, d);
        d.gridSlots = {0}, d.entryKinds = {3}, d.transmissions = {manual};
        d.shell.mark = quarter::FinishMark(d, race);
        const auto best = quarter::Best(d, race, pedals);
        const auto again = quarter::Drive(d, race, pedals, best.plan);
        Check(best.finished && again.ms == best.ms, std::string(id) + ": the best plan drives the same " + quarter::Seconds(best.Time()) + " again");
        Check(best.drift < .5, "  and keeps its lane");
        Check(quarter::Drive(d, race, pedals, {}).Time() >= best.Time(), "  no slower than an ordinary start");
        bool rising = true;
        for (size_t i = 1; i < best.ms.size(); i++) rising &= best.ms[i] > best.ms[i - 1] && best.kmh[i] > best.kmh[i - 1];
        Check(rising, "  its times and speeds rise from mark to mark");
        { // the race itself ends at the same moment
            sim::RaceSim sim;
            RaceOptions o = race;
            o.countdown = true, o.manual = manual;
            SetupRace(sim, d, 1, o);
            ReplayDriver driver;
            driver.pedalTable = pedals;
            driver.StartRecording(d.constants.gameMode);
            driver.Attach(sim);
            sim.Shell().State().hold = 300; // as long as the lights take
            quarter::Pilot pilot(best.plan);
            for (int step = 0; step < 3000 && sim.CarAt(0).body.finishFlag == 0; step++) {
                driver.pad = pilot.Pad(sim);
                sim::PadRecord none{};
                sim.Step(&none);
                pilot.After(sim);
            }
            const int shown = sim.Shell().State().results[0].finishTime;
            Check(std::abs(shown - best.Time()) <= 2, "  the race's own clock stops at " + quarter::Seconds(shown));
            sim.SetPadSource(nullptr, nullptr);
        }
        return best;
    };
    viper = run("dvpgn", 1);
    Check(std::abs(viper.Time() - 12200) < 600, "Viper GTS: near its published 12.2 s");
    const auto s2000 = run("h2s2n", 1), small = run("ii50n", 1), automatic = run("dvpgn", 0);
    Check(s2000.Time() > 13800 && s2000.Time() < 15100, "Honda S2000: within its published 13.84 to 15.1 s");
    Check(small.Time() > s2000.Time(), "a Fiat 500 is slower");
    Check(automatic.finished && automatic.shifts.empty() && automatic.Time() >= viper.Time() - 100, "an automatic changes gear by itself");

    // The duel: two cars side by side, the lights, the reaction and the false start.
    quarter::DuelSlip shown;
    std::vector<std::pair<const char*, std::vector<uint32_t>>> trees;
    {
        const auto alone = [&](const char* id) {
            RaceData d = track;
            AddCarRecord(vol, tables, PackCarId(id), CatalogueCarConfig(tables, PackCarId(id)).value(), 0, d);
            d.gridSlots = {0}, d.entryKinds = {3}, d.transmissions = {1};
            d.shell.mark = quarter::FinishMark(d, race);
            return d;
        };
        const RaceData mine = alone("h2s2n"), theirs = alone("dvpgn");
        const quarter::Run quick = quarter::Quick(theirs, race, pedals), own = quarter::Best(mine, race, pedals);
        Check(quick.finished && quick.Time() >= viper.Time() && quick.Time() < viper.Time() + 600, "a rival's plan is found quickly: " + quarter::Seconds(quick.Time()));
        RaceData d = mine;
        AddCarRecord(vol, tables, PackCarId("dvpgn"), CatalogueCarConfig(tables, PackCarId("dvpgn")).value(), 0, d);
        d.lanes = 5, d.gridSlots = {0, 1}, d.entryKinds = {3, 4}, d.transmissions = {1, 1};
        RaceOptions o = race;
        o.countdown = true, o.manual = true;
        quarter::Duel duel(quick.plan, 6, 12345, pedals);
        sim::RaceSim sim;
        double side = 0;
        int waited = 0;
        // Lets go of the brake `reaction` steps after the green light, or (negative) before it would come.
        const auto race2 = [&](int reaction, int stage) {
            duel.Reset();
            SetupRace(sim, d, 2, o);
            const auto a = sim.Pose(0).worldPosition, b = sim.Pose(1).worldPosition;
            side = std::hypot(double(a[0] - b[0]), double(a[2] - b[2])) / 65536;
            quarter::Pilot driver(own.plan);
            waited = 0;
            int ambers = 0;
            for (int step = 0; step < 3000 && !duel.Settled(); step++) {
                using Light = quarter::Duel::Light;
                sim::PadRecord pads[2]{};
                ambers += duel.Lights() >= Light::kAmber1 && duel.Lights() < Light::kGreen;
                const bool gone = reaction < 0 ? ambers >= 50 : duel.SinceGreen() >= reaction;
                driver.Hold(!gone && !duel.Away(0));
                LogicalPad pad = driver.Pad(sim);
                pad.analog &= ~8, pad.buttons &= ~kPadBrake;
                if (!gone && step >= stage) pad.buttons |= kPadBrake;
                pads[1] = duel.Before(sim, pad);
                pads[0] = PadOfFrame(FrameOfPad(pad), pedals);
                if (argc > 2) {
                    const int state = int(duel.Lights()) * 4 + duel.Red() * 2 + duel.Away(0);
                    static int last = -1;
                    static const char* names[] = {"tree-stage.png", "tree-ready.png", "tree-amber1.png", "tree-amber2.png", "tree-amber3.png", "tree-green.png"};
                    if (state != last && (duel.Red() || duel.Away(0) || trees.size() < 6)) trees.emplace_back(duel.Red() ? "tree-red.png" : duel.Away(0) ? "tree-away.png" : names[int(duel.Lights())], quarter::DrawTree(duel));
                    last = state;
                }
                waited += !duel.Away(0);
                sim.Step(pads);
                driver.After(sim), duel.After(sim);
            }
            quarter::DuelSlip slip;
            slip.cars[0] = "Honda S2000", slip.cars[1] = "Dodge Viper GTS";
            slip.power[0] = 247, slip.power[1] = 443, slip.kg[0] = 1240, slip.kg[1] = 1535;
            for (int i = 0; i < 2; i++) slip.runs[i] = duel.Result(i), slip.reaction[i] = duel.Reaction(i);
            slip.red = duel.Red();
            return slip;
        };
        const auto at0 = race2(1, 0), at9 = race2(10, 0), late = race2(1, 60);
        Check(std::abs(side - 5) < .3, "the cars stand side by side");
        Check(at0.reaction[0] == 33, "a perfect start is seen: " + quarter::Seconds(at0.reaction[0]));
        Check(at9.reaction[0] - at0.reaction[0] == 300, "nine steps later is 0.300 s later");
        Check(std::abs(at0.runs[0].Time() - own.Time()) < 60, "the car runs what it runs alone: " + quarter::Seconds(at0.runs[0].Time()) + ", alone " + quarter::Seconds(own.Time()));
        Check(std::abs(at9.runs[0].Time() - at0.runs[0].Time()) < 60, "waiting does not change the run itself: " + quarter::Seconds(at9.runs[0].Time()));
        Check(at0.reaction[1] == 200 && std::abs(at0.runs[1].Time() - quick.Time()) < 60, "the rival reacts in 0.200 s and drives its plan: " + quarter::Seconds(at0.runs[1].Time()));
        Check(!at0.red && !at0.Won() && at0.runs[0].drift < 1 && at0.runs[1].drift < 1, "the Viper wins and both keep their lanes");
        Check(late.runs[0].finished && !late.red && waited > 60 + 15 + 30 + 90, "the lights wait for the brake");
        const auto early = race2(-1, 0);
        Check(early.red && !early.Won() && early.reaction[0] < 0 && early.runs[0].finished && early.runs[1].finished, "leaving before the green light is lost: " + quarter::Seconds(early.reaction[0]));
        Check(std::abs(early.runs[0].Time() - own.Time()) < 60 && std::abs(early.runs[1].Time() - quick.Time()) < 60 && early.reaction[1] == 200, "  both still run their quarter mile");
        shown = at9;
        std::vector<quarter::Rival> list{{"Nobody, a time test", "", 0, 0, 0}};
        for (int i = 0; i < 14; i++) list.push_back({i % 2 ? "Honda S2000" : "BMW 330Ci Clubsport Coupe with a rather long name", i < 5 ? "Very hard" : "Your garage", 240 + i, 1240 + i, 14124 + 100 * i});
        const quarter::Field field{"Honda S2000", 14124, list, "level 7, quarter mile 20%, this car 31%"};
        for (int at : {0, 3, 14}) Check(quarter::DrawRivals(field, {at}).size() == 1280 * 720, "the rivals are drawn at line " + std::to_string(at));
        if (argc > 2) {
            const auto write = [&](const std::string& name, const std::vector<uint32_t>& px, int w, int h) {
                std::vector<uint8_t> bytes(px.size() * 4);
                std::memcpy(bytes.data(), px.data(), bytes.size());
                WritePngRgba((std::filesystem::path(argv[2]) / name).string(), w, h, bytes);
            };
            write("rivals-test.png", quarter::DrawRivals(field, {0}), 1280, 720), write("rivals.png", quarter::DrawRivals(field, {9}), 1280, 720), write("rivals-bspec.png", quarter::DrawRivals(field, {0, quarter::Who::kDriver}), 1280, 720);
            write("duel-lost.png", quarter::DrawDuelSlip(shown), 1280, 720), write("duel-red.png", quarter::DrawDuelSlip(early), 1280, 720);
            std::swap(shown.runs[0], shown.runs[1]), std::swap(shown.cars[0], shown.cars[1]), shown.won = 1;
            write("duel-won.png", quarter::DrawDuelSlip(shown), 1280, 720);
            for (const auto& [name, px] : trees) write(name, px, quarter::kTreeW, quarter::kTreeH);
        }
    }

    // The time test under the same lights: the perfect run, the B-Spec driver, and the player.
    {
        RaceData d = track;
        AddCarRecord(vol, tables, PackCarId("dvpgn"), CatalogueCarConfig(tables, PackCarId("dvpgn")).value(), 0, d);
        d.gridSlots = {0}, d.entryKinds = {3}, d.transmissions = {1};
        d.shell.mark = quarter::FinishMark(d, race);
        RaceOptions o = race;
        o.countdown = true, o.manual = true;
        sim::RaceSim sim;
        int lights = 0;
        const auto drive = [&](quarter::Duel& duel) {
            duel.Reset();
            SetupRace(sim, d, 1, o);
            lights = 0;
            for (int step = 0; step < 4000 && !duel.Settled(); step++) {
                lights += duel.Lights() >= quarter::Duel::Light::kAmber1 && duel.Lights() < quarter::Duel::Light::kGreen;
                LogicalPad pad;
                duel.Before(sim, pad);
                const sim::PadRecord record = PadOfFrame(FrameOfPad(pad), pedals);
                sim.Step(&record);
                duel.After(sim);
            }
            return duel.Result(0);
        };
        quarter::Duel duel(pedals, 99);
        duel.Drive(quarter::Who::kPerfect, {viper.plan, 0});
        const quarter::Run a = drive(duel), b = drive(duel);
        Check(a.finished && a.ms == b.ms && a.ms == viper.ms, "the perfect run under the lights: " + quarter::Seconds(a.Time()) + ", and the same again");
        Check(lights == 3 * quarter::Duel::kSteps, "  three seconds from the first light to the green one");
        Check(duel.Reaction(0) == 0 && !duel.Red(), "  it leaves with the green light");
        double was = 1e9;
        for (double skill : {0., .5, 1.}) {
            double sum = 0, wait = 0, worst = 0;
            for (uint32_t i = 0; i < 12; i++) {
                duel.Drive(quarter::Who::kDriver, quarter::DriveLike(viper.plan, skill, i * 7919 + 5));
                const quarter::Run r = drive(duel);
                failed += !r.finished || duel.Red() || r.shifts.empty();
                sum += r.Time() / 12., wait += duel.Reaction(0) / 12., worst = std::max<double>(worst, r.Time());
            }
            char text[160];
            std::snprintf(text, sizeof text, "the B-Spec driver at skill %.1f: %.3f s on average, %.3f s at worst, reaction %.3f s", skill, sum / 1000, worst / 1000, wait / 1000);
            Check(sum < was && sum >= a.Time() - 40 && sum < a.Time() * 1.15 && wait > 150 && wait < 600, text);
            was = sum;
        }
        duel.Drive(quarter::Who::kYou);
        duel.Reset();
        Check(duel.Lights() == quarter::Duel::Light::kStage, "the player's lights wait for the player");
        for (quarter::Who who : {quarter::Who::kPerfect, quarter::Who::kYou, quarter::Who::kDriver}) Check(quarter::WhoOf(quarter::NoteOf(who)) == who, "the history knows who drove");
        if (argc > 2) {
            const auto px = quarter::DrawTree(duel);
            std::vector<uint8_t> bytes(px.size() * 4);
            std::memcpy(bytes.data(), px.data(), bytes.size());
            WritePngRgba((std::filesystem::path(argv[2]) / "tree-alone.png").string(), quarter::kTreeW, quarter::kTreeH, bytes);
        }
    }

    // The history: kept in the file, the quickest is the best.
    const auto store = std::filesystem::temp_directory_path() / "quarter-mile-checks.txt";
    std::filesystem::remove(store);
    career::history::SetStore(store);
    career::GarageCar car{};
    car.carId = PackCarId("dvpgn");
    Check(!career::history::BestQuarter(car), "a car that never ran has no time");
    const auto add = [&](int ms, uint32_t day, const char* who = "") {
        career::history::Entry e;
        e.kind = career::history::Entry::kQuarter, e.value = ms, e.day = day, e.position = 1896, e.laps = 4450, e.power = 450, e.text = who;
        career::history::Add(car, e);
    };
    add(12900, 3), add(12447, 5), add(12600, 9);
    career::history::SetStore(store);
    const auto best = career::history::BestQuarter(car);
    Check(best && best->value == 12447 && best->position == 1896 && best->day == 5, "the best time is read back from the file");
    // The leader board: every car's runs, the quickest first, the same run of a car once.
    add(12447, 11);
    career::GarageCar other{};
    other.carId = PackCarId("h2s2n");
    std::swap(car, other);
    add(12500, 6), add(0, 7);
    std::swap(car, other);
    const auto all = career::history::Quarters();
    Check(all.size() == 4 && all[0].entry.value == 12447 && all[0].entry.day == 5 && all[1].entry.value == 12500 && all[1].carId == PackCarId("h2s2n") &&
          all[3].entry.value == 12900, "the leader board holds the runs of both cars in order");
    add(12900, 12, "You"), add(12800, 13, "You"), add(12850, 14, "You"), add(12800, 15, "B-Spec");
    career::history::SetStore(store);
    const auto driven = career::history::Quarters();
    Check(driven.size() == 6 && driven[3].entry.text == "You" && driven[3].entry.value == 12800 && driven[4].entry.text == "B-Spec", "  and the best of everyone who drove");
    std::filesystem::remove(store);

    if (argc > 2) {
        quarter::Slip slip{"Dodge Viper GTS", viper, quarter::Who::kPerfect, 0, 443, 1535, {{12900, 181.2, 3, 443}, {12430, 189.9, 5, 443}, {12600, 188.1, 9, 443}}, {}};
        const auto draw = [&](const char* name) {
            const auto px = quarter::DrawSlip(slip);
            std::vector<uint8_t> bytes(px.size() * 4);
            std::memcpy(bytes.data(), px.data(), bytes.size());
            WritePngRgba((std::filesystem::path(argv[2]) / name).string(), 1280, 720, bytes);
        };
        draw("quarter-again.png");
        slip.before.erase(slip.before.begin() + 1);
        slip.trouble = {"The coils lose sparks. Stronger ones are in the Tuning Shop, under Engine."};
        draw("quarter-best.png");
        for (int i = 0; i < int(quarter::kBoard); i++)
            slip.board.push_back({i % 3 ? "BMW 330Ci Clubsport Coupe with a long name" : "Dodge Viper GTS", 12447 + 97 * i, 190.4 - i, i % 7 ? 5000 + 90 * i : -1, uint32_t(i), 1443 - i, quarter::Who(i % 3)});
        slip.place = 57;
        const auto page = [&](const char* name, int first) {
            const auto px = quarter::DrawBoard(slip, first);
            Check(px.size() == 1280 * 720, std::string("the board is drawn from line ") + std::to_string(first + 1));
            std::vector<uint8_t> bytes(px.size() * 4);
            std::memcpy(bytes.data(), px.data(), bytes.size());
            WritePngRgba((std::filesystem::path(argv[2]) / name).string(), 1280, 720, bytes);
        };
        page("board-top.png", 0), page("board-mine.png", 52), page("board-end.png", int(quarter::kBoard) - quarter::kBoardRows);
        draw("quarter-place.png");
        slip.who = quarter::Who::kDriver, slip.reaction = 333, slip.before[0].who = slip.who;
        draw("quarter-bspec.png");
        slip.who = quarter::Who::kYou, slip.reaction = -210;
        draw("quarter-red.png");
        slip.board.resize(1), slip.place = 0;
        page("board-one.png", 0);
    }
    std::printf("%s\n", failed ? "FAILED" : "all quarter mile checks passed");
    return failed != 0;
} catch (const std::exception& e) {
    std::printf("FAIL  %s\n", e.what());
    return 1;
}

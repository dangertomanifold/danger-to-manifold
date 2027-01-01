#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <exception>
#include <functional>
#include <memory>
#include <optional>
#include <utility>

#include "career_race.h"
#include "game/career/career_state.h"
#include "game/career/events.h"
#include "game/career/garage.h"
#include "game/career/results.h"
#include "game/shell/title_options.h"
#include "game_window.h"
#include "gt2formats/car_info.h"
#include "gt2formats/gtmode_tables.h"
#include "licence_show.h"
#include "loading.h"
#include "menu_shortcuts.h"
#include "page_window.h"
#include "panel.h"
#include "platform/os/keys.h"
#include "race_view.h"
#include "racing_licence.h"

namespace gt2game {
using namespace gt2;
namespace rl = career::racing_licence;
namespace {
enum class Asked { kBack, kAccept };
// A page of ours until A or X; `move`: the keys' way (x, y), false = nothing changed; `over`: what moves above the page, true = draw the page again.
Asked Show(GameWindow& window, const char* title, const std::function<std::vector<uint32_t>()>& draw, const std::function<bool(int, int)>& move, const std::function<bool(std::vector<gt2view::DrawItem>&)>& over = {}) {
    namespace ps = input::ps1;
    const PageWindow restore(window);
    auto& renderer = window.Renderer();
    std::fill_n(renderer.clearColor, 3, 0.f);
    window.SetTitle(title);
    bool dirty = true;
    while (window.BeginFrame()) {
        const auto press = [&](int key, uint16_t button) { return window.Pressed(key) || window.PadPressed(button); };
        const int x = int(press(keys::kRight, ps::kRight)) - int(press(keys::kLeft, ps::kLeft)), y = int(press(keys::kDown, ps::kDown)) - int(press(keys::kUp, ps::kUp));
        if ((x || y) && move(x, y)) dirty = true;
        const bool accept = press(keys::kReturn, ps::kCross), back = LeavePressed(window);
        if (std::exchange(dirty, false)) {
            const auto pixels = draw();
            renderer.UploadExternalTexture(gt2view::MovieView::kTexelBase, uint32_t(pixels.size()), pixels.data());
        }
        auto items = PageItems(renderer);
        if (over && over(items)) dirty = true;
        window.EndFrame(items, {}, std::chrono::nanoseconds(16'683'333));
        if (back) return Asked::kBack;
        if (accept) return Asked::kAccept;
    }
    return Asked::kBack;
}
int Around(int at, int by, int count) { return (at + by + count) % count; }

struct Place { int grade = 0, number = 0; };
Place NextOf(const career::CareerState& s) { // the first lap without a medal, else the first one that is not gold
    for (int least : {1, 3})
        for (const rl::Test& t : rl::Tests())
            if (rl::Open(s, t.grade) && rl::MarkOf(s, t.grade, t.number).medal < least) return {t.grade, t.number};
    return {-1, 0};
}

licence::Centre CentreOf(const career::CareerState& s, int selected) {
    licence::Centre c;
    c.driver = career::EnteredName(s);
    while (!c.driver.empty() && c.driver.back() == ' ') c.driver.pop_back();
    if (c.driver.empty()) c.driver = "DRIVER";
    for (char& ch : c.driver) ch = char(std::toupper(uint8_t(ch)));
    c.races = s.record.races, c.wins = s.record.wins, c.money = s.garage.money, c.selected = selected;
    c.issued = std::to_string(s.record.days);
    uint32_t number = 2166136261u; // of the name: the same driver keeps it
    for (const char ch : c.driver) number = (number ^ uint8_t(ch)) * 16777619u;
    char text[16];
    std::snprintf(text, sizeof text, "%03u %03u", number / 1000 % 1000, number % 1000);
    c.number = text;
    for (int g = 0; g < rl::kGrades; g++) {
        auto& row = c.rows[g];
        row.held = rl::Held(s, g), row.open = rl::Open(s, g), row.ready = rl::TestOf(g, 0) != nullptr;
        if (row.held) c.grade = g;
        for (int t = 0; t < rl::kTests; t++) {
            const rl::Mark m = rl::MarkOf(s, g, t);
            row.medals[t] = m.medal, c.clean += m.clean;
            if (m.medal) c.medals[3 - m.medal]++;
        }
    }
    if (const Place next = NextOf(s); next.grade >= 0) {
        const rl::Test& t = *rl::TestOf(next.grade, next.number);
        c.next = std::string(rl::GradeOf(t.grade).mark) + "-" + std::to_string(t.number + 1) + "  " + t.name, c.nextInfo = std::string(t.course) + ", " + t.chip;
    } else c.next = "All gold", c.nextInfo = "All thirty laps. Nothing left to prove.";
    return c;
}

// The gold lap, raced again from its pads in front of the replay's cameras. False: the window was closed.
bool WatchGold(const DiscImage& disc, const GtfsVolume& vol, MenuRaceContext& ctx, const rl::Test& t, const rl::GoldLap& gold, const std::string& car, RaceData rd) {
    RaceOptions race = ctx.race;
    race.laps = 99, race.countdown = true, race.aiPlayer = false, race.manual = (t.rules & (rl::kManual | rl::kThird)) != 0;
    rd.transmissions.assign(1, uint8_t(race.manual));
    licence::Lap lap(t, rd.extras.courseLength, rd.course.dirtCourse);
    SessionReplay pads{{gold.pads.begin(), gold.pads.end()}, {{0, lap.Street() ? sim::SimulationMode::Street : sim::SimulationMode::Gt2}}};
    RaceViewConfig view = ctx.view;
    view.hudMode = 2, view.replayEndLeaves = true, view.replayOut.clear(), view.replay = nullptr, view.driveReplay = nullptr;
    view.bspec.reset(), view.pitCar = nullptr, view.fuel.reset(), view.contest = nullptr, view.duel = nullptr;
    view.sessionReplay = &pads, view.sessionHold = gold.hold, view.sessionName = car, view.licenceLap = &lap;
    ShowLoading(*ctx.window, std::string(t.name) + ", " + t.course);
    const RaceViewResult r = RunRaceView(*ctx.window, ctx.panels, disc, vol, rd, licence::CarsOf(t), race, view, nullptr);
    std::printf("racing licence: the gold lap of %s-%d, %s, %d ms of %d\n", rl::GradeOf(t.grade).mark, t.number + 1, lap.judge.Now() == rl::Judge::State::kDone ? "finished" : "left", lap.judge.Time(), gold.ms);
    return r.exit != RaceExit::kClosed && !ctx.window->Closed();
}

enum class Then { kBack, kNext };
Then RunTest(const DiscImage& disc, const GtfsVolume& vol, career::CareerState& s, const career::CareerData& data, MenuRaceContext& ctx, const rl::Test& t) {
    GameWindow& window = *ctx.window;
    RaceData rd;
    licence::LoadLap(disc, vol, data.tables, t, rd); // a blink: the list stays in sight, a card would only flash

    licence::Before page;
    page.test = &t, page.manual = s.garage.byte401A != 0;
    SetCourse(page.course, rd.track);
    const CarInfoRecord* info = data.cars.Find(PackCarId(t.car));
    page.car = info ? info->Shown() : t.kind, page.drive = rd.params[0].driveType;
    {
        std::vector<uint8_t> figures(0x200, 0);
        sim::CarParams record = rd.params[0];
        page.power = int16_t(career::CarPowerFigures(record, figures.data()));
        int16_t weight;
        std::memcpy(&weight, reinterpret_cast<const uint8_t*>(&record) + 0x5A, 2);
        page.kg = weight;
    }
    const bool forced = (t.rules & (rl::kManual | rl::kThird)) != 0;
    int tries = 0;
    bool at_once = false; // once more from the page after a won licence
    while (!window.Closed()) {
        page.mark = rl::MarkOf(s, t.grade, t.number);
        const Asked asked = std::exchange(at_once, false) ? Asked::kAccept : Show(window, "Racing Licence", [&] { return licence::Draw(page); }, [&](int x, int) { return x ? page.selected = Around(page.selected, x, page.Buttons()), true : false; });
        if (asked == Asked::kBack || page.selected == page.Buttons() - 1) return Then::kBack;
        if (page.selected == 1) {
            if (!forced) page.manual = !page.manual, s.garage.byte401A = page.manual;
            continue;
        }
        if (page.selected == 2) {
            if (!WatchGold(disc, vol, ctx, t, *rl::GoldLapOf(t), page.car, rd)) return Then::kBack;
            page.selected = 0; // now yours
            continue;
        }
        RaceOptions race = ctx.race;
        race.laps = 99, race.countdown = true, race.manual = forced || page.manual;
        rd.transmissions.assign(1, uint8_t(race.manual));
        const size_t cars = licence::CarsOf(t);
        RaceViewConfig view = ctx.view;
        view.hudMode = 2;
        view.bspec.reset(), view.pitCar = nullptr, view.fuel.reset(), view.contest = nullptr, view.duel = nullptr;
        licence::Lap lap(t, rd.extras.courseLength, rd.course.dirtCourse);
        view.licenceLap = &lap;
        Then then = Then::kBack;
        std::optional<licence::After> won;
        const auto ask = [&](licence::After& after) { // the page after a lap; true: once more
            const double volume = shell::OptionValue(s, shell::kSfxVolume) / 255.0;
            std::optional<licence::MedalDrop> drop;
            std::optional<licence::Pieces> pieces;
            std::optional<licence::Player> sound;
            if (after.kept.medal) {
                drop.emplace(after.kept.medal), after.falling = true;
                pieces.emplace(window.Renderer(), drop->sprites), sound.emplace(drop->Sound(), volume);
            }
            const auto start = std::chrono::steady_clock::now();
            const auto fall = [&](std::vector<gt2view::DrawItem>& items) {
                const double at = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
                if (!drop || !after.falling) return false;
                pieces->Append(items, drop->At(at));
                return at >= licence::MedalDrop::kEnd - .1 && !(after.falling = false);
            };
            const Asked what = Show(window, "Racing Licence", [&] { return licence::Draw(after); }, [&](int x, int) {
                if (!x) return false;
                after.selected = Around(after.selected, x, 3);
                if (after.selected == 1 && !after.hasNext) after.selected = Around(after.selected, x, 3);
                return true;
            }, fall);
            if (what == Asked::kBack || after.selected == 2) return false;
            if (after.selected == 1) return then = Then::kNext, false;
            return true;
        };
        view.licenceAgain = [&] {
            licence::After after;
            after.test = &t, after.why = lap.judge.Reason(), after.ms = lap.judge.Time(), after.lapMs = lap.LapMs(), after.clean = lap.judge.Clean(), after.hasNext = rl::TestOf(t.grade, t.number + 1) != nullptr;
            if (after.why == rl::Judge::Why::kNone) after.kept = rl::Keep(s, t, after.ms, after.clean), after.prize = licence::WinPrizeCar(vol, s, data, t.grade, ctx.seed);
            after.best = rl::MarkOf(s, t.grade, t.number).best;
            licence::SetSectors(after, lap.Splits());
            after.comment = rl::Comment(t, after.why, after.kept.medal, after.clean, after.gaps, tries++);
            std::printf("racing licence: %s-%d %s, %s, %d ms, medal %d%s, sectors", rl::GradeOf(t.grade).mark, t.number + 1, t.name, after.why == rl::Judge::Why::kNone ? "finished" : rl::Verdict(after.why), after.ms,
                        after.kept.medal, after.clean ? ", clean" : "");
            for (int part : lap.Splits()) std::printf(" %d", part);
            std::printf("\n");
            if (after.kept.won) return won = after, false; // the licence is celebrated first, without the race around it
            if (!ask(after)) return false;
            lap = licence::Lap(t, rd.extras.courseLength, rd.course.dirtCourse);
            return true;
        };
        RaceFlow flow;
        flow.title = "Racing Licence";
        flow.pauseExitEnds = true, flow.raceEndMode = 4, flow.callerHandlesResults = flow.startAtOnce = true;
        flow.carNames = {info && !info->rawName.empty() ? info->ShownRaw() : std::string(t.car)};
        for (size_t i = 1; i < cars; i++) {
            const CarInfoRecord* rival = data.cars.Find(PackCarId(rl::kRivalCars[i - 1]));
            flow.carNames.push_back(rival ? rival->ShownRaw() : std::string(rl::kRivalCars[i - 1]));
        }
        ShowLoading(window, std::string(t.name) + ", " + t.course);
        const RaceViewResult r = RunRaceView(window, ctx.panels, disc, vol, rd, cars, race, view, &flow);
        if (r.exit == RaceExit::kClosed || window.Closed()) return Then::kBack;
        if (won) {
            licence::PlayWon(window, vol, s, data, licence::WonOf(CentreOf(s, t.grade), t.grade));
            if (window.Closed()) return Then::kBack;
            if (ask(*won)) {
                at_once = true;
                continue;
            }
        }
        if (then == Then::kNext) return then;
        if (r.exit == RaceExit::kFinished) return Then::kBack; // the page after the lap was left; the pause's Exit goes back to the page before it
    }
    return Then::kBack;
}

void RunGrade(const DiscImage& disc, const GtfsVolume& vol, career::CareerState& s, const career::CareerData& data, MenuRaceContext& ctx, int grade) {
    licence::Tests page;
    page.grade = grade;
    if (const Place next = NextOf(s); next.grade == grade) page.selected = next.number;
    while (!ctx.window->Closed()) {
        page.money = s.garage.money, page.held = rl::Held(s, grade);
        for (int i = 0; i < rl::kTests; i++) page.marks[i] = rl::MarkOf(s, grade, i);
        if (Show(*ctx.window, "Racing Licence", [&] { return licence::Draw(page); }, [&](int, int y) { return y ? page.selected = Around(page.selected, y, rl::kTests), true : false; }) == Asked::kBack) return;
        while (const rl::Test* t = rl::TestOf(grade, page.selected)) {
            Then then = Then::kBack;
            try {
                then = RunTest(disc, vol, s, data, ctx, *t);
            } catch (const std::exception& e) {
                std::printf("racing licence: %s cannot be driven: %s\n", t->name, e.what());
            }
            if (then != Then::kNext) break;
            page.selected = std::min(page.selected + 1, rl::kTests - 1);
        }
    }
}
} // namespace

void RunRacingLicence(const DiscImage& disc, const GtfsVolume& vol, career::CareerState& s, const career::CareerData& data, MenuRaceContext& ctx) {
    if (!ctx.window) return;
    static int selected = -1;
    if (selected < 0) selected = std::max(0, NextOf(s).grade);
    while (!ctx.window->Closed()) {
        licence::Centre page = CentreOf(s, selected);
        const Asked asked = Show(*ctx.window, "Racing Licence", [&] { return licence::Draw(page); }, [&](int, int y) { return y ? page.selected = Around(page.selected, y, rl::kGrades), true : false; });
        selected = page.selected;
        if (asked == Asked::kBack) return;
        if (page.rows[selected].ready && page.rows[selected].open) RunGrade(disc, vol, s, data, ctx, selected);
    }
}
} // namespace gt2game

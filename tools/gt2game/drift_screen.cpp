#include "race_options.h"
#include "drift_screen.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <exception>
#include <filesystem>

#include "career_race.h"
#include "drift_contest.h"
#include "dyno_history.h"
#include "game/career/achievements.h"
#include "game/career/car_history.h"
#include "game/career/garage.h"
#include "game/shell/gt4_grid.h"
#include "game_window.h"
#include "gt2formats/units.h"
#include "loading.h"
#include "game/career/movie_lines.h"
#include "no_drift.h"
#include "menu_shortcuts.h"
#include "mods.h"
#include "page_window.h"
#include "panel.h"
#include "platform/os/keys.h"
#include "race_view.h"

namespace gt2game {
using namespace gt2;
namespace drift {
namespace {
void ShowBoard(GameWindow& window, const Card& card) {
    namespace ps = input::ps1;
    auto& renderer = window.Renderer();
    const int last = std::max(0, int(card.board.size()) - kBoardRows);
    int first = std::clamp(card.place - kBoardRows / 2, 0, last), held = 0, shown = -1;
    window.BlockMenuInputUntilRelease();
    while (window.BeginFrame()) {
        const int way = int(window.KeyHeld(keys::kDown) || window.PadHeld(ps::kDown)) - int(window.KeyHeld(keys::kUp) || window.PadHeld(ps::kUp));
        held = way ? held + 1 : 0;
        if (held == 1 || (held > 20 && held % 3 == 0)) first += way;
        first += kBoardRows * (int(window.KeyPressed(keys::kPageDown) || window.PadPressed(ps::kR1)) - int(window.KeyPressed(keys::kPageUp) || window.PadPressed(ps::kL1)));
        first = std::clamp(first, 0, last);
        if (first != shown) {
            const auto pixels = DrawBoard(card, shown = first);
            renderer.UploadExternalTexture(gt2view::MovieView::kTexelBase, uint32_t(pixels.size()), pixels.data());
        }
        const bool leave = LeavePressed(window);
        window.EndFrame(PageItems(renderer), {}, std::chrono::nanoseconds(16'683'333));
        if (leave) break;
    }
    window.BlockMenuInputUntilRelease();
}
} // namespace

bool ShowCard(GameWindow& window, const Card& card) {
    const PageWindow restore(window);
    auto& renderer = window.Renderer();
    std::fill_n(renderer.clearColor, 3, 0.f);
    window.SetTitle("Drift contest");
    const auto pixels = DrawCard(card);
    const auto upload = [&] { renderer.UploadExternalTexture(gt2view::MovieView::kTexelBase, uint32_t(pixels.size()), pixels.data()); };
    upload();
    while (window.BeginFrame()) {
        const bool again = window.Pressed(keys::kReturn) || window.PadPressed(input::ps1::kCross), back = LeavePressed(window, false);
        const bool board = window.KeyPressed('Y') || window.PadPressed(input::ps1::kTriangle);
        window.EndFrame(PageItems(renderer), {}, std::chrono::nanoseconds(16'683'333));
        if (back) return false;
        if (again) return true;
        if (board) ShowBoard(window, card), upload();
    }
    return false;
}
} // namespace drift

void RunDriftContest(GameWindow& window, const DiscImage& disc, const GtfsVolume& vol, const ArcadeModeOptions& options, const CarParamTables& tables, const CarInfoDirectory& cars,
                     career::CareerState& state, const std::string& track, const std::string& course) {
    using career::history::Entry;
    career::GarageCar& car = career::GarageCarAt(state.garage, state.garage.currentCar);
    const auto* info = cars.Find(car.modelId);
    const int paint = info ? int(info->ShownPaint(car.paint)) : 0;
    ShowLoading(window, course);
    RaceData data;
    LoadModRaceTrack(disc, vol, (std::filesystem::path(options.gt4Tracks) / "tracks" / (track + ".json")).string(), track, DataOptions{}, data);
    data.constants.tyreHeat = tyreHeat, data.constants.lockUps = data.constants.kickdown = true;
    AddCarRecord(vol, tables, car.modelId, car.config, uint32_t(paint), data);
    if (!data.paints.empty()) data.paints[0] = uint32_t(paint);
    auto& params = data.params[0]; // no aids for this race, whatever the car is set to
    params.tcsGain10 = params.tcsFalloffGain10 = params.asmYawGain100 = 0;
    data.gridSlots = shell::Gt4GridSlots(1);
    RaceOptions race = options.race;
    race.laps = 99, race.countdown = true;
    SetOwnGearbox(data, race);
    RaceViewConfig view = options.view;
    view.hudMode = 2;
    view.fuel = FuelOf(state, tables, info ? info->Shown() : UnpackCarId(car.modelId)), view.fuelLaps = 2;

    drift::Card card;
    card.car = info ? info->Shown() : UnpackCarId(car.modelId), card.course = course, card.power = HistoryPower(car.powerFlags & 0x3FFF);
    const auto record = [&] {
        const auto all = career::history::Drifts(course);
        return all.empty() ? 0 : all.front().entry.value;
    };
    if (DynoPartsOf(tables, car.config).diesel) career::feats::Unlock(career::feats::kWrongTool);
    drift::Contest contest(record());
    view.contest = &contest;
    view.contestAgain = [&] {
        card.result = contest.judge.Total(), card.trouble.clear(), card.before = 0, card.board.clear(), card.place = -1;
        const auto& r = card.result;
        std::printf("drift contest: %s, %d points, best slide %d, %.0f degrees, longest %.1f s, %d banked, %d lost\n", course.c_str(), r.points, r.best, r.angle, r.longest, r.slides, r.lost);
        for (const Entry& e : career::history::Of(car))
            if (e.kind == Entry::kDrift && e.text == course) card.before = std::max(card.before, e.value);
        if (r.points > 0) {
            Entry e;
            e.kind = Entry::kDrift, e.day = state.record.days, e.value = r.points, e.position = r.best, e.laps = int(std::lround(r.angle)), e.percent = std::round(r.longest * 10) / 10;
            e.power = card.power, e.text = course;
            try {
                e.parts = FittedParts(tables, car.carId, car.config);
                career::history::Add(car, e);
            } catch (const std::exception& error) {
                std::printf("drift contest: %s\n", error.what());
                card.trouble = "The points could not be saved.";
            }
        }
        career::history::KeepChassis(car, chassis::After(career::history::ChassisOf(car), career::ChassisKitOf(tables, car), 2, 2, false, 5), state.record.days); // about two km, most of it sideways
        for (const auto& d : career::history::Drifts(course)) {
            if (card.board.size() == drift::kBoard) break;
            if (d.number == car.config.word7E && d.entry.value == r.points && card.place < 0) card.place = int(card.board.size());
            const auto* known = cars.Find(d.carId);
            card.board.push_back({known ? known->Shown() : UnpackCarId(d.carId), d.entry.value, d.entry.position, double(d.entry.laps), d.entry.day, int(std::lround(d.entry.power))});
        }
        if (card.place == 0 && r.points > 0) career::feats::Unlock(career::feats::kSideways);
        if (!drift::ShowCard(window, card)) return false;
        contest = drift::Contest(record());
        return true;
    };
    RaceFlow flow;
    flow.title = "Drift contest";
    flow.pauseExitEnds = true, flow.raceEndMode = 4, flow.callerHandlesResults = true;
    flow.carNames = {info && !info->rawName.empty() ? info->ShownRaw() : UnpackCarId(car.modelId)};
    Panels panels(window.Renderer(), disc, vol);
    window.AddScript(std::to_string(window.Field() + 1) + ":enter"); // past the flow's own panel, as the course menu does
    if (car.weightDrive >> 13 == kFourWheel) career::lines::Comment(FourWheelWords());
    RunRaceView(window, &panels, disc, vol, data, 1, race, view, &flow).drive.Keep(car.config);
}
} // namespace gt2game

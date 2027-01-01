#include "gt2formats/semi_auto.h"
#include "race_options.h"
#include "adverts_screen.h"
#include "events_screen.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <exception>
#include <filesystem>

#include "banger_screen.h"
#include "career_race.h"
#include "drift_screen.h"
#include "driver_choice.h"
#include "events_page.h"
#include "game/career/results.h"
#include "game/career/tuning.h"
#include "game/shell/gt4_grid.h"
#include "game_window.h"
#include "gt2formats/gtmode_tables.h"
#include "gt2formats/model_set.h"
#include "gt2view/movie_view.h"
#include "loading.h"
#include "mods.h"
#include "page_window.h"
#include "panel.h"
#include "platform/os/keys.h"

namespace gt2game {
using namespace gt2;
namespace {
int PaintIndexOf(const CarInfoDirectory& cars, const career::GarageCar& car) {
    const auto* info = cars.Find(car.modelId);
    return info ? int(info->ShownPaint(car.paint)) : 0;
}

// The event's field behind the player's car: drawn from its list, everybody once before anyone starts twice.
void AppendField(const GtfsVolume& vol, const CarParamTables& tables, const CarInfoDirectory& cars, const career::SpecialEvent& event, size_t count, uint32_t seed, RaceData& data) {
    data.originalCatalogueOpponents = true;
    ModelSet models(gt4ModelSetRoot);
    std::vector<std::pair<uint32_t, CarConfig>> field;
    for (const char* code : event.field) {
        const uint32_t id = PackCarId(code);
        const auto config = CatalogueCarConfig(tables, id);
        if (!config || !cars.Find(id) || (vol.IsImportedGt4Car(code) && (!Gt4ModelSetInstalled() || !models.Has(code)))) {
            std::printf("event %s: %s is not installed\n", event.id, code);
            continue;
        }
        field.emplace_back(id, *config);
    }
    if (field.empty()) throw std::runtime_error("no opponents: import the GT4 cars first");
    std::vector<size_t> hat;
    while (data.params.size() < count) {
        if (hat.empty()) for (size_t i = 0; i < field.size(); i++) hat.push_back(i);
        const size_t pick = career::NextRandom(seed) % hat.size();
        const auto& [id, config] = field[hat[pick]];
        hat.erase(hat.begin() + ptrdiff_t(pick));
        const auto* info = cars.Find(id);
        AddCarRecord(vol, tables, id, config, info->PaintCount() ? career::NextRandom(seed) % uint32_t(info->PaintCount()) : 0, data);
        std::printf("event %s: opponent %s\n", event.id, data.carIds.back().c_str());
    }
}

std::vector<std::string> Race(GameWindow& window, const DiscImage& disc, const GtfsVolume& vol, const ArcadeModeOptions& options, const CarParamTables& tables, const CarInfoDirectory& cars,
                              career::CareerState& state, const career::SpecialEvent& event, uint32_t seed, int powerCap) {
    const career::GarageCar& car = career::GarageCarAt(state.garage, state.garage.currentCar);
    ShowLoading(window, event.title);
    RaceData data;
    const std::string track = std::string("gt4_") + event.track;
    DataOptions wearing;
    if (event.endurance) wearing.tyreWearScale = event.laps > 10 ? 2 : 4; // a shortened race has its pit stops all the same
    LoadModRaceTrack(disc, vol, (std::filesystem::path(options.gt4Tracks) / "tracks" / (track + ".json")).string(), track, wearing, data);
    data.constants.tyreHeat = tyreHeat, data.constants.lockUps = data.constants.kickdown = true;
    constexpr int kGrid = 6;
    CarConfig own = car.config;
    SetPowerCap(own, powerCap); // the race's copy only
    AddCarRecord(vol, tables, car.modelId, own, uint32_t(PaintIndexOf(cars, car)), data);
    if (!data.paints.empty()) data.paints[0] = uint32_t(PaintIndexOf(cars, car));
    AppendField(vol, tables, cars, event, kGrid, seed, data);
    LoadingMark("course and car data");
    data.gridSlots = shell::Gt4GridSlots(kGrid);
    RaceOptions race = options.race;
    race.laps = uint8_t(event.laps), race.countdown = true;
    RaceViewConfig view = options.view;
    view.hudMode = 2;
    view.bspec = OwnDriver(event.course, car.carId, seed);
    view.pitCar = [&] { return PitCarOf(state, car, tables, powerCap); };
    { const auto* info = cars.Find(car.modelId); view.fuel = FuelOf(state, tables, info ? info->Shown() : UnpackCarId(car.modelId)); }
    RaceFlow flow;
    flow.title = event.title;
    flow.pauseExitEnds = true, flow.raceEndMode = 4, flow.callerHandlesResults = true;
    for (const auto& id : data.carIds) {
        const auto* info = cars.Find(PackCarId(id));
        flow.carNames.push_back(info && !info->rawName.empty() ? info->ShownRaw() : id);
    }
    Panels panels(window.Renderer(), disc, vol);
    window.AddScript(std::to_string(window.Field() + 1) + ":enter"); // past the flow's own panel, as the course menu does
    const RaceViewResult r = RunRaceView(window, &panels, disc, vol, data, kGrid, race, view, &flow);
    if (r.exit != RaceExit::kFinished || !r.finished || r.position < 1) return {"The race was not finished."};

    const int prize = career::SpecialPrize(event, r.position);
    std::vector<std::string> lines = {"Place " + std::to_string(r.position) + (prize ? ", prize $" + std::to_string(prize) : std::string())};
    career::AdvanceDay(state);
    state.garage.money = std::min<int64_t>(int64_t(state.garage.money) + prize, 99999999);
    career::SpecialResult(event.id, r.position);
    const double km = event.laps * (data.extras.courseLength / 65536.0) / 1000;
    for (std::string& note : NoteOwnRace(state, tables, event.course, km, event.laps, r.position, r, powerCap)) lines.push_back(std::move(note));
    return lines;
}
} // namespace

bool RunTestDrive(GameWindow& window, const DiscImage& disc, const GtfsVolume& vol, const ArcadeModeOptions& options, career::CareerState& state, const career::Advert& advert) {
    const CarParamTables tables = CarParamTables::Load(vol);
    const auto cars = CarInfoDirectory::Load(vol);
    const career::GarageCar& car = advert.car;
    ShowLoading(window, "Test drive");
    RaceData data;
    LoadRaceTrack(disc, vol, "seatt_s", DataOptions{}, data); // Seattle Short Course: city streets, the same for every car
    data.constants.tyreHeat = tyreHeat, data.constants.lockUps = data.constants.kickdown = true;
    AddCarRecord(vol, tables, car.modelId, car.config, uint32_t(advert.paint), data);
    if (!data.paints.empty()) data.paints[0] = uint32_t(advert.paint);
    RaceOptions race = options.race;
    race.laps = 1, race.countdown = true;
    RaceViewConfig view = options.view;
    view.hudMode = 2, view.testDrive = true, view.bspec.reset();
    view.pitCar = [&] {
        career::GarageCar tried = car; // an advert's car has no number of the garage yet, and without one it would drive like new
        tried.config.word7E = 0xFFFF;
        auto pit = PitCarOf(state, tried, tables, 0);
        if (pit) pit->chassis = advert.chassis, pit->money = 0; // it is not in the garage's history yet
        return pit;
    };
    view.fuel = FuelOf(state, tables, WithGearbox(advert.carId, advert.name)), view.fuelLaps = 2;
    view.fuel->km = advert.km, view.fuel->tampered = advert.realKm > advert.km;
    RaceFlow flow;
    flow.title = "Test drive";
    flow.pauseExitEnds = true, flow.raceEndMode = 4, flow.callerHandlesResults = true;
    flow.carNames = {WithGearbox(advert.carId, advert.name)};
    Panels panels(window.Renderer(), disc, vol);
    window.AddScript(std::to_string(window.Field() + 1) + ":enter");
    const RaceViewResult r = RunRaceView(window, &panels, disc, vol, data, 1, race, view, &flow);
    std::printf("test drive: %s, %s\n", advert.name.c_str(), r.finished ? "once round" : "turned back");
    return r.exit == RaceExit::kFinished && r.finished;
}

void RunOwnEvents(GameWindow& window, const DiscImage& disc, const GtfsVolume& vol, const ArcadeModeOptions& options, career::CareerState& state, uint32_t seed) {
    namespace ps = input::ps1;
    const CarParamTables tables = CarParamTables::Load(vol);
    const auto cars = CarInfoDirectory::Load(vol);
    static int remembered = EventsPage::kFirstEvent;
    EventsPage page(state.garage, [&](uint32_t id) {
        const auto* info = cars.Find(id);
        return info ? info->Shown() : UnpackCarId(id);
    }, [&](const std::string& track) { return std::filesystem::is_regular_file(std::filesystem::path(options.gt4Tracks) / "tracks" / ("gt4_" + track + ".json")); }, remembered);
    for (bool leave = false; !leave && !window.Closed();) {
        bool start = false, ask = false;
        int powerCap = 0;
        {
            const PageWindow restore(window);
            auto& renderer = window.Renderer();
            std::fill_n(renderer.clearColor, 3, 0.f);
            window.SetTitle("Circuits");
            bool dirty = true;
            while (!start && !leave && !ask && window.BeginFrame()) {
                const auto press = [&](int key, uint16_t button) { return window.Pressed(key) || window.PadPressed(button); };
                const int by = int(press(keys::kDown, ps::kDown)) - int(press(keys::kUp, ps::kUp));
                if (by && page.Move(by)) dirty = true;
                if (LeavePressed(window)) leave = true;
                else if (press(keys::kReturn, ps::kCross)) start = page.Accept(), ask = !start && page.OverLimit(), dirty = true;
                if (dirty) {
                    const auto pixels = page.Draw();
                    renderer.UploadExternalTexture(gt2view::MovieView::kTexelBase, uint32_t(pixels.size()), pixels.data());
                    dirty = false;
                }
                window.EndFrame(PageItems(renderer), {}, std::chrono::nanoseconds(16'683'333));
            }
        }
        if (ask) {
            const auto& car = career::GarageCarAt(state.garage, state.garage.currentCar);
            const auto* info = cars.Find(car.modelId);
            if (!AskPowerCap(window, info ? info->Shown() : UnpackCarId(car.modelId), car.powerFlags & 0x3FFF, page.OverLimit(), PowerCapEcuOf(tables, car.config))) continue;
            start = true, powerCap = page.OverLimit();
        }
        if (!start) break;
        remembered = page.Selected();
        if (const auto* event = page.Current()) {
            seed = seed * 1664525u + 1013904223u;
            try {
                page.Show(Race(window, disc, vol, options, tables, cars, state, *event, seed, powerCap), false);
            } catch (const std::exception& e) {
                std::printf("event %s: %s\n", event->id, e.what());
                page.Show({"The race could not start:", e.what()}, true);
            }
            window.SetDrivingActive(false);
            window.BlockMenuInputUntilRelease();
            window.ResetPacing();
        } else if (page.Bangers()) {
            seed = seed * 1664525u + 1013904223u;
            if (std::string trouble = RunBangerCup(window, disc, vol, options, tables, cars, state, seed); !trouble.empty()) page.Show({std::move(trouble)}, true);
            window.BlockMenuInputUntilRelease();
        } else {
            auto& car = career::GarageCarAt(state.garage, state.garage.currentCar);
            const auto* info = cars.Find(car.modelId);
            Gt4GarageCar own{tables, car.config, car.modelId, car.powerFlags & 0x3FFF, car.weightDrive & 0x1FFF, FuelOf(state, tables, info ? info->Shown() : UnpackCarId(car.modelId)), &car.config};
            if (page.Drift()) own.drift = [&](const std::string& track, const std::string& name) { RunDriftContest(window, disc, vol, options, tables, cars, state, track, name); };
            RunGt4TrackMenu(window, disc, vol, options, UnpackCarId(car.modelId), PaintIndexOf(cars, car), 0, 'A', &own);
        }
    }
    remembered = page.Selected();
}

} // namespace gt2game

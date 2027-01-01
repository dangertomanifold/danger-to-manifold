#include "race_options.h"
#include "banger_screen.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <exception>

#include "banger_page.h"
#include "career_race.h"
#include "driver_choice.h"
#include "game/career/banger_cup.h"
#include "game/career/car_history.h"
#include "game/career/results.h"
#include "game/career/special_events.h"
#include "game_window.h"
#include "gt2formats/backyard_mods.h"
#include "gt2formats/car_wear.h"
#include "gt2formats/track.h"
#include "gt2view/movie_view.h"
#include "loading.h"
#include "mods.h"
#include "page_canvas.h"
#include "menu_shortcuts.h"
#include "page_window.h"
#include "pc_overlay.h"
#include "panel.h"
#include "platform/os/keys.h"

namespace gt2game {
using namespace gt2;
namespace {
namespace cup = career::banger;
namespace ps = input::ps1;

int PaintOf(const CarInfoDirectory& cars, uint32_t id, uint32_t paint) {
    const auto* info = cars.Find(id);
    return info ? int(info->ShownPaint(paint)) : 0;
}

struct Today { // one start: the field stays the same while the page is open
    int group = 0;
    std::vector<cup::Rival> rivals;
};

void Fill(BangerPage& page, const Today& today, const CarParamTables& tables, const CarInfoDirectory& cars, const career::CareerState& state) {
    const auto& car = career::GarageCarAt(state.garage, state.garage.currentCar);
    const auto* info = cars.Find(car.modelId);
    page.car = info ? info->Shown() : UnpackCarId(car.modelId), page.money = state.garage.money, page.home = cup::kHome, page.group = today.group;
    for (size_t i = 0; i < 2; i++) page.groups[i] = {cup::kGroups[i].name, cup::kGroups[i].course, cup::kBorder, cup::kLaps, career::SpecialBest(cup::kGroups[i].id) == 1};
    page.race.prizes = cup::kGroups[size_t(today.group)].prizes;
    page.race.field = {{page.car, car.powerFlags & 0x3FFF}};
    for (const auto& r : today.rivals) page.race.field.push_back({cars.Find(r.id)->name, r.power});
    for (auto& e : page.race.field) for (char& ch : e.name) if (uint8_t(ch) >= 0x80) ch = 'e'; // Protege
    page.checks.clear();
    for (const auto& n : cup::Check(tables, car)) {
        BangerPage::Check k;
        k.ok = n.ok, k.price = n.ok ? 0 : n.price, k.free = !n.ok && !n.price && n.what == cup::Need::kMod;
        switch (n.what) {
        case cup::Need::kValue: k.what = "Worth $2,500 at most", k.state = "$" + page::Thousands(cup::ValueOf(tables, car.carId)); break;
        case cup::Need::kShop: k.what = "Nothing from the Tuning Shop", k.state = n.ok ? "none" : "take it off"; break;
        case cup::Need::kEngine: k.what = "The engine starts", k.state = "dead"; break;
        case cup::Need::kTyres: k.what = "Part worn expired tyres", k.state = "on the car"; break;
        case cup::Need::kMod: k.what = backyard::NameOf(n.mod), k.state = n.ok ? "on the car" : "free"; break;
        }
        page.checks.push_back(std::move(k));
    }
}

std::vector<BangerResult::Event> Told(std::vector<BangerResult::Event> events) { // the page has room for five: what matters most, in its order
    const auto drop = [&](auto what) {
        while (events.size() > 5) {
            const auto it = std::ranges::find_if(events, what);
            if (it == events.end()) return;
            events.erase(it);
        }
    };
    using E = BangerResult::Event;
    drop([](const E& e) { return e.what == "Brakes fading"; });
    drop([](const E& e) { return e.what.ends_with("misfires") || e.what.ends_with("dirty"); });
    drop([](const E& e) { return e.what == "Exhaust hanging"; });
    drop([](const E& e) { return e.what == "Tyres nearly bald" || e.what == "Gearbox worn" || e.what == "Brakes worn"; });
    if (events.size() > 5) events.erase(events.begin(), events.end() - 5);
    return events;
}

std::optional<BangerResult> Race(GameWindow& window, const DiscImage& disc, const GtfsVolume& vol, const ArcadeModeOptions& options, const CarParamTables& tables, const CarInfoDirectory& cars,
                                 career::CareerState& state, const Today& today, uint32_t seed) {
    const auto& group = cup::kGroups[size_t(today.group)];
    career::GarageCar& car = career::GarageCarAt(state.garage, state.garage.currentCar);
    ShowLoading(window, "Banger Cup");
    RaceData data;
    LoadRaceTrack(disc, vol, group.track, DataOptions{}, data);
    data.constants.tyreHeat = tyreHeat, data.constants.lockUps = true;
    data.originalCatalogueOpponents = true;
    AddCarRecord(vol, tables, car.modelId, car.config, uint32_t(PaintOf(cars, car.modelId, car.paint)), data);
    if (!data.paints.empty()) data.paints[0] = uint32_t(PaintOf(cars, car.modelId, car.paint));
    uint32_t dice = seed;
    for (const auto& r : today.rivals) {
        const auto* info = cars.Find(r.id);
        AddCarRecord(vol, tables, r.id, r.config, info && info->PaintCount() ? career::NextRandom(dice) % uint32_t(info->PaintCount()) : 0, data);
        std::printf("banger cup: %s, %d PS\n", data.carIds.back().c_str(), r.power);
    }
    LoadingMark("course and car data");
    const size_t count = data.params.size();
    data.gridSlots.resize(count); // the player starts last, as in our other races
    for (size_t i = 0; i < count; i++) data.gridSlots[i] = uint8_t(count - 1 - i);
    RaceOptions race = options.race;
    race.laps = uint8_t(cup::kLaps), race.countdown = true;
    RaceViewConfig view = options.view;
    view.hudMode = 2, view.bangers = true;
    view.bspec = OwnDriver(group.course, car.carId, seed);
    view.pitCar = [&] {
        auto pit = PitCarOf(state, car, tables, 0);
        if (pit && !wear::Dead(pit->wear)) { // the ignition of a banger is never young
            double& weak = pit->parts.diesel || seed >> 9 & 1 ? pit->wear.injectors : pit->wear.coils;
            weak = std::max(weak, .7);
        }
        return pit;
    };
    const auto* info = cars.Find(car.modelId);
    const std::string name = info ? info->Shown() : UnpackCarId(car.modelId);
    view.fuel = FuelOf(state, tables, name);
    RaceFlow flow;
    flow.title = "Banger Cup";
    flow.pauseExitEnds = true, flow.raceEndMode = 4, flow.callerHandlesResults = true;
    for (const auto& id : data.carIds) {
        const auto* known = cars.Find(PackCarId(id));
        flow.carNames.push_back(known && !known->rawName.empty() ? known->ShownRaw() : id);
    }
    const auto before = career::history::ChassisOf(car);
    const auto engineBefore = wear::Of(car.config);
    Panels panels(window.Renderer(), disc, vol);
    window.AddScript(std::to_string(window.Field() + 1) + ":enter");
    const RaceViewResult r = RunRaceView(window, &panels, disc, vol, data, int(count), race, view, &flow);
    if (!r.bangers) return std::nullopt; // left before it began

    BangerResult out;
    const auto& b = *r.bangers;
    out.car = name, out.laps = cup::kLaps, out.done = b.laps, out.place = r.finished && r.exit == RaceExit::kFinished && r.position >= 1 ? std::min(int(r.position), 6) : 0, out.gaveUp = !out.place && !b.dead;
    if (out.place) out.prize = group.prizes[size_t(out.place - 1)], out.home = cup::kHome, career::SpecialResult(group.id, out.place);
    career::AdvanceDay(state);
    state.garage.money = std::min<int64_t>(int64_t(state.garage.money) + out.prize + out.home, 99999999);
    NoteOwnRace(state, tables, group.course, b.km, out.place ? cup::kLaps : b.laps, out.place, r, 0);

    // What the race took beyond its distance stays on the car.
    auto worn = career::history::ChassisOf(car);
    const auto kit = career::ChassisKitOf(tables, car);
    const auto keep = [&](double was, double& now, int part) { now = std::clamp(std::max(now, banger::Kept(was, b.car, part)), 0.0, 1.0); };
    keep(before.front, worn.front, banger::kTyres), keep(before.rear, worn.rear, banger::kTyres), keep(before.pads, worn.pads, banger::kBrakes);
    if (kit.Has(chassis::kGearbox)) keep(before.more[chassis::kGearbox], worn.more[chassis::kGearbox], banger::kGearbox);
    if (kit.Has(chassis::kExhaust)) keep(before.more[chassis::kExhaust], worn.more[chassis::kExhaust], banger::kExhaust);
    career::history::KeepChassis(car, worn, state.record.days);
    auto engine = wear::Of(car.config);
    keep(engineBefore.engine, engine.engine, banger::kEngine);
    engine.engine = std::min(engine.engine, wear::kWornOut); // it starts again the next morning, just about
    wear::Put(car.config, engine);

    for (const auto& e : b.events) out.events.push_back({e.lap, e.what, e.effect, e.bad});
    out.events = Told(std::move(out.events));
    const auto parts = DynoPartsOf(tables, car.config);
    out.parts = {{"Engine", engineBefore.engine, engine.engine}};
    if (kit.Has(chassis::kGearbox)) out.parts.push_back({"Gearbox", before.more[chassis::kGearbox], worn.more[chassis::kGearbox]});
    if (!parts.diesel && !parts.pump) out.parts.push_back({"Ignition coils", engineBefore.coils, engine.coils});
    out.parts.push_back({parts.carburettor ? "Carburettor jets" : "Injectors", engineBefore.injectors, engine.injectors});
    out.parts.push_back({"Tyres", std::max(before.front, before.rear), std::max(worn.front, worn.rear)});
    out.parts.push_back({"Brake pads", before.pads, worn.pads});
    if (kit.Has(chassis::kExhaust)) out.parts.push_back({"Exhaust", before.more[chassis::kExhaust], worn.more[chassis::kExhaust]});
    if (kit.Has(chassis::kDampers)) out.parts.push_back({"Dampers", before.more[chassis::kDampers], worn.more[chassis::kDampers]});
    out.money = state.garage.money;
    std::printf("banger cup: %s, place %d, %d laps, %.1f km, $%d, %d of the rivals out\n", group.id, out.place, b.laps, b.km, out.prize + out.home, int(std::count(b.out.begin() + 1, b.out.end(), true)));
    return out;
}

// A page until `done` says so; it draws again whenever `key` has changed something.
template <class Draw, class Key> void Show(GameWindow& window, const Draw& draw, const Key& key) {
    const PageWindow restore(window);
    auto& renderer = window.Renderer();
    std::fill_n(renderer.clearColor, 3, 0.f);
    window.SetTitle("Banger Cup");
    bool dirty = true, done = false;
    while (!done && window.BeginFrame()) {
        done = key(dirty);
        if (dirty) {
            const std::vector<uint32_t> pixels = draw();
            renderer.UploadExternalTexture(gt2view::MovieView::kTexelBase, uint32_t(pixels.size()), pixels.data());
            dirty = false;
        }
        window.EndFrame(PageItems(renderer), {}, std::chrono::nanoseconds(16'683'333));
    }
}
} // namespace

std::string RunBangerCup(GameWindow& window, const DiscImage& disc, const GtfsVolume& vol, const ArcadeModeOptions& options, const CarParamTables& tables, const CarInfoDirectory& cars, career::CareerState& state,
                         uint32_t seed) {
    if (state.garage.currentCar < 0) return "You have no car.";
    const auto press = [&](int key, uint16_t button) { return window.Pressed(key) || window.PadPressed(button); };
    for (; !window.Closed(); seed = seed * 1664525u + 1013904223u) {
        const auto& car = career::GarageCarAt(state.garage, state.garage.currentCar);
        Today today;
        today.group = cup::GroupOf(tables, car.carId);
        today.rivals = cup::Rivals(tables, cars, today.group, car.carId, std::max<int>(car.powerFlags & 0x3FFF, 1), 5, seed);
        if (today.rivals.empty()) return "No rivals: their cars are not installed.";
        BangerPage page;
        const std::string course = std::string("crsobj/") + cup::kGroups[size_t(today.group)].track + ".tro";
        SetCourse(page.race, ParseTrack(vol.Read(course)));
        Fill(page, today, tables, cars, state);
        page.selected = page.Out() ? 1 : 0, page.rivals = cpuLevel;
        bool start = false;
        Show(window, [&] { return page.Draw(); }, [&](bool& dirty) {
            if (const int by = int(press(keys::kDown, ps::kDown)) - int(press(keys::kUp, ps::kUp))) page.selected = by > 0, dirty = true;
            if (const int by = int(press(keys::kRight, ps::kRight)) - int(press(keys::kLeft, ps::kLeft))) SetCpuLevel(std::clamp(cpuLevel + by, 0, 2)), page.rivals = cpuLevel, dirty = true;
            if (LeavePressed(window)) return true;
            if (!press(keys::kReturn, ps::kCross)) return false;
            if (page.selected) return true;
            return start = !page.Out() && page.Bill() <= page.money;
        });
        if (!start || window.Closed()) return {};
        if (page.Missing()) {
            auto data = career::CareerData::Load(disc, vol);
            data.strict = false;
            if (!cup::FitTheLot(state.garage, state.garage.currentCar, data, state.record.days)) return "The parts could not be fitted.";
        }
        std::optional<BangerResult> result;
        try {
            result = Race(window, disc, vol, options, tables, cars, state, today, seed);
        } catch (const std::exception& e) {
            std::printf("banger cup: %s\n", e.what());
            return std::string("The race could not start: ") + e.what();
        }
        window.SetDrivingActive(false);
        window.BlockMenuInputUntilRelease();
        window.ResetPacing();
        if (result) Show(window, [&] { return result->Draw(); }, [&](bool&) { return press(keys::kReturn, ps::kCross) || LeavePressed(window); });
    }
    return {};
}
} // namespace gt2game

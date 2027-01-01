#include "gt2formats/manual_swap.h"
#include "gt2formats/units.h"
#include "dyno_screen.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <exception>
#include <memory>
#include <random>
#include <vector>

#include "dyno_history.h"
#include "dyno_page.h"
#include "dyno_smoke.h"
#include "game/career/achievements.h"
#include "game/career/car_history.h"
#include "game/audio/race_audio.h"
#include "game/career/tuning.h"
#include "gt2formats/fuel_parts.h"
#include "page_window.h"
#include "pc_overlay.h"
#include "gt2view/menu_view.h"
#include "platform/os/keys.h"

namespace gt2game {

void RunDyno(GameWindow& window, gt2::career::CareerState& state, const gt2::career::CareerData& data, gt2view::MenuCarView& carView, int paint, gt2::audio::RaceAudio* sound, const std::function<std::string(int)>& partName) {
    namespace ps = gt2::input::ps1;
    namespace keys = gt2::keys;
    auto& garage = state.garage;
    const int slot = garage.currentCar;
    if (slot < 0) return;
    auto& car = gt2::career::GarageCarAt(garage, slot);
    std::mt19937 rng{std::random_device{}()};
    const auto* info = data.cars.Find(car.carId);
    DynoVisit visit(data.tables, car.carId, car.config, info ? gt2::manual::NameOf(data.tables, info->carId, car.config, info->name) : "?", [&] { return std::uniform_real_distribution<double>(0, 1)(rng); });
    visit.SetAxles(double(carView.Axle(0)[0]), double(carView.Axle(1)[0]));
    // The car's history: the power it came with, then every change of it.
    namespace history = gt2::career::history;
    const std::string carName = info ? gt2::manual::NameOf(data.tables, info->carId, car.config, info->name) : "?";
    const auto record = [&](char kind) {
        auto entry = RunEntry(kind, state.record.days, visit.Last(), FittedParts(data.tables, car.carId, car.config));
        entry.percent = float(std::round(visit.Potential() * 10) / 10);
        const auto all = history::Of(car);
        const auto last = std::find_if(all.rbegin(), all.rend(), [](const auto& e) { return e.Measured(); });
        if (last != all.rend() && last->parts == entry.parts && last->torque10 == entry.torque10) return;
        if (last != all.rend() && last->parts != entry.parts && kind == history::Entry::kRun) kind = history::Entry::kParts;
        else if (last != all.rend() && kind == history::Entry::kRun && std::abs(last->power - entry.power) < 1) return;
        auto kept = entry;
        kept.kind = kind;
        try {
            history::Add(car, kept);
        } catch (const std::exception& e) {
            std::printf("dyno: history: %s\n", e.what());
        }
    };
    {
        const auto all = history::Of(car);
        const auto last = std::find_if(all.rbegin(), all.rend(), [](const auto& e) { return e.Measured(); });
        DynoRun before = last != all.rend() ? DynoRun{} : visit.FactoryRun();
        if (last != all.rend())
            for (size_t i = 0; i < last->torque10.size(); i++) {
                const int rpm = history::kFirstRpm + int(i) * history::kRpmStep;
                before.cold.push_back({rpm, last->torque10[i] / 10.0, last->torque10[i] / 10.0 * rpm / 7023.5});
            }
        const double was = last != all.rend() ? last->power : before.peakPower;
        char label[64];
        std::snprintf(label, sizeof label, last != all.rend() ? "Grey: last visit, %.0f %s" : "Grey: factory, %.0f %s", gt2::PowerShown(was), gt2::PowerWordUp());
        if (std::abs(was - visit.Last().peakPower) >= 1) visit.ShowBefore(std::move(before), label);
        record(history::Entry::kRun);
    }
    std::unique_ptr<DynoHistory> page; // open over the dyno
    bool ownMap = false; // the player has set something in Advanced himself
    const double stockPower = visit.FactoryRun().peakPower;
    const auto pulled = [&] {
        double knock = 0;
        for (const auto& z : visit.Last().zones) knock = std::max(knock, z.knock);
        gt2::career::feats::AfterPull(visit.Last().peakPower, stockPower, ownMap && visit.Advanced() && knock < gt2::dyno::kKnockShown);
    };
    double wheels = 0; // how far the driven wheels have turned
    const auto store = [&](char kind) { // the map's number goes into the car; its power figures follow
        const uint16_t id = visit.Store();
        if (!id) return;
        auto sheet = std::make_unique<gt2::career::TuneSheet>();
        std::vector<uint8_t> scratch(0x400, 0);
        gt2::career::LoadCarSheet(*sheet, car, data.tables);
        sheet->config.pad82 = id;
        gt2::fuel::SetPops(sheet->config, -1); // the new map's
        gt2::career::StoreSettings(car, *sheet, data.tables, gt2::career::BuildScratch{scratch.data()});
        record(kind);
        std::printf("dyno: map %d stored, %.0f PS, %.0f %%\n", id, visit.Last().peakPower, visit.Last().percent);
    };

    const PageWindow restore(window);
    auto& renderer = window.Renderer();
    std::fill_n(renderer.clearColor, 3, 0.f);
    window.SetTitle("Dyno");
    constexpr double kPullFields = 300;
    double pull = kPullFields; // fields of the running pull, kPullFields = finished: the first one waits for the button
    bool dirty = true, leaveAsked = false, flashPull = false;
    DynoSmoke smoke;
    double load = 0; // the throttle as it sounds
    bool soundStep = false;
    int hold = 0, holdDirection = 0;
    visit.ShowTutorial(OverlayTutorial());
    visit.AskMode();
    const auto start = [&] { pull = 0; };
    DynoFrame frame;
    frame.smoke = &smoke;
    const auto items = [&] { // the page, then the car in its cell
        auto list = PageItems(renderer);
        if (page) return list;
        const double aspect = renderer.AspectRatio(), wide = 16.0 / 9;
        const auto view = DynoView(std::min(1.0, wide / aspect) * std::max(1.0, aspect * .75) * .75, std::min(1.0, aspect / wide) * std::max(1.0, 1 / (aspect * .75)));
        if (frame.flash < 0 && frame.load < 0 && visit.Page() == DynoVisit::kClassic) carView.Append(list, view, paint, float(aspect), false); // it would stand in front of the flash window
        return list;
    };
    for (;;) {
        if (!window.BeginFrame()) break;
        const auto press = [&](int key, uint16_t button) { return window.Pressed(key) || window.PadPressed(button); };
        const auto held = [&](int key, uint16_t button) { return window.Held(key) || (window.Pad().buttons & button) != 0; };
        if (page) {
            const int dy = int(press(keys::kDown, ps::kDown)) - int(press(keys::kUp, ps::kUp)), other = int(press('E', ps::kR1)) - int(press('Q', ps::kL1));
            if (dy) dirty |= page->Move(dy);
            if (other) dirty |= page->MoveBefore(other);
            if (LeavePressed(window) || press(keys::kReturn, ps::kCross)) page.reset(), dirty = true;
        } else if (frame.flash >= 0) {
            constexpr double kFlashFields = 270;
            frame.flash = press(keys::kReturn, ps::kCross) ? 1 : frame.flash + 1 / kFlashFields;
            if (frame.flash >= 1) {
                frame.flash = -1;
                if (flashPull) start();
            }
            dirty = true;
        } else if (frame.load >= 0) {
            constexpr double kLoadFields = 270;
            frame.load = press(keys::kReturn, ps::kCross) ? 1 : frame.load + 1 / kLoadFields;
            if (frame.load >= 1) frame.load = -1, ownMap = false, visit.LoadBaseMap(), start();
            dirty = true;
        } else if (pull < kPullFields) {
            if (press(keys::kReturn, ps::kCross)) pull = kPullFields; // skip the wait
            else pull += 1;
            dirty = true;
        } else if (visit.Page() != DynoVisit::kClassic && !visit.Parts().Mechanical() && press('T', ps::kR3)) {
            visit.ShowTutorial(!visit.Tutorial()), dirty = true;
            try { SetOverlayTutorial(visit.Tutorial()); } catch (const std::exception& e) { std::printf("dyno: settings: %s\n", e.what()); }
        } else if (visit.Tutorial() && visit.Page() != DynoVisit::kChooser && visit.Page() != DynoVisit::kClassic && press('H', ps::kSelect)) {
            visit.GoOn(), dirty = true, leaveAsked = false;
        } else {
            const int dx = int(press(keys::kRight, ps::kRight)) - int(press(keys::kLeft, ps::kLeft));
            const int dy = int(press(keys::kDown, ps::kDown)) - int(press(keys::kUp, ps::kUp));
            const bool table = visit.Page() == DynoVisit::kTable;
            if (table && (dx || dy)) visit.MoveCell(dx, dy, held(keys::kReturn, ps::kCross)), dirty = true;
            else if (dx || dy) visit.Move(dx, dy), dirty = true, leaveAsked = false;
            if (table) {
                if (press('Z', ps::kL2)) visit.SmoothCells(), dirty = true;
                if (press('X', ps::kR2)) visit.CellsToBase(), dirty = true;
                if (press('V', ps::kTriangle)) visit.ToggleLive(), dirty = true;
            }
            const bool list = visit.Page() == DynoVisit::kList;
            if (list && press('V', ps::kTriangle)) visit.ToggleDrive(), dirty = true;
            if (press('P', ps::kStart) && (table || visit.Page() == DynoVisit::kList)) visit.Pull(), pulled(), start(), dirty = true;
            const int direction = int(held('E', ps::kR1)) - int(held('Q', ps::kL1));
            hold = direction && direction == holdDirection ? hold + 1 : 0;
            holdDirection = direction;
            if (direction && (hold == 0 || (hold >= 20 && hold % 4 == 0))) ownMap |= visit.Advanced(), visit.Change(direction), dirty = true, leaveAsked = false;
            bool leave = LeavePressed(window, !table && !list); // Y holds the engine in a table and shows the last drive in the list
            if (leave && table) visit.CloseMap(), leave = false, dirty = true;
            if (!leave && !table && press(keys::kReturn, ps::kCross)) {
                dirty = true;
                if (visit.Page() == DynoVisit::kChooser) visit.EnterMode();
                else if (visit.Page() == DynoVisit::kList && !visit.OnButtons()) visit.OpenMap();
                else if (!visit.OnButtons()) visit.Pull(), pulled(), start();
                else switch (visit.Selected()) {
                    case DynoVisit::kPull: visit.Pull(), pulled(), start(); break;
                    case DynoVisit::kBase:
                        if (visit.Parts().computer && !visit.Parts().Mechanical()) { frame.load = 0; break; }
                        if (visit.Parts().computer || visit.Parts().Mechanical()) start();
                        visit.LoadBaseMap();
                        break;
                    case DynoVisit::kTuner: {
                        if (visit.Advanced()) { visit.AutoAfr(), start(); break; }
                        if (!visit.TunerReady()) break;
                        const int price = visit.TunerPrice();
                        if (visit.HireTuner(garage.money)) {
                            ownMap = false;
                            garage.money -= price;
                            record(history::Entry::kTuner); // his map waits for Flash ECU like the player's own
                            start();
                        }
                        break;
                    }
                    case DynoVisit::kMaps: if (visit.NextMode(); visit.Map().sets && !visit.Advanced()) start(); break;
                    case DynoVisit::kSave:
                        if (visit.Kept()) { visit.Say(visit.Parts().Mechanical() ? "Nothing to save. The car has this setup already." : "Nothing to flash. This map is already in the ECU."); break; }
                        flashPull = visit.Dirty();
                        if (flashPull) visit.Pull(); // the history gets the curve of what is saved
                        store(history::Entry::kMap);
                        if ((visit.Parts().computer || visit.Parts().Mechanical()) && !visit.Dirty()) frame.flash = 0; // stored already: closing the game now loses nothing
                        else if (flashPull) start();
                        break;
                    case DynoVisit::kHistory:
                        if (visit.Page() == DynoVisit::kList) { visit.AskMode(); break; }
                        page = std::make_unique<DynoHistory>(carName, RunEntry(history::Entry::kRun, 0, visit.FactoryRun(), {}), history::Of(car), partName);
                        break;
                    default: leave = true; break;
                    }
            }
            if (leave) {
                dirty = true;
                if (visit.MayLeave()) { // what was not tuned can be left behind: a map only looked at, one the page made safer
                    if (!visit.Dirty() || leaveAsked) break;
                    leaveAsked = true;
                    visit.Say(visit.Parts().Mechanical() ? "The setup is not saved. Exit again to discard it." : "The map is not in the ECU yet. Exit again to discard it.");
                }
            }
        }
        // The needles and the rollers: up with the pull, then the car rolls out to idle.
        const double before = frame.rpm;
        frame.reveal = std::min(1.0, pull / kPullFields);
        frame.rpm = frame.reveal < 1 ? visit.PullRpm(frame.reveal) : std::max(800.0, frame.rpm - 45);
        const auto grip = frame.reveal < 1 || page ? DynoVisit::Held{} : visit.Holding();
        if (grip.on) frame.rpm = before + std::clamp(grip.rpm - before, -60.0, 60.0); // the rollers take the engine there
        // Slower than a real pull: faster turning spokes would seem to stand still or run backwards at 60 pictures a second.
        if (frame.rpm > 800) frame.turn += frame.rpm / 30000, wheels = std::fmod(wheels + frame.rpm / 22000, 6.283185307179586);
        carView.SetWheelSpin(visit.Drives(0) ? float(wheels) : 0.f, visit.Drives(1) ? float(wheels) : 0.f);
        dirty |= (frame.rpm != before || grip.on) && !page;
        if (soundStep = !soundStep; soundStep) { // the race's 30 Hz step: the sound and the exhaust smoke
            const double pedal = grip.on ? grip.throttle : frame.reveal >= 1 ? 0 : frame.reveal < .12 ? .25 : 1;
            load += std::clamp(pedal - load, -.6, .3);
            const double spool = visit.Parts().Turbo() ? load * std::clamp((frame.rpm - 1200) / 3300, 0.0, 1.0) : 0;
            const uint8_t flags = gt2::dyno::EcuFlags(visit.Pulled());
            const bool smoked = smoke.Any();
            smoke.Step(visit.Parts(), visit.Pulled(), gt2::wear::Of(car.config), frame.rpm, visit.RevLimit(), load);
            dirty |= (smoked || smoke.Any()) && !page;
            if (sound) sound->SetCarburettors(0, visit.Parts(), visit.Pulled());
            if (sound) sound->SetChangeover(0, visit.Parts().camTurns ? 0 : gt2::dyno::Changeover(visit.Parts(), visit.Pulled()));
            if (sound) sound->SetOverrun(0, gt2::dyno::Overrun(visit.Pulled()));
            if (sound) sound->StepBench(int(frame.rpm), load, spool, visit.Cutting(frame.reveal), flags);
            if (sound && visit.Parts().diesel) if (const auto pop = sound->LastPop(0); pop.sample >= 0) smoke.Puff((pop.kind == 0 ? .4f : pop.kind == 1 ? .7f : 1.f) * (gt2::dyno::Overrun(visit.Pulled()) > gt2::dyno::kStrongOverrun ? 1.4f : 1.f));
        }
        if (dirty) {
            const auto pixels = page ? page->Draw(garage.money) : visit.Draw(garage.money, frame);
            renderer.UploadExternalTexture(gt2view::MovieView::kTexelBase, uint32_t(pixels.size()), pixels.data());
            dirty = false;
        }
        window.EndFrame(items(), {}, std::chrono::nanoseconds(16'683'333));
    }
    carView.SetWheelSpin(0, 0);
}

} // namespace gt2game

#include "pc_overlay.h"
#include "game/career/movie_lines.h"
// GT-mode career races: headless (--career) and from the menus (see career_race.h).
#include "career_race.h"
#include "drive_record.h"
#include "loading.h"
#include "race_notes.h"
#include "dyno_history.h"
#include "quarter_mile.h"
#include "racing_licence.h"
#include "gt2formats/engine_extras.h"
#include "gt2formats/abs_parts.h"
#include "gt2formats/backyard_events.h"
#include "gt2formats/backyard_mods.h"
#include "gt2formats/units.h"
#include "gt2formats/model_set.h"
#include "gt2formats/model_set_preload.h"
#include "gt2formats/dataset.h"

#include "platform/os/keys.h"
#include "platform/os/paths.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <functional>
#include <iterator>
#include <memory>
#include <optional>
#include <stdexcept>
#include <utility>

#include "game/audio/menu_music.h"
#include "game/pc_features.h"
#include "game/career/achievements.h"
#include "game/career/bspec.h"
#include "game/career/car_history.h"
#include "gt2formats/car_wear.h"
#include "gt2formats/fuel_parts.h"
#include "game/career/career_state.h"
#include "game/career/championship.h"
#include "game/career/events.h"
#include "game/career/garage.h"
#include "game/career/machine_test.h"
#include "game/career/results.h"
#include "game/career/tuning.h"
#include "arcade_race.h"
#include "game_window.h"
#include "menu_race_setup.h"
#include "gt2formats/car_info.h"
#include "gt2formats/car_texture.h"
#include "gt2formats/course_data.h"
#include "gt2formats/exe_profile.h"
#include "gt2formats/gtmode_tables.h"
#include "gt2formats/special_paint.h"
#include "gt2formats/license_data.h"
#include "gt2formats/overlay_data.h"
#include "gt2formats/replay.h"
#include "gt2formats/replay_card.h"
#include "gt2vfs/disc_image.h"
#include "gt2vfs/gtfs.h"
#include "game/shell/race_field.h"
#include "game/shell/title_options.h"
#include "game/shell/title_screens.h"
#include "gt2formats/title_assets.h"
#include "game/shell/title_replay.h"
#include "gt2view/machine_test_views.h"
#include "gt2view/race_card_screens.h"
#include "gt2view/race_menu_views.h"
#include "gt2view/race_record_screens.h"
#include "gt2view/race_session_screens.h"
#include "after_race_view.h"
#include "card_page_view.h"
#include "pause_panel_view.h"
#include "gt2view/race_result_screens.h"
#include "gt2view/title_view.h"
#include "panel.h"
#include "settings_screen.h"

using namespace gt2;

namespace gt2game {

namespace {

// Everything the GT-mode menus prepare before the race overlay runs an event (ovl4 0x80013628 -> 0x80013108).
struct EventPlan {
    std::string name;
    RaceEvent event;
    career::SeriesBlock series{};
    career::SeriesStandings standings{};
    bool championship = false;
    career::PrizeBlock prizes{};
    std::vector<career::GridCar> grid;
    std::string firstCourse;
    std::array<uint8_t, kLicenseSettingsSize> settings{}; // 0x801C98A0: the event row's block, kept for the whole series
    std::array<uint8_t, 6> pointsTable{};
    int32_t resultIndex = 0;
    int32_t races = 1;
    bool dirt = false;
    // A dirt event's ghost opponent (game mode 11): the recorded opponent lap of the disc's dirt ghost file; empty = none.
    std::vector<uint8_t> ghostStream;
    std::optional<sim::CarParams> ghostParams;
    uint8_t ghostGridSlot = 1;
    uint8_t ghostTransmission = 0;
    uint32_t seed = 0;
    std::vector<uint8_t> scratch = std::vector<uint8_t>(0x400, 0);
};

const char* EntryText(int32_t entry) {
    static const char* const kEntry[] = {"", "no current car", "dirt tyres needed", "licence", "drive train", "aspiration", "racing modification rule", "power limit",
                                         "not in the car list", "series not won", "series not won"};
    return entry == 1 ? "admitted" : (entry <= -1 && entry >= -10) ? kEntry[-entry] : "refused";
}

// The entry check of the menus with the current car's tune sheet (0x800173E8 + 0x8001973C).
int32_t CheckEntry(const career::CareerData& data, const career::EventMenuData& menu, const career::EventInfoTable& infos, const career::CareerState& s,
                   const std::string& name, uint32_t& message, bool anyPower = false) {
    const career::GarageBlock& g = s.garage;
    if (g.currentCar < 0) return -1;
    auto sheet = std::make_unique<career::TuneSheet>();
    career::LoadCarSheet(*sheet, gt2::career::GarageCarAt(g, g.currentCar), data.tables);
    return career::EntryCheck(s, g, menu, infos, name, career::EntryCarStateOf(*sheet), message, anyPower);
}

// A dirt event's opponent: the disc's recording of its lap (GT2.VOL dirt/<region><letter>_<course>, the letter from the
// event code's last digit: DO30003 -> ac_). The file also holds the recorded car's slot; the event row supplies the car
// and its dirt tyres, which is what the event card shows and what the recording was set up with.
struct RallyGhost {
    std::optional<sim::CarParams> params;
    uint32_t carId = 0;
    uint8_t gridSlot = 1;
    uint8_t transmission = 0;
    std::vector<uint8_t> stream;
};

std::optional<RallyGhost> RallyGhostOf(const GtfsVolume& vol, const RaceEvent& event, uint32_t opponentCarId) {
    if (event.course.empty() || event.course == "none" || event.name.empty()) return std::nullopt;
    auto read = [&](char letter) -> std::optional<RallyGhost> {
        try {
            RallyGhost ghost;
            const auto replay = ReadDirtGhostFile(vol, letter, event.course, event.name, ghost.params);
            if (!replay) return std::nullopt;
            if (replay->GameMode() != 11 || replay->cars.empty()) {
                std::printf("rally ghost: %c_%s is game mode %u with %zu car(s), not a dirt event\n", letter, event.course.c_str(), replay->GameMode(), replay->cars.size());
                return std::nullopt;
            }
            ghost.carId = replay->cars[0].carId;
            ghost.gridSlot = replay->cars[0].gridSlot();
            ghost.transmission = replay->cars[0].transmission();
            ghost.stream = replay->stream;
            // The player starts on grid slot 0: a recording on the same box (or outside the six-slot grid) is not a
            // start this race can place.
            if (ghost.gridSlot == 0 || ghost.gridSlot >= kReplayCars) {
                std::printf("rally ghost: %c_%s grid slot %u (the player starts at 0); racing alone\n", letter, event.course.c_str(), ghost.gridSlot);
                return std::nullopt;
            }
            std::printf("rally ghost: %c_%s (car %s, %d frames)\n", letter, event.course.c_str(), UnpackCarId(ghost.carId).c_str(), ReplayStream::FromBytes(ghost.stream).Frames());
            return ghost;
        } catch (const std::exception& e) {
            std::printf("rally ghost: %c_%s: %s\n", letter, event.course.c_str(), e.what());
            return std::nullopt;
        }
    };
    const char last = event.name.back();
    if (last >= '1' && last <= '3') { // the event code's last digit names the ghost file's letter
        const char letter = char('a' + (last - '1'));
        if (auto ghost = read(letter)) {
            // The race builds the ghost from the event row, so the recording must be of that car.
            if (ghost->carId != opponentCarId) {
                std::printf("rally ghost: %c_%s records %s, the event opponent is %s; racing alone\n", letter, event.course.c_str(),
                            UnpackCarId(ghost->carId).c_str(), UnpackCarId(opponentCarId).c_str());
                return std::nullopt;
            }
            return ghost;
        }
    }
    // A renamed event / a modded row: only a recording of this event's opponent on the course.
    for (char letter : {'a', 'b', 'c'})
        if (auto ghost = read(letter); ghost && ghost->carId == opponentCarId) return ghost;
    return std::nullopt;
}

// The menus before the race (0x80013628): day + 1, the series (0x80018A84), the prizes (0x80018C8C, of race 1 of a
// series), then the race block (0x80013108: opponents, course, the car's race tyres 0x80018004).
std::unique_ptr<EventPlan> PrepareEvent(const DiscImage& disc, const GtfsVolume& vol, const career::CareerData& data, const career::EventMenuData& menu,
                                        career::CareerState& s, const std::string& name, uint32_t seed, bool demo = false) {
    using namespace gt2::career;
    auto plan = std::make_unique<EventPlan>();
    plan->name = name;
    plan->seed = seed;
    const int32_t row = data.race.FindEvent(name);
    if (row < 0) throw std::runtime_error("no event " + name + " in carparam/usa_gtmode_race.dat");
    if (MachineTestMode(menu, name) >= 0) throw std::runtime_error(name + " is a machine test (0x80012C6C), not an event race");
    plan->event = data.race.EventAt(size_t(row));
    const RaceEvent& event = plan->event;
    GarageBlock& g = s.garage;
    if (!demo && g.currentCar < 0) throw std::runtime_error("the career has no current car (buy one first)");
    std::printf("event %s (row %zu, menu index %d): course %s, %u lap(s), %zu opponent slot(s), licence %u, power limit %u, prizes %u/%u/%u/%u/%u/%u, prize cars %zu\n",
                event.name.c_str(), event.row, MenuEventIndex(menu, event.name), event.course.c_str(), event.Laps(), event.OpponentCount(), event.LicenceRequired(),
                event.powerLimit, event.prize[0], event.prize[1], event.prize[2], event.prize[3], event.prize[4], event.prize[5],
                size_t(std::count_if(event.prizeCars.begin(), event.prizeCars.end(), [](uint32_t id) { return id != 0; })));
    // The map's Demo (race path 3) shows the event without changing the career: no day, series, prizes or current car.
    if (!demo) {
        AdvanceDay(s);
        BuildSeries(plan->series, name, data, menu, seed);
        plan->championship = plan->series.count >= 2;
        const RaceEvent prizeEvent = data.race.EventAt(size_t(data.race.FindEvent(SeriesPrizeEvent(name))));
        auto purchaseSheet = std::make_unique<TuneSheet>();
        PreparePrizes(plan->prizes, prizeEvent, seed, data, *purchaseSheet, BuildScratch{plan->scratch.data()});
        if (plan->championship) {
            std::printf("championship %s: %d races, bonus %d cr, prize cars %d\n", SeriesBase(name).c_str(), plan->series.count, plan->prizes.bonus, plan->prizes.prizeCarCount);
            for (int32_t i = 0; i < plan->series.count; i++) std::printf("  race %d: %s, %u lap(s)\n", i + 1, plan->series.names[i], plan->series.laps[i]);
        }
    }
    plan->dirt = event.DirtTyresRequired() != 0; // 0x80019538: the rules' dirt bit -> a rally against a ghost (mode 11)
    uint32_t pick = seed;
    // The 30 Hz dirt recordings use the US slot even in events with a separate European model.
    const bool recorded = plan->dirt && !demo;
    const uint8_t language = recorded && EuropeanData(vol) ? uint8_t(1) : s.language;
    plan->grid = PickCareerGrid(data, event, language, pick, recorded ? 1 : size_t(RaceOpponentCount() + 1),
                                demo ? nullptr : &gt2::career::GarageCarAt(g, g.currentCar));
    if (!plan->dirt && RaceOpponentSource() != 1 && Gt4ModelSetInstalled()) { // ours: cars of the GT4 import among the rivals
        ModelSet models(gt4ModelSetRoot);
        const auto guests = GridGuests(data, language, [&](const std::string& id) { return vol.IsImportedGt4Car(id) && models.Has(id); });
        const int invited = InviteGuests(plan->grid, data, event, guests, seed * 2654435761u + 77, RaceOpponentSource() == 2, demo ? 0 : gt2::career::GarageCarAt(g, g.currentCar).modelId);
        std::printf("career: %d of %zu rivals are GT4 cars (%zu to choose from)\n", invited, plan->grid.size() - 1, guests.size());
    }
    if (recorded) {
        // Slot 0 becomes the player. The event supplies the rival for slot 1.
        const career::GridCar opponent = plan->grid.empty() ? career::GridCar{} : plan->grid[0];
        plan->grid.assign(1, career::GridCar{});
        if (opponent.carId && IdentifyDataset(vol).suffix == "aspec") {
            // Retail ghost inputs drift with A-Spec physics. Drive the event car with the CPU.
            plan->grid.push_back(opponent);
            std::printf("rally: A-Spec CPU opponent for %s on %s\n",event.name.c_str(),event.course.c_str());
        } else if (const std::optional<RallyGhost> ghost = RallyGhostOf(vol, event, opponent.carId)) {
            plan->grid.push_back(opponent);
            plan->ghostParams = ghost->params;
            plan->ghostStream = ghost->stream;
            plan->ghostGridSlot = ghost->gridSlot;
            plan->ghostTransmission = ghost->transmission;
        } else {
            std::printf("rally: no playable ghost for %s on %s; racing alone\n", event.name.c_str(), event.course.c_str());
        }
    }
    plan->standings.carCount = plan->grid.size();
    plan->firstCourse = EventCourse(menu, event, seed);
    if (!demo) {
        auto sheet = std::make_unique<TuneSheet>();
        PrepareRaceTyres(g, g.currentCar, plan->dirt, *sheet, data, BuildScratch{plan->scratch.data()}); // 0x80018004
        const career::GarageCar& player = gt2::career::GarageCarAt(g, g.currentCar);
        plan->grid[0].carId = player.modelId; // 0x80011000: the player's car in slot 0
        plan->grid[0].paint = char(player.paint), plan->grid[0].special = special::NumberOf(player.paint);
        plan->grid[0].config = player.config;
        plan->grid[0].config.flags = uint8_t(plan->grid[0].config.flags | 0x40);
        plan->grid[0].opponent = 0;
    }
    std::printf("grid (seed 0x%08X):\n", seed);
    for (size_t i = 0; i < plan->grid.size(); i++)
        std::printf("  slot %zu %-6s paint '%c'%s  %s\n", i, UnpackCarId(plan->grid[i].carId).c_str(), plan->grid[i].paint ? plan->grid[i].paint : '?',
                    i == 0 && !demo ? "  (player)" : "", i == 0 && !demo ? "" : ("opponent " + std::to_string(plan->grid[i].opponent)).c_str());
    std::copy(event.settings.begin(), event.settings.end(), plan->settings.begin());
    const GuestImage overlay = LoadOverlayImage(disc, kRaceOverlayIndex);
    for (uint32_t i = 0; i < 6; i++) plan->pointsTable[i] = overlay.Get<uint8_t>(0x8002F4CCu + i);
    plan->resultIndex = MenuEventIndex(menu, event.name);
    plan->races = plan->championship ? plan->series.count : 1;
    return plan;
}

// 0x80017A28 between the races: course 0x8005E590(series id), laps, name 0x8005E548.
std::string RaceCourse(const GtfsVolume& vol, const EventPlan& p, int32_t race) { return race == 0 ? p.firstCourse : CourseNameOfId(vol, p.series.courseId[race]); }
uint8_t RaceLaps(const EventPlan& p, int32_t race) { return race == 0 ? p.event.Laps() : uint8_t(p.series.laps[race]); }
// The event's laps (0 = the fallback) times the PC option (pc_overlay CareerLapsMultiplier), clamped 1..98.
uint8_t EffectiveLaps(const EventPlan& p, int32_t race, uint8_t fallback) {
    return uint8_t(gt2::shell::MultipliedLaps(RaceLaps(p, race) ? RaceLaps(p, race) : fallback, CareerLapsMultiplier()));
}

uint32_t PaintIndexOf(const career::CareerData& data, uint32_t carId, uint32_t paint) { // 0x80018350
    const CarInfoRecord* r = data.cars.Find(carId);
    return r ? r->ShownPaint(paint) : 0;
}

// Display names for the panels: the .crsinfo entry's course name, the .carinfoa name of a car.
// The race's wear on the player's car (gt2formats/car_wear.h), with the repairs at its pit stops, which are paid here.
// Returns what the driver should know.
std::vector<std::string> WearCar(career::CareerState& state, career::GarageCar& car, const CarParamTables& tables, double km, const std::vector<RaceViewResult::Repair>& repairs, const DriveLog& drive, int powerCap) {
    std::vector<std::string> lines;
    bool crackedDiscs = false;
    const auto start = PitCarOf(state, car, tables, powerCap);
    if (km <= 0 || !start) return lines;
    wear::PitCrew crew(*start);
    auto trim = drive.trims.begin();
    auto heat = drive.heats.begin();
    const auto trimsTo = [&](double to) {
        for (;;) { // in the order they came
            const double turned = trim != drive.trims.end() ? trim->km : 1e9, cooked = heat != drive.heats.end() ? heat->km : 1e9;
            if (std::min(turned, cooked) > to) break;
            if (turned <= cooked) crew.Trim(trim->trim, trim->km), ++trim;
            else crew.Overheated(heat->seconds, heat->km), ++heat;
        }
    };
    for (const auto& repair : repairs) trimsTo(repair.km), crew.Repair(repair.parts, repair.km);
    trimsTo(km);
    wear::Causes causes;
    const wear::Wear before = wear::Of(car.config);
    const uint32_t seed = uint32_t(state.record.days) * 2654435761u ^ uint32_t(car.config.word7E) * 40503u ^ uint32_t(career::history::Of(car).size()) << 20;
    const wear::Wear worn = crew.At(km, &causes), after = drive.road.live ? wear::Settled(before, worn, drive.road, seed) : wear::Settled(before, worn, start->parts, km, seed);
    wear::Put(car.config, after);
    std::printf("wear: %.1f km, oil %.0f%%, engine %.0f%%, turbo %.0f%%, clutch %.0f%% used\n", km, after.oil * 100, after.engine * 100, after.turbo * 100, after.clutch * 100);
    if (crew.Cost()) {
        state.garage.money = std::max<int64_t>(0, int64_t(state.garage.money) - crew.Cost());
        lines.push_back("Repairs in the pits, $" + std::to_string(crew.Cost()));
    }
    if (start->parts.backyard & backyard::Bit(backyard::kDrilled) && backyard::DiscsCrack(km, uint32_t(state.record.days) * 40503u ^ uint32_t(car.config.word7E) * 2654435761u ^ uint32_t(career::history::Of(car).size()) << 12)) {
        backyard::Fit(tables, car.config, backyard::kDrilled, false);
        state.garage.money = std::max<int64_t>(0, int64_t(state.garage.money) - backyard::kDiscsPrice);
        crackedDiscs = true;
        lines.push_back("The drilled brake discs cracked. Plain ones from the scrapyard, $" + std::to_string(backyard::kDiscsPrice) + ".");
    }
    for (const wear::Fault& f : wear::FaultsOf(after, start->parts)) {
        const auto old = wear::FaultsOf(before, start->parts);
        const bool known = std::ranges::any_of(old, [&](const wear::Fault& o) { return o.kind == f.kind; });
        if (known && f.kind == wear::kBlanked) continue; // he put it there himself
        lines.push_back(std::string(known ? "" : "NEW FAULT: ") + f.name + ". " + f.cure);
    }
    const bool fresh = drive.freshTyresKm >= 0;
    chassis::Wear rolled = chassis::After(start->chassis, start->kit, km, fresh ? std::max(0.0, km - drive.freshTyresKm) : km, fresh, drive.tyreStress);
    if (crackedDiscs) rolled.discs = 0;
    if (drive.moneyShifts + drive.reverses > 0 && start->kit.Has(chassis::kGearbox)) { // gear_guard.h
        rolled.more[chassis::kGearbox] = std::min(1.0, rolled.more[chassis::kGearbox] + drive.moneyShifts * chassis::kMoneyShift + drive.reverses * chassis::kReverse);
        lines.push_back(std::string(drive.moneyShifts ? "MONEY SHIFT" : "REVERSE AT SPEED") + ": the gearbox is " + std::to_string(int(std::lround(rolled.more[chassis::kGearbox] * 100))) + "% worn. The Workshop rebuilds it.");
    }
    career::history::KeepChassis(car, rolled, state.record.days);
    std::printf("wear: tyres %.0f%% front, %.0f%% rear, pads %.0f%%, discs %.0f%% used\n", rolled.front * 100, rolled.rear * 100, rolled.pads * 100, rolled.discs * 100);
    for (const auto& n : chassis::NotesOf(rolled, start->kit.diesel)) {
        const auto old = chassis::NotesOf(start->chassis, start->kit.diesel);
        lines.push_back((std::ranges::find(old, n.kind, &chassis::Note::kind) != old.end() ? "" : "NEW FAULT: ") + n.title + ". " + n.cure);
    }
    if (auto loose = career::history::LooseNow(tables, car); !loose.empty()) {
        for (auto& l : loose)
            if (l.trouble < backyard::kTroubles) lines.push_back(std::string(l.known ? "" : "THOSE 3 BOLTS: ") + backyard::kTrouble[l.trouble].name + ". Backyard Mods, $" + std::to_string(backyard::kPutRight) + "."), l.known = true;
        career::history::KeepLoose(car, loose, state.record.days);
    }
    if (const char* note = after.oil > .8 ? "The oil is worn. The Workshop changes it."
               : causes.backyard && after.engine > .5 ? "The backyard mods are killing the engine. The Workshop rebuilds it."
               : causes.backyard && start->parts.Turbo() && after.turbo > .5 ? "The backyard mods are killing the turbo. The Workshop rebuilds it."
               : causes.backyard && (causes.heat || causes.knock) ? "The engine overheated. Blame the backyard mods."
               : causes.heat ? "The engine overheated and wore down. Go down to the Normal map when it gets hot."
               : causes.knock ? "The engine knocked. It wears faster: less ignition or boost."
               : causes.lean  ? "The mixture hurts the engine. Correct the fuel map on the dyno."
               : causes.clutch ? "The clutch slipped and wore down."
               : causes.smoke && after.engine > .5 ? "The smoke map wore the engine down. The Workshop rebuilds it."
               : causes.smoke && start->parts.Turbo() && after.turbo > .5 ? "The smoke map wore the turbo down. The Workshop rebuilds it."
               : causes.backyard ? "The backyard mods wear the engine and the turbo faster. It was cheap, though."
               : after.engine > .5 && after.engine <= wear::kLowOilPressure ? "The engine is tired. The Workshop rebuilds it." : nullptr) lines.push_back(note);
    return lines;
}

std::string CourseDisplayName(const GtfsVolume& vol, const RaceData& rd) {
    const CourseInfoTable info = ParseCourseInfo(vol.Read(".crsinfo"));
    if (rd.courseIndex >= 0 && size_t(rd.courseIndex) < info.entries.size() && !info.entries[size_t(rd.courseIndex)].name.empty())
        return info.entries[size_t(rd.courseIndex)].name;
    return rd.trackName;
}
std::string CarName(const career::CareerData& data, uint32_t carId) {
    const CarInfoRecord* r = data.cars.Find(carId);
    // rawName keeps the leading 0x7F of a racing-modified body's name: the race font's [R] glyph.
    std::string name = r ? r->ShownRaw() : UnpackCarId(carId);
    for (char& c : name)
        if (uint8_t(c) >= 0x80) c = 'e'; // the .carinfoa's Latin-1 accents (Protege) are not in the menu font's 8-bit map
    return name;
}

// The race data of race `race`: the course with the event's settings block, the grid's cars.
void BuildEventRace(const DiscImage& disc, const GtfsVolume& vol, const career::CareerData& data, const EventPlan& p, int32_t race, RaceData& out) {
    DataOptions options;
    sim::ShellState shell = sim::EventRaceShell(p.settings[0], gt2::pc::simulationDamage);
    if (p.dirt) shell.gameMode = 11; // a dirt event's race block: mode 11 (the ghost's own recording says 11)
    options.shell = &shell;
    options.eventSettings = &p.settings;
    options.tyreWearScale = CareerTyreWearScale();
    LoadRaceTrack(disc, vol, RaceCourse(vol, p, race), options, out);
    out.simulationEvent = true;
    // The race overlay's "Start Race" (0x800178B0 -> 0x8001710C(loop, 1, 2)) runs every event race in game mode 2 (race block
    // + 0xA): the AI catch-up of 0x8003EBF0 by the event row's settings (0x8003C12C -> 0x80041E4C, enabled in modes 2 / 4 / 0xC),
    // the rear-view mirror (0x800294D4: mode != 0). Captured: CBM0001 race block + 0xA = 2 (work/re/testrun/ev_race.bin.setup;
    // `--frames-compare` of that capture's race in mode 2: 1630 frames, 0 differ). The PC "CPU Handicap" option gates the catch-up.
    out.catchUpEnabled = AiCatchUpEnabled(); // recorded into the race's replay
    out.constants.catchUp = sim::CatchUpFromSettings(p.settings, out.catchUpEnabled);
    out.cpuVariationEnabled = gt2::shell::CpuVariationForMode(out.constants.gameMode, true);
    out.constants.cpuVariation.enabled = out.cpuVariationEnabled;
    out.constants.cpuVariation.level = uint8_t(cpuLevel);
    out.constants.cpuVariation.apexLine = true;
    out.constants.yellowFlags = gt2::shell::CpuVariationForMode(out.constants.gameMode, yellowFlags);
    out.constants.tyreHeat = gt2::shell::CpuVariationForMode(out.constants.gameMode, tyreHeat);
    out.constants.kickdown = out.constants.lockUps = gt2::shell::CpuVariationForMode(out.constants.gameMode, true);
    for (const career::GridCar& car : p.grid) AddCarRecord(vol, data.tables, car.carId, car.config, PaintIndexOf(data, car.carId, special::With(uint8_t(car.paint), car.special)), out);
    if (p.dirt && p.grid.size() == 2 && p.ghostStream.empty()) {
        out.gridSlots = {0, 1};
        out.entryKinds = {sim::kEntryPlayer1, sim::kEntryAi};
    } else if (p.dirt && p.grid.size() == 2) { // car 1: the recorded opponent (entry kind 2, no contact), starting from its grid slot
        out.gridSlots = {0, p.ghostGridSlot}; // the player's slot and the recorded opponent's: they must not share a grid box
        out.entryKinds = {sim::kEntryPlayer1, sim::kEntryGhost};
        out.transmissions = {0, p.ghostTransmission};
        if (p.ghostParams) out.params[1] = *p.ghostParams;
        out.ghostStream = p.ghostStream;
        out.shell.pedalTable = PedalTable(disc); // the recorded frames' pedals (gt2formats/replay.h PadOfFrame)
    }
    // ovl4 0x80013108, the six-car path: entry i = 0x80012F7C(block + 0x5C + i * 0xD0, grid slot 5 - i) {+0x8C 1, +0x8D 5 - i,
    // +0x8E 1, +0x8F 0}; then 0x80011000(block, 0, -1, 3, ..) makes entry 0 the player (kind 3, the grid slot kept): the player
    // starts last (captured: CBM0001 race block entries 01050300 / 00040100 .. 00000100). A dirt event's two entries are set
    // above instead (the recorded opponent at its own grid slot, 0x80019BF0's ghost file).
    if (!p.dirt && p.grid.size() >= 6) {
        out.gridSlots.clear(); // the kinds (player 3, AI 1) are RaceData's defaults; +0x8F the transmission of --manual / the keys
        for (size_t i = 0; i < p.grid.size(); i++) out.gridSlots.push_back(uint8_t(p.grid.size() - 1 - i));
    }
}

struct EventRaceOutcome {
    bool finished = false;
    int32_t position = 0;       // the player's finishing position (0x801D5DE8), 0 = did not finish
    int32_t orderPosition = 0;  // the player's place in the race order at the end
    std::vector<int32_t> positions; // all cars at the player's finish
    int steps = 0;
};

// One race of an event on the ported simulation, headless (the player's entry driven by the AI).
EventRaceOutcome RunHeadlessRace(const RaceData& race, size_t carCount, RaceOptions raceOptions, double seconds) {
    raceOptions.aiPlayer = true; // headless: the player's entry is driven by the AI (class 2)
    sim::RaceSim raceSim;
    SetupRace(raceSim, race, carCount, raceOptions);
    ShellLog log;
    log.quiet = true;
    log.Attach(raceSim);
    std::vector<sim::PadRecord> pads(carCount);
    EventRaceOutcome r;
    for (; r.steps < int(seconds * 30); r.steps++) {
        raceSim.Step(pads.data());
        bool allFinished = true;
        for (size_t car = 0; car < carCount; car++) allFinished &= raceSim.CarAt(car).body.finishFlag != 0;
        if (allFinished || raceSim.RaceTaskOver()) break;
    }
    PrintStandings(raceSim, log, race.carIds);
    r.position = raceSim.Shell().State().finishPosition;
    r.finished = r.position > 0;
    for (size_t i = 0; i < carCount; i++)
        if (raceSim.RaceOrder()[i] == 0) r.orderPosition = int32_t(i + 1);
    r.positions = log.positionsAtPlayerFinish;
    return r;
}

// The results of race `race` (0x80059A7C for a single event; 0x80013824 + 0x8005E67C points and 0x80059704 for a
// championship race); returns the lines of the result panel (also printed). `shown` (optional) receives the outcome
// for the post-race views (unset for a championship race the player did not finish).
std::vector<std::string> ApplyEventRace(EventPlan& p, career::CareerState& s, int32_t race, const EventRaceOutcome& r, uint32_t clock,
                                        std::optional<career::RaceOutcome>* shown = nullptr) {
    using namespace gt2::career;
    std::vector<std::string> lines;
    char text[200];
    GarageBlock& g = s.garage;
    if (!p.championship) {
        int32_t position = r.position;
        if (position == 0) {
            position = r.orderPosition;
            std::printf("the player did not finish in %d steps: position %d from the race order\n", r.steps, position);
        }
        const RaceOutcome outcome = ApplyRaceResult(s.record, g, p.prizes, position, p.resultIndex, clock); // 0x80059A7C
        if (shown) *shown = outcome;
        std::snprintf(text, sizeof text, "result: position %d, prize %d cr%s; result entry %d = %d", outcome.position, outcome.prize,
                      outcome.prizeCar >= 0 ? (std::string(", prize car ") + UnpackCarId(p.prizes.prizeCars[outcome.prizeCar].carId) + (outcome.prizeCarAdded ? " added" : " (garage full)")).c_str() : "",
                      p.resultIndex, ResultAt(s.record, p.resultIndex));
        std::printf("%s\n", text);
        std::snprintf(text, sizeof text, "Position  %d", outcome.position);
        lines.push_back(text);
        std::snprintf(text, sizeof text, "Prize  %s cr", MenuThousands(uint32_t(outcome.prize)).c_str());
        lines.push_back(text);
        if (outcome.prizeCar >= 0)
            lines.push_back("Prize car  " + UnpackCarId(p.prizes.prizeCars[outcome.prizeCar].carId) + (outcome.prizeCarAdded ? "" : " (garage full)"));
        return lines;
    }
    // Championship race: the points at the player's finish (0x80013824 + 0x8005E67C) and the per-race payout
    // 0x80059704 when the player finished (0x80017200: 0x801D5E88 > 0).
    if (r.position > 0) {
        SetRacePoints(p.standings, r.positions, p.pointsTable);
        AddRacePoints(p.standings);
        const RaceOutcome outcome = ApplyChampionshipRace(s.record, g, p.prizes, r.position);
        if (shown) *shown = outcome;
        std::printf("race %d: position %d, prize %d cr\n", race + 1, outcome.position, outcome.prize);
        std::snprintf(text, sizeof text, "Race %d of %d  -  position %d", race + 1, p.races, outcome.position);
        lines.push_back(text);
        std::snprintf(text, sizeof text, "Prize  %s cr", MenuThousands(uint32_t(outcome.prize)).c_str());
        lines.push_back(text);
    } else {
        std::fill(std::begin(p.standings.pointsRace), std::end(p.standings.pointsRace), int8_t(0));
        std::printf("race %d: the player did not finish (no points, no prize)\n", race + 1);
        lines.push_back("Did not finish: no points, no prize");
    }
    std::printf("points:");
    std::string points = "Points ";
    for (size_t car = 0; car < p.grid.size(); car++) {
        std::printf(" %s %d (+%d)%s", UnpackCarId(p.grid[car].carId).c_str(), p.standings.pointsTotal[car], p.standings.pointsRace[car], car == 0 ? " [player]" : "");
        points += " " + std::to_string(p.standings.pointsTotal[car]);
    }
    std::printf("\n");
    if (p.grid.size() <= 6) lines.push_back(points + "  (you first)");
    else lines.push_back("Your championship points  " + std::to_string(p.standings.pointsTotal[0]));
    p.series.race = int16_t(race + 1);
    return lines;
}

// After the last race of a championship: 0x80017A28 -> 0x8005E6B0 order, result entry, 0x80059800 for a champion.
std::vector<std::string> FinishEvent(EventPlan& p, career::CareerState& s, const career::EventMenuData& menu, uint32_t clock,
                                     career::ChampionshipEnd* shown = nullptr) {
    using namespace gt2::career;
    std::vector<std::string> lines;
    if (!p.championship) return lines;
    const std::string prefix = p.name.substr(0, std::min<size_t>(3, p.name.size()));
    const bool gtw = prefix == menu.prefixes[2]; // 0x8001859C -> 0x801D5DDC
    const ChampionshipEnd end = FinishChampionship(s, p.standings, p.prizes, p.resultIndex, gtw, clock);
    if (shown) *shown = end;
    char text[200];
    std::printf("championship result: place %d%s; result entry %d = %d", end.place, end.champion ? " (champion)" : "", p.resultIndex, ResultAt(s.record, p.resultIndex));
    if (end.champion)
        std::printf("; bonus %d cr%s", end.prize.prize,
                    end.prize.prizeCar >= 0 ? (std::string(", prize car ") + UnpackCarId(p.prizes.prizeCars[end.prize.prizeCar].carId) + (end.prize.prizeCarAdded ? " added" : " (garage full)")).c_str() : "");
    std::printf("\n");
    std::snprintf(text, sizeof text, "Championship place  %d%s", end.place, end.champion ? " - CHAMPION" : "");
    lines.push_back(text);
    if (end.champion) {
        std::snprintf(text, sizeof text, "Bonus  %s cr", MenuThousands(uint32_t(end.prize.prize)).c_str());
        lines.push_back(text);
        if (end.prize.prizeCar >= 0)
            lines.push_back("Prize car  " + UnpackCarId(p.prizes.prizeCars[end.prize.prizeCar].carId) + (end.prize.prizeCarAdded ? "" : " (garage full)"));
    }
    return lines;
}

// The whole event headless on `s` (the player's entry driven by the AI).
int RunEventHeadless(const DiscImage& disc, const GtfsVolume& vol, const career::CareerData& data, const career::EventMenuData& menu, career::CareerState& s,
                     const std::string& name, uint32_t seed, RaceOptions raceOptions, double seconds) {
    std::unique_ptr<EventPlan> plan = PrepareEvent(disc, vol, data, menu, s, name, seed);
    uint32_t clock = seed; // the VSync counter the result routines read (here: seed + race steps)
    for (int32_t race = 0; race < plan->races; race++) {
        if (plan->championship) std::printf("--- race %d of %d: %s\n", race + 1, plan->races, plan->series.names[race]);
        career::AddRaceEntry(s.record); // 0x80017500: every race of the event is a race session started
        RaceData rd;
        BuildEventRace(disc, vol, data, *plan, race, rd);
        RaceOptions ro = raceOptions;
        ro.laps = EffectiveLaps(*plan, race, ro.laps);
        ApplyIntroHold(disc, rd, ro); // 0x800299D8: the intro music raises the start hold (the live race does this too)
        std::printf("%s: %d m, %u lap(s), %zu car(s)%s\n", rd.trackName.c_str(), rd.track.lengthMetres, ro.laps, plan->grid.size(),
                    plan->settings[0] ? (", rolling start at " + std::to_string(plan->settings[0]) + " km/h").c_str() : "");
        const EventRaceOutcome r = RunHeadlessRace(rd, plan->grid.size(), ro, seconds);
        clock += uint32_t(r.steps);
        ApplyEventRace(*plan, s, race, r, clock);
    }
    FinishEvent(*plan, s, menu, clock);
    return 0;
}

// A panel alone (no race behind it) until Enter / Esc.
[[maybe_unused]] bool ShowPanel(GameWindow& window, Panels& panels, const Panels::Menu& menu, bool autoAdvance) {
    int frames = 0;
    window.Renderer().clearColor[0] = window.Renderer().clearColor[1] = window.Renderer().clearColor[2] = 0.0f;
    panels.Upload();
    while (window.BeginFrame()) {
        if (window.Pressed(gt2::keys::kReturn) || window.Pressed(gt2::keys::kEscape) || (autoAdvance && ++frames >= 60)) return true;
        std::vector<gt2view::DrawItem> items;
        panels.Clear();
        panels.DrawMenu(menu, 70);
        panels.Append(window.Renderer().AspectRatio(), items);
        window.EndFrame(items);
    }
    return false;
}

// The pad words of the race overlay's views (0x80083998's copy: pressed since the last read, auto-repeat pulses) from
// the keyboard / script, for the licence record screens (see career_race.h for the keys).
class RecordScreenPad {
public:
    MenuListPad Read(const GameWindow& window) {
        namespace pb = menu_list_pad;
        static const std::pair<int, uint32_t> kKeys[] = {
            {gt2::keys::kUp, pb::kUp}, {gt2::keys::kDown, pb::kDown}, {gt2::keys::kLeft, pb::kLeft}, {gt2::keys::kRight, pb::kRight}, {gt2::keys::kReturn, pb::kCross}, {gt2::keys::kSpace, pb::kCircle},
            {gt2::keys::kBack, pb::kTriangle}, {gt2::keys::kDelete, pb::kSquare}, {'Q', pb::kL1}, {gt2::keys::kPageUp, pb::kL1}, {'W', pb::kR1}, {gt2::keys::kPageDown, pb::kR1},
            {gt2::keys::kHome, pb::kStart}, {gt2::keys::kTab, pb::kSelect}, {'S', pb::kStart}};
        MenuListPad pad;
        for (const auto& [key, bit] : kKeys) {
            if (window.Held(key)) pad.held |= bit;
            if (window.Pressed(key)) pad.pressed |= bit;
        }
        constexpr uint32_t kRepeating = pb::kUp | pb::kDown | pb::kLeft | pb::kRight | pb::kL1 | pb::kR1 | pb::kTriangle | pb::kSquare;
        const uint32_t held = pad.held & kRepeating;
        if (held && held == (previous_ & held)) {
            if (++timer_ >= 20 && (timer_ - 20) % 5 == 0) pad.repeat = held;
        } else {
            timer_ = 0;
        }
        previous_ = pad.held;
        return pad;
    }

private:
    uint32_t previous_ = 0;
    int timer_ = 0;
};

// One modal frame of a race-overlay screen (black around the 352 x 480 frame).
void PresentRecordFrame(GameWindow& window, Panels& panels, std::vector<MenuPrim> prims) {
    std::vector<gt2view::DrawItem> items;
    panels.Clear();
    panels.FullScreen(std::move(prims), Panels::Screen::kLicence);
    panels.Append(window.Renderer().AspectRatio(), items);
    window.EndFrame(items);
}

// The lap entry the race shell keeps of a passed licence test (0x801D5E90: the time as lap 1; our race view hands over
// the time only - the splits and the max-speed readout are not available here, so they stay "none" / 0).
career::TimeRecord LicenceLapRecord(uint32_t time) {
    career::TimeRecord t;
    career::InitTimeRecord(t);
    t.time[0] = int32_t(time);
    return t;
}

// SAVE GAME (view 0x8005B588: setup 0x80072F9C(0) = the executable's card manager in save mode, update 0x800728F0, draw
// 0x80072B78; left with sound 3 when 0x801C90C4 names the next view): the title's port of that manager (game/shell
// CardManager) on the cards of the options, drawn with the title's VRAM on the panel rows (the header is the title's;
// the race overlay's own header 0x80047024 "SAVE GAME" is not composed with it). Returns true when the career was written.
bool RunSaveGameScreen(GameWindow& window, Panels& panels, const DiscImage& disc, const GtfsVolume& vol, career::CareerState& state, const std::string& card1,
                       const std::string& card2) {
    const TitleAssets assets = TitleAssets::Load(disc, vol).SimLayoutScreens();
    gt2view::TitleView view(window.Renderer(), gt2view::PanelView::kRowBase);
    view.UploadVram(assets.vram);
    shell::CardManager card(assets, shell::CardManager::kSaveGame, state, {shell::CardSlot{card1}, shell::CardSlot{card2}});
    RecordScreenPad input;
    CardPageView picture;
    bool saved = false;
    while (window.BeginFrame()) {
        MenuListPad pad = input.Read(window);
        if (window.Pressed(gt2::keys::kEscape)) pad.pressed |= menu_list_pad::kTriangle;
        const bool running = card.Update(&pad);
        panels.Sounds(card.sounds);
        panels.SoundFrame();
        for (const std::string& line : card.log) std::printf("save game: %s\n", line.c_str());
        card.log.clear();
        saved = saved || card.Saved();
        if (!running) break;
        std::vector<gt2view::DrawItem> items;
        if (PausePanelView::Used(VrMode())) picture.Append(window.Renderer(), items, card.Page());
        else view.Build(card.Frame(), TitleAssets::kScreenWidth, window.Renderer().AspectRatio(), items);
        window.EndFrame(items);
    }
    panels.Upload(); // the panel rows held the title's VRAM
    std::printf("save game: %s (f%d)\n", saved ? "the career was written to the card" : "not saved", window.Field());
    return saved;
}

// SAVE REPLAY (view 0x8005B51C: init 0x8005019C -> EXE 0x80072E7C, the card manager in mode 0 with the replay packed by
// 0x800724F8 = 0x80069948 and described; update 0x800501BC, draw 0x8005021C; gt2view/race_card_screens.h), pushed by the licence
// menu's row 4 (code -2, 0x8004EEB0; + 0x80050494 the manager's fonts) / the event menu's row 3 (0x80058108) / the post-race
// menu's "Save Replay ..." (0x8004A0BC); the manager's exit goes back (2) to the menu. The payload as RAM holds it then: the race
// block and slots 0x801D585C (0x58C: ours the race block and slots, the rest zero), the player's parameter record 0x801DE8BA,
// the results record 0x801D5E88 and the stream object 0x801D5F84. Drawn on the menu's assets (`screen`); the cards of the
// options. Returns true when the replay was written. The view manager of the original (0x800483A4 push, 0x800483D8 pop, 16 fields
// each with both views drawn shifted): `menu` (lent by the caller: the licence / event menu, the post-race menu) slides out as the
// card view slides in; at the manager's exit `resetup` (the menu's setup(1)) runs and the card view slides out as the menu comes
// back; `carId` / `paint` = the menu's 3D car (0x80048754) when it has one.
struct LentMenu {
    screens::PostRaceView* view = nullptr;
    std::function<void()> resetup;
    uint32_t carId = 0;
    int paint = 0;
};
bool RunSaveReplayScreen(GameWindow& window, Panels& panels, const DiscImage& disc, const GtfsVolume& vol, Panels::Screen screen, const ReplayFile& replay,
                         const sim::CarParams& params, const sim::PlayerResults& results, const std::string& card1, const std::string& card2,
                         const std::array<uint8_t, 0x10>* raceTail = nullptr, const LentMenu& menu = {}) {
    const RaceMenuAssets& a = panels.MenuAssets(screen);
    const TitleAssets cardAssets = screens::RaceCardAssets(a, TitleAssets::Load(disc, vol));
    const shell::ReplayRowText text = shell::ReplayRowText::Load(vol, cardAssets);
    ReplayPayload payload = PayloadOfReplay(replay, std::span<const uint8_t>(reinterpret_cast<const uint8_t*>(&params), sizeof params),
                                            std::span<const uint8_t>(reinterpret_cast<const uint8_t*>(&results), sizeof results));
    if (raceTail) std::copy(raceTail->begin(), raceTail->end(), payload.race.begin() + 0x57C); // 0x801D5DD8..0x801D5DE7
    auto view = std::make_unique<screens::CardView>(a, cardAssets, text, screens::CardView::kSaveReplayView,
                                                    std::array<shell::CardSlot, 2>{shell::CardSlot{card1}, shell::CardSlot{card2}});
    view->Manager().SetSaveData(PackReplayPayload(payload), ReplayDescription(payload));
    screens::CardView* card = view.get();
    const std::string title = card->Title();
    CardPageView picture;
    screens::SessionViewStack stack; // the view manager: the card view enters (16 fields) like a pushed view
    if (menu.view) {
        stack.Start(std::make_unique<screens::BorrowedView>(*menu.view), false);
        stack.Push(std::move(view));
    } else {
        stack.Start(std::move(view), true);
    }
    bool leaving = false; // the card view's exit: the pop's transition back to the menu
    float clear[3];
    std::copy(std::begin(window.Renderer().clearColor), std::end(window.Renderer().clearColor), clear);
    window.Renderer().clearColor[0] = window.Renderer().clearColor[1] = window.Renderer().clearColor[2] = 0.0f;
    RecordScreenPad input;
    bool saved = false;
    std::printf("save replay: f%d (%zu payload bytes)\n", window.Field(), PackReplayPayload(payload).size());
    while (window.BeginFrame()) {
        MenuListPad pad = input.Read(window);
        if (window.Pressed(gt2::keys::kEscape)) pad.pressed |= menu_list_pad::kTriangle;
        const int r = stack.Update(&pad);
        if (!leaving) {
            panels.Sounds(card->sounds);
            for (const std::string& line : card->Manager().log) std::printf("save replay: %s\n", line.c_str());
            card->Manager().log.clear();
            saved = saved || card->Manager().Saved();
        } else if (stack.Top()) {
            panels.Sounds(stack.Top()->sounds);
        }
        panels.SoundFrame();
        if (!leaving && r == 2) {
            if (!menu.view) break;
            if (menu.resetup) menu.resetup(); // 0x800483D8: the view below's setup(1)
            stack.Pop();
            leaving = true;
        }
        if (leaving && stack.Transition() == 0) break;
        std::vector<gt2view::DrawItem> items;
        panels.Clear();
        if (PausePanelView::Used(VrMode())) {
            shell::CardPage page; // while it leaves: the title alone
            if (!leaving) page = card->Manager().Page();
            page.title = title;
            picture.Append(window.Renderer(), items, page);
            window.EndFrame(items);
            continue;
        }
        size_t modelAt = 0;
        std::optional<screens::PostRaceModel> model;
        std::vector<MenuPrim> frame = stack.Frame(a, modelAt, model);
        if (model && menu.carId != 0) panels.FullScreenModel(std::move(frame), screen, modelAt, model, menu.carId, menu.paint);
        else panels.FullScreen(std::move(frame), screen);
        panels.Append(window.Renderer().AspectRatio(), items);
        window.EndFrame(items);
    }
    std::copy(clear, clear + 3, window.Renderer().clearColor);
    std::printf("save replay: %s (f%d)\n", saved ? "the replay was written to the card" : "not saved", window.Field());
    return saved;
}

// The race block of a GT-mode race as the menus leave it in RAM (what Save Replay packs from 0x801D585C), over the one
// BuildReplayFile writes: + 1 .. + 7 = the career's option bytes + 2 .. + 8 (car damage, laps, tyre damage, 2P car damage, 2P
// laps, handicap, slow car boost - the menus' copies, menus_gtmode.md 10.3; + 4 is career + 5, not BuildReplayFile's 1). Both
// captured blocks (licence B-1 and event CBM0001 on work/memcards/gt2_save_1car.mcd) hold 00 02 01 00 02 00 01 there = that career.
void MenuRaceBlock(ReplayFile& f, const career::CareerState& s) {
    const bool damage = f.SimulationDamage();
    const uint8_t* career = reinterpret_cast<const uint8_t*>(&s);
    for (size_t k = 1; k <= 7; k++) f.raceBlock[k] = career[k + 1];
    f.SetSimulationDamage(damage);
}

// Race block + 0x44 (0x801D58A0, 16 bytes): the sponsor category the menus copy from the event / licence test row + 0x94 (ovl4
// 0x80010078 and the event setups: strcpy of the row's name pool string, race block cleared before; + 9 = 1). Captured: LJB00
// "0", LJB06 / CBM0001 "General01", GT30501 "0", the attract's MSC0002 "General02".
void SetSponsorCategory(ReplayFile& f, const std::string& category) {
    std::fill(f.raceBlock.begin() + 0x44, f.raceBlock.begin() + 0x54, uint8_t(0));
    for (size_t k = 0; k < category.size() && k < 15; k++) f.raceBlock[0x44 + k] = uint8_t(category[k]);
}

// 0x800275E8's category of a race block: + 0x44 when + 9 != 0, else "General01" (0x8002F1B8).
std::string SponsorCategoryOf(const ReplayFile& f) {
    if (f.raceBlock[9] == 0) return "General01";
    std::string c;
    for (size_t k = 0x44; k < 0x54 && f.raceBlock[k] != 0; k++) c.push_back(char(f.raceBlock[k]));
    return c;
}

// Race block + 0x57C .. + 0x58B (0x801D5DD8..) as the menus leave it: s16 result index, u8 + 0x580 the GTW flag (0x8001859C),
// s16 + 0x582 player / + 0x584 garage slot (0x801D5DDE / 0x801D5DE0), s16 + 0x586 = the event info's power limit (0x800194FC:
// info + 0x1E), u32 + 0x588 flags: bit 0 = !(info + 0x1C & 1) (0x80019578), bits 1..2 = info + 0x1C bits 7..8 when 1 or 2
// (0x800195BC), bit 3 = the garage car's + 0x98 bit 14 (the race overlay's entry 0x80011F64). A licence test (ovl4 0x80010078):
// - 1, -1, -1, flags 1. Captured: LJB00 / LJB06 "ffff0000 0000ffff ffff0000 01000000", CBM0001 "16000000 00000000 00000000
// 01000000", GT30501 "77000000 00000000 01005802 01000000" (work/re/*/ram*.bin, card_b1_replay.mcd).
std::array<uint8_t, 0x10> LicenceRaceTail() {
    return {0xFF, 0xFF, 0, 0, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0, 0, 1, 0, 0, 0};
}
std::array<uint8_t, 0x10> EventRaceTail(int32_t resultIndex, bool gtw, int16_t garageSlot, const career::EventInfo& info, bool gearboxFlag) {
    std::array<uint8_t, 0x10> t{};
    auto put16 = [&](size_t o, int32_t v) {
        t[o] = uint8_t(v & 0xFF);
        t[o + 1] = uint8_t((v >> 8) & 0xFF);
    };
    put16(0, resultIndex);
    t[4] = gtw ? 1 : 0;
    put16(6, 0);
    put16(8, garageSlot);
    put16(0xA, info.powerLimit);
    const uint32_t kind = (info.rules & 0x180u) >> 7;
    t[0xC] = uint8_t(((info.rules & 1u) ^ 1u) | ((kind == 1 || kind == 2) ? kind << 1 : 0u) | (gearboxFlag ? 8u : 0u));
    return t;
}

// The name of test `t` (0..9) of the licence of the test name `any` ("LJB00" -> "LJB0t": the formats 0x8005B1F0[licence]
// "LIS%02d" .. "LJB%02d" of 0x8004E320 / 0x8004E494).
std::string LicenceTestName(const std::string& any, int t) {
    char digits[8];
    std::snprintf(digits, sizeof digits, "%02d", t);
    return any.substr(0, 3) + digits;
}

// ---- the race overlay's post-race views (gt2view/race_result_screens.h) after an event race

// What the views show: RESULTS (0x80050FD0), the prize money (0x80059A7C / 0x80059704 / 0x80059800; none = skipped, as
// for a championship race the player did not finish: 0x80017200 needs 0x801D5E88 > 0) and the post-race menu
// (0x80049D90; none = skipped, e.g. after the championship end).
struct PostRaceShow {
    std::optional<screens::ResultsInput> results;
    std::optional<screens::BonusInput> bonus;
    std::optional<screens::PostMenuInput> menu;
    uint32_t carId = 0; // car 0's model (race slot 0x801D58B8) and paint index, for the 3D car of RESULTS / the menu
    int paint = 0;
    std::function<void()> saveGame; // "Save" of a bar: SAVE GAME (0x8005B588), then the chain goes on as after "Next"
    // The menu's "Save Replay ..." (code -2 -> the card manager's view 0x8005B51C; back to the menu, its setup with 1); empty =
    // the row is drawn disabled. "Replay" (code 0) ends the views with kReplay (state 11; the caller plays it and runs the views
    // again from the menu's wait view, `results` / `bonus` unset: 0x8001728C with + 0x5D1 = 0).
    std::function<void(const LentMenu& menu)> saveReplay;
    bool replay = false; // the race's replay exists (the Replay row)
};
enum class PostRaceChoice { kContinue, kExit, kClosed, kReplay };

// The views' CD music (0x800481C8(track) / 0x800481E8): its own output, opened lazily and reused by the following views;
// a track already playing is not restarted.
class PostRaceMusic {
public:
    PostRaceMusic(const std::string& discPath, const DiscImage& disc, bool enabled, career::CareerState& career)
        : discPath_(discPath), disc_(disc), enabled_(enabled), career_(career) {}
    void operator()(int track) {
        if (!enabled_) return;
        if (track < 0) {
            if (music_) music_->Stop();
            return;
        }
        if (!music_) {
            music_ = std::make_unique<audio::MenuMusic>();
            if (!music_->Open(discPath_, LoadExeImage(disc_))) {
                music_.reset();
                return;
            }
        }
        if (music_->Current() != track) music_->Play(track, uint8_t(shell::OptionValue(career_, shell::kMusicVolume)));
    }
    void Close() { music_.reset(); } // the replay race opens its own output

private:
    std::string discPath_;
    const DiscImage& disc_;
    bool enabled_;
    career::CareerState& career_;
    std::unique_ptr<audio::MenuMusic> music_;
};

// Runs the views with the view manager's switches (0x800474F4): the wait views between them (pre-results 0x8005B7A0
// 24 fields, pre-bonus 0x8005D558 / 0x8005D4C8 / 0x8005D510 16, pre-menu 0x8005AE0C 16, leave 0x8005AE30 20) draw only
// the header. Pad from the window (RecordScreenPad; Esc = triangle). "Save" of the bars runs SAVE GAME (show.saveGame), the
// menu's "Save Replay ..." the card manager (show.saveReplay) and back to the menu; "Replay" returns kReplay. Returns kExit
// when the post-race menu's Exit was confirmed ("Exit?" -> Yes). `music` receives the views' CD requests (0x800481C8:
// track 8 from RESULTS to the menu, 0x800481E8 (-1) at the leave view), like arcade_post_race's ViewMusic.
// `autoAdvance` (--auto-race, a dev aid of automated runs): cross every 40 fields, down while the menu's selected row is disabled.
PostRaceChoice RunPostRaceViews(GameWindow& window, Panels& panels, const PostRaceShow& show, bool autoAdvance,
                                const std::function<void(int)>& music = {}) {
    const RaceMenuAssets& a = panels.MenuAssets(Panels::Screen::kSettings);
    // Ours: the pages as stickers (after_race_view.h). They stand there complete, without the disc's two seconds of lines coming in.
    const bool ours = PausePanelView::Used(VrMode());
    AfterRaceView picture;
    std::optional<AfterRacePage> page;
    std::optional<screens::PostRaceModel> shownModel;
    int rest = 0; // fields without buttons at the start of a page: a press meant for the page before
    const auto ahead = [&](screens::PostRaceView& v, auto&& done) {
        if (ours) for (int i = 0; i < 600 && !done(); i++) v.Update(nullptr);
        v.sounds.clear(), rest = ours ? 18 : 0;
    };
    enum class Stage { kWaitResults, kResults, kWaitBonus, kBonus, kWaitMenu, kMenu, kLeave };
    screens::PostRaceFlow flow;
    Stage stage = Stage::kWaitResults;
    if (!show.results && !show.bonus && show.menu) { // after the menu's Replay: 0x8001728C with + 0x5D1 = 0 pushes the menu's wait view
        stage = Stage::kWaitMenu;
        flow.Start(std::make_unique<screens::WaitView>(a, 0x8005AE0Cu, 16), false);
        if (music) music(8); // 0x80049C68: 0x800481C8(8)
    } else {
        flow.Start(std::make_unique<screens::WaitView>(a, 0x8005B7A0u, 24), false);
    }
    PostRaceChoice choice = PostRaceChoice::kContinue;
    auto makeMenu = [&](bool first) { // 0x80049D90(first ? 0 : 1): the rows 0x8005AD98 / 0x8005AD78 by the race's state
        auto v = std::make_unique<screens::PostRaceMenuView>(a);
        screens::PostMenuInput in = *show.menu;
        in.firstEntry = first;
        v->Setup(in);
        for (screens::PostRaceMenuView::Row& row : v->rows) {
            if (row.action == 0 && !show.replay) row.enabled = false;
            if (row.action == -2 && (!show.replay || !show.saveReplay)) row.enabled = false;
        }
        return v;
    };
    auto next = [&]() -> bool { // the current view was left: switch to the next one; false = done
        for (;;) {
            switch (stage) {
            case Stage::kWaitResults:
                stage = Stage::kResults;
                if (!show.results) continue;
                if (music) music(8); // 0x80050EE4 (the end of the wait): 0x800481C8(8)
                {
                    auto v = std::make_unique<screens::ResultsView>(a);
                    v->Setup(*show.results);
                    ahead(*v, [&] { return v->done != 0; });
                    flow.Switch(std::move(v));
                }
                return true;
            case Stage::kResults:
                if (auto* v = dynamic_cast<screens::ResultsView*>(flow.Current()); v && v->SaveChosen() && show.saveGame) show.saveGame();
                stage = Stage::kWaitBonus;
                if (!show.bonus) continue;
                flow.Switch(std::make_unique<screens::WaitView>(a, show.bonus->kind == screens::BonusKind::kSingleRace ? 0x8005D558u
                                                                   : show.bonus->kind == screens::BonusKind::kChampionshipRace ? 0x8005D4C8u
                                                                                                                                : 0x8005D510u,
                                                                16));
                return true;
            case Stage::kWaitBonus:
                stage = Stage::kBonus;
                if (!show.bonus) continue;
                {
                    auto v = std::make_unique<screens::BonusView>(a);
                    v->Setup(*show.bonus);
                    ahead(*v, [&] { return v->t >= 120; }); // then the money is counted
                    flow.Switch(std::move(v));
                }
                return true;
            case Stage::kBonus:
                if (auto* v = dynamic_cast<screens::BonusView*>(flow.Current()); v && v->SaveChosen() && show.saveGame) show.saveGame();
                stage = Stage::kWaitMenu;
                if (!show.menu) {
                    stage = Stage::kLeave;
                    flow.Switch(std::make_unique<screens::WaitView>(a, 0x8005AE30u, 20));
                    if (music) music(-1); // 0x80049D28: 0x800481E8
                    return true;
                }
                flow.Switch(std::make_unique<screens::WaitView>(a, 0x8005AE0Cu, 16));
                return true;
            case Stage::kWaitMenu:
                stage = Stage::kMenu;
                if (!show.menu) continue;
                {
                    auto v = makeMenu(true);
                    int fields = 0;
                    ahead(*v, [&] { return fields++ >= 60; });
                    flow.Switch(std::move(v));
                }
                return true;
            case Stage::kMenu:
                if (auto* v = dynamic_cast<screens::PostRaceMenuView*>(flow.Current())) {
                    if (v->Action() == -2 && show.saveReplay) { // "Save Replay ...": the card manager, then back to the menu
                        LentMenu lent;
                        lent.view = v;
                        lent.carId = show.carId, lent.paint = show.paint;
                        lent.resetup = [&] {
                            screens::PostMenuInput in = *show.menu; // back (code 2): 0x80049D90(1) - the same view, its list kept
                            in.firstEntry = false;
                            v->Setup(in);
                            for (screens::PostRaceMenuView::Row& row : v->rows) {
                                if (row.action == 0 && !show.replay) row.enabled = false;
                                if (row.action == -2 && (!show.replay || !show.saveReplay)) row.enabled = false;
                            }
                        };
                        show.saveReplay(lent);
                        return true;
                    }
                    // M+0x7C: 0 Replay -> state 11; 2 Exit (the dialog's Yes); else Continue / Next Session
                    choice = v->Action() == 0 ? PostRaceChoice::kReplay : v->Action() == 2 ? PostRaceChoice::kExit : PostRaceChoice::kContinue;
                }
                stage = Stage::kLeave;
                flow.Switch(std::make_unique<screens::WaitView>(a, 0x8005AE30u, 20));
                if (music) music(-1); // 0x80049D28: 0x800481E8
                return true;
            case Stage::kLeave:
                return false;
            }
        }
    };
    float clear[3];
    std::copy(std::begin(window.Renderer().clearColor), std::end(window.Renderer().clearColor), clear);
    window.Renderer().clearColor[0] = window.Renderer().clearColor[1] = window.Renderer().clearColor[2] = 0.0f;
    RecordScreenPad input;
    bool closed = true;
    int frames = 0;
    while (window.BeginFrame()) {
        MenuListPad pad = input.Read(window);
        if (window.Pressed(gt2::keys::kEscape)) pad.pressed |= menu_list_pad::kTriangle;
        if (autoAdvance && ++frames % 40 == 0) {
            const auto* menu = dynamic_cast<const screens::PostRaceMenuView*>(flow.Current());
            const bool disabledRow = menu && menu->list.selection >= 0 && size_t(menu->list.selection) < menu->rows.size() &&
                                     (!menu->rows[size_t(menu->list.selection)].enabled || menu->rows[size_t(menu->list.selection)].action == 0 ||
                                      menu->rows[size_t(menu->list.selection)].action == -2); // the dev aid goes on: not Replay / Save Replay
            pad.pressed |= disabledRow ? menu_list_pad::kDown : menu_list_pad::kCross;
        }
        if (rest > 0) rest--, pad.pressed = 0;
        const int left = flow.Update(&pad);
        if (flow.Current()) panels.Sounds(flow.Current()->sounds); // the view's 0x80060840 requests of this field
        if (auto* v = ours && left != 1 ? dynamic_cast<screens::BonusView*>(flow.Current()) : nullptr; v && v->remaining == 0 && v->t > 146) // the money is counted
            for (int i = 0; i < 60 && !v->done; i++) v->Update(nullptr);
        panels.SoundFrame();
        if (left == 1 && !next()) {
            closed = false;
            break;
        }
        std::vector<gt2view::DrawItem> items;
        panels.Clear();
        if (ours) {
            if (flow.Current()) {
                if (auto now = AfterRaceView::PageOf(*flow.Current(), show.menu ? &*show.menu : nullptr)) page = std::move(now), shownModel = flow.Current()->Model();
            }
            if (page && stage != Stage::kLeave) {
                picture.Append(window.Renderer(), items, *page);
                const auto size = window.Renderer().Extent();
                if (shownModel) panels.AppendModel(AfterRaceView::Placed(*shownModel, *page, size.width, size.height), show.carId, show.paint, window.Renderer().AspectRatio(), items);
            }
            window.EndFrame(items);
            continue;
        }
        size_t modelAt = 0;
        std::optional<screens::PostRaceModel> model;
        std::vector<MenuPrim> frame = flow.Frame(a, modelAt, model); // with the 3D car / trophy (0x80048754)
        panels.FullScreenModel(std::move(frame), Panels::Screen::kSettings, modelAt, model, show.carId, show.paint);
        panels.Append(window.Renderer().AspectRatio(), items);
        window.EndFrame(items);
    }
    std::copy(clear, clear + 3, window.Renderer().clearColor);
    std::printf("post-race views: %s (f%d)\n",
                closed ? "window closed" : choice == PostRaceChoice::kExit ? "Exit" : choice == PostRaceChoice::kReplay ? "Replay" : "Continue", window.Field());
    return closed ? PostRaceChoice::kClosed : choice;
}

// ---- the GT-mode machine test (race sub-modes 7 / 8 / 9; docs/formats/race_screens.md 5.7)

// The results record's entry the machine test records (ovl0 0x80050D78): u32 0x801D5F58 (results + 0xD0: the kept lap's time =
// the 400 m / 1000 m time) and u16 0x801D5F68 (+ 0xE0: its max-speed readout).
struct MachineTestResult {
    uint32_t time = 0;
    uint16_t maxSpeed = 0;
};
MachineTestResult MachineTestResultOf(const sim::PlayerResults& r) { return {uint32_t(r.best.time), uint16_t(r.best.maxSpeed)}; }

// After the race of a test and its replay, 0x80017200 (sub-modes 7..9, M + 0x5D1 and the player's results record + 0 > 0): the wait
// view 0x8005B7A0 (24 fields; 0x80050EE4 -> 0x80050D78 writes the record, the music 0x800481C8(8)) -> NEW RECORD 0x8005B7E8 when the
// entry ranked (OK: 0x8005E03C stores the name) -> RESULTS 0x8005B80C ("Save": SAVE GAME 0x8005B588, then as "Next") -> the leave view
// 0x8005AE30 (20) -> the view 0x8005D348 (20 fields, 0x80057D24) that pushes the menu (the caller's). Returns false when the window
// was closed.
bool RunMachineTestViews(GameWindow& window, Panels& panels, career::CareerState& s, int subMode, uint32_t carId, int paint, const MachineTestResult& result,
                         const std::function<void()>& saveGame, bool autoAdvance, const std::function<void(int)>& music = {}) {
    using namespace gt2::career;
    const RaceMenuAssets& a = panels.MenuAssets(Panels::Screen::kSettings);
    enum class Stage { kWait, kNewRecord, kResults, kLeave, kEnter };
    Stage stage = Stage::kWait;
    screens::PostRaceFlow flow;
    flow.Start(std::make_unique<screens::WaitView>(a, 0x8005B7A0u, 24), false);
    MachineTestOutcome outcome;
    auto results = [&] {
        auto v = std::make_unique<screens::MachineResultsView>(a);
        screens::MachineResultsInput in;
        in.subMode = subMode;
        in.rank = outcome.rank;
        in.time = outcome.time;
        in.maxSpeed = outcome.maxSpeed;
        in.vsync = uint32_t(window.Field()); // 0x80050BC4 seeds the car's pose with the VSync counter
        v->Setup(in);
        return v;
    };
    auto next = [&]() -> bool {
        switch (stage) {
        case Stage::kWait: // 0x80050EE4 at the end of the wait: the record (0x80050D78), then NEW RECORD or RESULTS
            if (music) music(8); // 0x80050EE4 / NEW RECORD: 0x800481C8(8)
            outcome = WriteMachineTestRecord(s, subMode, carId, result.time, result.maxSpeed);
            std::printf("machine test: record %s (0x80050D78: time %u, speed %u -> rank %d)\n", outcome.rank >= 0 ? "ranked" : "not ranked", outcome.time,
                        outcome.maxSpeed, int(outcome.rank));
            if (outcome.rank >= 0) {
                auto v = std::make_unique<screens::MachineNewRecordView>(a);
                v->Setup(EnteredName(s)); // 0x80051F54: the name buffer 0x801D156F
                stage = Stage::kNewRecord;
                flow.Switch(std::move(v));
            } else {
                stage = Stage::kResults;
                flow.Switch(results());
            }
            return true;
        case Stage::kNewRecord:
            if (auto* v = dynamic_cast<screens::MachineNewRecordView*>(flow.Current())) { // OK: 0x8005E03C(record, W + 2, 0x801D156F)
                SetEnteredName(s, v->keyboard.name);
                StoreMachineTestName(*MachineTestRecordOf(s, subMode), outcome.rank, v->keyboard.name);
                std::printf("machine test: new record %d \"%s\" (0x8005E03C)\n", int(outcome.rank) + 1, v->keyboard.name.c_str());
            }
            stage = Stage::kResults;
            flow.Switch(results());
            return true;
        case Stage::kResults:
            if (auto* v = dynamic_cast<screens::MachineResultsView*>(flow.Current()); v && v->SaveChosen() && saveGame) saveGame();
            stage = Stage::kLeave;
            flow.Switch(std::make_unique<screens::WaitView>(a, 0x8005AE30u, 20));
            if (music) music(-1); // 0x80049D28: 0x800481E8
            return true;
        case Stage::kLeave:
            stage = Stage::kEnter;
            flow.Switch(std::make_unique<screens::WaitView>(a, 0x8005D348u, 20));
            return true;
        case Stage::kEnter:
            return false;
        }
        return false;
    };
    float clear[3];
    std::copy(std::begin(window.Renderer().clearColor), std::end(window.Renderer().clearColor), clear);
    window.Renderer().clearColor[0] = window.Renderer().clearColor[1] = window.Renderer().clearColor[2] = 0.0f;
    RecordScreenPad input;
    bool closed = true;
    int frames = 0;
    bool autoStart = false;
    while (window.BeginFrame()) {
        MenuListPad pad = input.Read(window);
        if (window.Pressed(gt2::keys::kEscape)) pad.pressed |= menu_list_pad::kTriangle;
        if (autoAdvance && ++frames % 20 == 0) { // the dev aid: NEW RECORD start (to OK) first, then cross; the others cross
            auto* record = stage == Stage::kNewRecord ? dynamic_cast<screens::MachineNewRecordView*>(flow.Current()) : nullptr;
            if (record && record->delay > 0) {
            } else if (record && !autoStart) pad.pressed |= menu_list_pad::kStart, autoStart = true;
            else if (frames % 40 == 0) pad.pressed |= menu_list_pad::kCross;
        }
        const int left = flow.Update(&pad);
        if (flow.Current()) panels.Sounds(flow.Current()->sounds);
        panels.SoundFrame();
        if (left == 1 && !next()) {
            closed = false;
            break;
        }
        std::vector<gt2view::DrawItem> items;
        panels.Clear();
        size_t modelAt = 0;
        std::optional<screens::PostRaceModel> model;
        std::vector<MenuPrim> frame = flow.Frame(a, modelAt, model); // RESULTS' 3D car (0x80048754)
        panels.FullScreenModel(std::move(frame), Panels::Screen::kSettings, modelAt, model, carId, paint);
        panels.Append(window.Renderer().AspectRatio(), items);
        window.EndFrame(items);
    }
    std::copy(clear, clear + 3, window.Renderer().clearColor);
    return !closed;
}

// The machine test from the menus (ovl4 0x80013628 with a machine-test name: 0x8001861C -> 0x80012C6C; the day counter stays) and the
// race overlay's loop of sub-modes 7..9 (0x80017500 / 0x80017784 / 0x80017A28): the machine-test menu, the race (one car, one lap
// of TC_lisence (400 m / 1000 m marks, race_shell.cpp LapCheck) or maxspeed), its replay at once, the record views, the menu again.
bool RunMachineTest(const DiscImage& disc, const GtfsVolume& vol, career::CareerState& s, const career::CareerData& data, const career::EventMenuData& menu,
                    const std::string& name, MenuRaceContext& ctx) {
    using namespace gt2::career;
    const EventInfoTable infos = BuildEventInfos(data, menu);
    const CourseInfoTable courses = ParseCourseInfo(vol.Read(".crsinfo"));
    auto sheet = std::make_unique<TuneSheet>();
    std::vector<uint8_t> scratch(0x400, 0);
    MachineTestRace m = PrepareMachineTest(s, data, menu, infos, courses, name, *sheet, scratch.data());
    career::GarageCar& car = gt2::career::GarageCarAt(s.garage, s.garage.currentCar);
    // The race overlay's entry 0x80011F64: race block + 0x588 bit 3 = the garage car's + 0x98 bit 14 (a gearbox of fewer than 3 gears).
    if (car.powerFlags & 0x4000) m.raceBlock[0x588] = uint8_t(m.raceBlock[0x588] | 8);
    std::printf("machine test %s (sub-mode %d): course %s, car %s, tag \"%s\"%s\n", name.c_str(), m.subMode, m.course.c_str(), UnpackCarId(car.modelId).c_str(),
                m.tag.c_str(), m.dirt ? ", dirt tyres" : "");
    auto build = [&](RaceData& rd, RaceOptions& ro) {
        m.raceBlock[0x58] = uint8_t(car.wordA2 & 0xFF), m.raceBlock[0x59] = uint8_t(car.wordA2 >> 8); // 0x80017784: + 0x58 = the car's + 0xA2
        LoadRaceBlock(disc, vol, m.raceBlock, m.settings, m.course, ro, rd);
    };
    RaceData rd;
    RaceOptions ro = ctx.race;
    build(rd, ro);
    MachineTestRecord& record = *MachineTestRecordOf(s, m.subMode);
    if (!ctx.window) { // headless: the player's entry driven by the AI (class 2), the record written as after the race
        sim::RaceSim race;
        RaceOptions aro = ro;
        aro.aiPlayer = true;
        SetupRace(race, rd, 1, aro);
        std::vector<sim::PadRecord> pads(1);
        for (int step = 0, since = 0; step < int(ctx.headlessSeconds * 30) && !race.RaceTaskOver(); step++) {
            since = race.CarAt(0).body.finishFlag != 0 ? since + 1 : 0;
            const uint32_t buttons[2] = {since > 0 && since % 30 == 0 ? 0x200u : 0u, 0}; // X for the results wait (0x8002A700)
            race.Step(pads.data(), buttons);
        }
        const sim::RaceShellState& st = race.Shell().State();
        car.wordA2 = 0; // 0x800131AC / 0x80017964
        if (st.results[0].position > 0) {
            const MachineTestResult mr = MachineTestResultOf(st.results[0]);
            const MachineTestOutcome o = WriteMachineTestRecord(s, m.subMode, car.modelId, mr.time, mr.maxSpeed); // the NEW RECORD name needs the window
            std::printf("machine test (headless): time %s, max speed %u -> rank %d (0x80050D78)\n", FormatMs(int32_t(mr.time)).c_str(), unsigned(mr.maxSpeed), int(o.rank));
        } else {
            std::printf("machine test (headless): not finished\n");
        }
        return true;
    }
    SettingsScreen settings(car, data);
    if (ctx.partName) settings.SetPartNames([&ctx, id = car.carId](int part) { return ctx.partName(id, part); });
    settings.SetRaceLimits(int16_t(m.raceBlock[0x586] | m.raceBlock[0x587] << 8), uint16_t(m.raceBlock[0x588] | m.raceBlock[0x589] << 8)); // CHANGE PARTS
    RaceViewConfig view = ctx.view;
    view.hudMode = m.subMode;
    view.sponsorCategory = m.tag; // race block + 0x44 with + 9 = 1 ("0": no boards)
    view.machineRecord = MachineTestEntryValue(record, 0);
    RaceFlow flow;
    flow.title = name;
    flow.machineTest = m.subMode;
    flow.raceEndMode = m.subMode;
    flow.carNames = {CarName(data, car.modelId)};
    flow.settings = &settings;
    flow.settingsChanged = [&] { // 0x80056FF0 wrote the garage slot; the race slot's configuration follows (flags | 0x40)
        CarConfig config = car.config;
        uint8_t* const cfg = reinterpret_cast<uint8_t*>(&config);
        cfg[0x7A] = uint8_t(cfg[0x7A] | 0x40);
        rd.configs[0] = config; // ours: the gauges, the smoke and the rims read it
        rd.params[0] = BuildCarParams(vol, data.tables, config);
        rd.bodies[0] = CarBodyOf(vol, data.tables, config);
        rd.sound[0].soundId = extras::SoundIdOf(data.tables, config);
        rd.sound[0].exhaustByte = backyard::ExhaustSound(config);
        rd.sound[0].turbo = (config.flags & 2) != 0;
        std::memcpy(m.raceBlock.data() + 0x5C + 8, &config, sizeof(config));
    };
    flow.transmission = &s.garage.byte401A;                       // 0x801D156E: the TRANSMISSION bar of Start / Try Again (0x800589BC)
    flow.transmissionDialog = (m.raceBlock[0x588] & 8) == 0;      // race block + 0x588 bit 3
    flow.menuCarId = car.modelId;                                 // M + 0x241: race slot 0's car
    const int paint = int(PaintIndexOf(data, car.modelId, car.paint));
    flow.menuCarPaint = paint;
    const RaceMenuAssets& menuAssets = ctx.panels->MenuAssets(Panels::Screen::kSettings);
    flow.recordsView = [&]() -> std::unique_ptr<screens::PostRaceView> { // "Records ..." (0x8005D3B4) over the names of 0x80169894
        auto v = std::make_unique<screens::MachineRecordsView>(menuAssets, record, m.carNames, m.subMode);
        v->Setup();
        return v;
    };
    std::array<uint8_t, 0x10> tail{};
    std::copy(m.raceBlock.begin() + 0x57C, m.raceBlock.begin() + 0x58C, tail.begin());
    flow.saveReplay = [&](const ReplayFile& replay, const sim::PlayerResults& results) { // "Save Replay ..." (code -2, view 0x8005B51C)
        ReplayFile f = replay;
        MenuRaceBlock(f, s);
        SetSponsorCategory(f, m.tag);
        std::copy(m.raceBlock.begin() + 0x0B, m.raceBlock.begin() + 0x0D, f.raceBlock.begin() + 0x0B); // + 0xB = 5, + 0xC = 0
        std::copy(m.raceBlock.begin() + 0x10, m.raceBlock.begin() + 0x20, f.raceBlock.begin() + 0x10); // the event name
        LentMenu lent;
        lent.view = flow.lentMenu;
        lent.resetup = flow.resetupMenu;
        lent.carId = flow.menuCarId, lent.paint = flow.menuCarPaint;
        RunSaveReplayScreen(*ctx.window, *ctx.panels, disc, vol, Panels::Screen::kSettings, f, rd.params[0], results, ctx.card1Path, ctx.card2Path, &tail, lent);
    };
    flow.raceEnded = [&](const RaceViewResult&) { // 0x80017964: race block + 0x582 = 0, + 0x584 = the garage index (both >= 0)
        car.wordA2 = 0; // ours: no car wash any more (the dyno took its place), so the cars stay clean
        rd.dirtLevel = 0; // the next race's + 0x58 (0x80017784)
    };
    flow.finished = [&](const RaceViewResult& r) {
        std::vector<std::string> lines;
        if (r.playerResults.position <= 0) return lines; // 0x80017200: the record views need 0x801D5E88 > 0
        const MachineTestResult mr = MachineTestResultOf(r.playerResults);
        lines.push_back("Time " + FormatMs(int32_t(mr.time)));
        if (ctx.panels && !ctx.window->Closed()) {
            PostRaceMusic music(view.discPath, disc, view.sound && view.music, s);
            RunMachineTestViews(*ctx.window, *ctx.panels, s, m.subMode, car.modelId, paint, mr,
                                [&] { RunSaveGameScreen(*ctx.window, *ctx.panels, disc, vol, s, ctx.card1Path, ctx.card2Path); }, ctx.view.autoAdvance,
                                [&](int track) { music(track); });
        } else
            WriteMachineTestRecord(s, m.subMode, car.modelId, mr.time, mr.maxSpeed);
        view.machineRecord = MachineTestEntryValue(record, 0); // the HUD's Record of the next run (0x8002D20C reads the career)
        return lines;
    };
    const RaceViewResult r = RunRaceView(*ctx.window, ctx.panels, disc, vol, rd, 1, ro, view, &flow);
    std::printf("machine test %s: the view ended (%s)\n", name.c_str(), r.exit == RaceExit::kClosed ? "window closed" : "Exit");
    return true;
}

// What keeps the car from its power, for the slip: the player has to know.
std::vector<std::string> TroubleOf(const CarParamTables& tables, const CarConfig& config) {
    std::vector<std::string> out;
    const wear::Wear worn = wear::Of(config);
    const auto percent = [](double v) { return std::to_string(int(std::lround(v * 100))) + "%"; };
    try {
        const dyno::Parts parts = DynoPartsOf(tables, config);
        if (const double left = wear::EnginePower(worn); left < .97) out.push_back("The engine is worn and makes " + percent(left) + " of its power. The Workshop rebuilds it.");
        if (parts.Turbo() && worn.turbo > wear::kTurboSound) out.push_back("The turbo is worn and makes " + percent(wear::TurboBoost(worn)) + " of its boost. The Workshop rebuilds it.");
        for (const wear::Fault& f : wear::FaultsOf(worn, parts)) if (f.kind != wear::kService + 2 && f.kind != wear::kService + 3 && f.kind != wear::kBlanked) out.push_back(std::string(f.name) + ". " + f.cure);
        if (wear::ClutchHold(worn) < .97) out.push_back("The clutch is worn and holds less torque. The Workshop changes it.");
        if (config.pad82 || parts.WeakSpark()) {
            const dyno::Map map = dyno::RunningMap(config, parts);
            double misfire = 0, knock = 0;
            for (int zone = 0; zone < dyno::kZones; zone++) {
                misfire = std::max(misfire, dyno::Read(parts, map, parts.ZoneRpm(zone), 0).misfire);
                knock = std::max(knock, dyno::RaceKnock(parts, map, zone));
            }
            if (misfire > .01) out.push_back("The coils lose sparks. Stronger ones are in the Tuning Shop, under Engine.");
            if (knock >= dyno::kKnockShown) out.push_back("The engine knocks. Less ignition or boost on the dyno.");
        }
    } catch (const std::exception& e) {
        std::printf("quarter mile: %s\n", e.what());
    }
    return out;
}

// The cars for the other lane of the quarter mile: five of the catalogue by what they run against the player's car, then
// the player's own. Their times come from one plain run each.
struct QuarterRival {
    quarter::Rival line;
    uint32_t carId = 0, paint = 0;
    CarConfig config{};
    int reaction = 8; // steps
};
void PutCar(const GtfsVolume& vol, const career::CareerData& data, const QuarterRival& r, RaceData& rd) {
    AddCarRecord(vol, data.tables, r.carId, r.config, r.paint, rd);
    rd.transmissions.push_back(uint8_t(rd.params.back().gearCount >= 3)); // fewer gears shift by themselves
}
RaceData AloneOf(const RaceData& rd) { // the course without cars
    RaceData one = rd;
    one.bodies.clear(), one.params.clear(), one.configs.clear(), one.carIds.clear(), one.paints.clear(), one.sound.clear(), one.transmissions.clear();
    return one;
}
std::vector<QuarterRival> QuarterRivals(const GtfsVolume& vol, const career::CareerState& s, const career::CareerData& data, const RaceData& rd, const RaceOptions& ro,
                                        const std::array<uint16_t, 16>& pedals, int32_t ownMs, uint32_t seed) {
    using namespace gt2::career;
    const career::GarageCar& own = GarageCarAt(s.garage, s.garage.currentCar);
    const auto figures = [&](QuarterRival& r) {
        CarConfig config = r.config;
        sim::CarParams record{};
        uint8_t scratch[0x200]{};
        BuildMenuRecord(data.tables, config, record);
        r.line.power = HistoryPower(CarPowerFigures(record, scratch)), r.line.kg = record.weightKg;
    };
    RaceData alone = AloneOf(rd);
    const auto measure = [&](QuarterRival& r) {
        RaceData& one = alone;
        one.bodies.clear(), one.params.clear(), one.configs.clear(), one.carIds.clear(), one.paints.clear(), one.sound.clear(), one.transmissions.clear();
        try {
            PutCar(vol, data, r, one);
        } catch (const std::exception&) {
            return false;
        }
        const quarter::Run run = quarter::Drive(one, ro, pedals, quarter::Plan{});
        r.line.ms = run.finished ? run.Time() : 0;
        return run.finished;
    };
    QuarterRival mine;
    mine.config = own.config;
    figures(mine);
    const double ratio = mine.line.power / std::max(1., double(mine.line.kg));
    std::vector<QuarterRival> near;
    ModelSet models(gt4ModelSetRoot);
    const bool imports = Gt4ModelSetInstalled();
    for (size_t i = 0; i < CarCatalogueCount(data.tables); i++) {
        QuarterRival r;
        r.carId = CarCatalogueAt(data.tables, i).spec.carId;
        const CarInfoRecord* info = data.cars.Find(r.carId);
        const std::string code = UnpackCarId(r.carId);
        if (r.carId == own.modelId || WithdrawnCar(r.carId) || !info || !info->AvailableIn(s.language) || !info->PaintCount()) continue;
        if (vol.IsImportedGt4Car(code) && !(imports && models.Has(code))) continue;
        const auto config = CatalogueCarConfig(data.tables, r.carId);
        if (!config) continue;
        r.config = *config, r.line.car = info->Shown();
        reinterpret_cast<uint8_t*>(&r.config)[0x7A] |= 0x40;
        figures(r);
        if (r.line.power < 1 || r.line.kg < 1) continue;
        if (const double k = r.line.power / double(r.line.kg) / ratio; k < .6 || k > 1.35) continue;
        r.paint = NextRandom(seed) % uint32_t(info->PaintCount());
        near.push_back(r);
    }
    for (size_t i = near.size(); i > 1; i--) std::swap(near[i - 1], near[NextRandom(seed) % i]);
    if (near.size() > 90) near.resize(90); // enough to choose from, and quick
    std::erase_if(near, [&](QuarterRival& r) { return !measure(r); });
    static constexpr struct { const char* name; double slower; int reaction; } kLevels[] = {{"Easy", 1.08, 12}, {"Fair", 1.05, 10}, {"Even", 1.03, 8}, {"Hard", 1.01, 6}, {"Very hard", .99, 5}};
    std::vector<QuarterRival> out;
    for (const auto& level : kLevels) {
        const auto far = [&](const QuarterRival& r) { return std::abs(r.line.ms / double(ownMs) - level.slower); };
        const auto best = std::min_element(near.begin(), near.end(), [&](const auto& a, const auto& b) { return far(a) < far(b); });
        if (best == near.end() || far(*best) > .06) continue;
        best->line.level = level.name, best->reaction = level.reaction;
        out.push_back(*best);
        const std::string name = best->line.car;
        std::erase_if(near, [&](const QuarterRival& r) { return r.line.car == name; });
    }
    int cars = 0;
    for (int i = 0; i < s.garage.count && cars < 60; i++) {
        const career::GarageCar& other = GarageCarAt(s.garage, i);
        if (i == s.garage.currentCar || ForgottenCar(other.carId)) continue;
        QuarterRival r;
        r.carId = other.modelId, r.config = other.config, r.paint = PaintIndexOf(data, other.modelId, other.paint);
        reinterpret_cast<uint8_t*>(&r.config)[0x7A] |= 0x40;
        const CarInfoRecord* info = data.cars.Find(other.modelId); // its name without the race font's [R] byte, which this page's font has no glyph for
        r.line.car = info ? info->Shown() : UnpackCarId(other.modelId), r.line.level = "Your garage";
        figures(r);
        if (measure(r)) out.push_back(r), cars++;
    }
    return out;
}

// Who takes the player's car down the strip, and how, for the next run (the driver learns between two).
struct QuarterDriver {
    quarter::Who who = quarter::Who::kYou;
    std::function<quarter::Driven()> next;
    std::function<void()> ran;                  // after a finished run
};
// The race against one of them: the lights and the rival are quarter::Duel's, and the player's car unless the player drives.
void RunDuel(const DiscImage& disc, const GtfsVolume& vol, const career::CareerState& s, const career::CareerData& data, const RaceData& alone, const RaceOptions& options, const RaceViewConfig& base,
             const quarter::Slip& own, const QuarterRival& rival, const QuarterDriver& driver, uint32_t seed, MenuRaceContext& ctx) {
    static int won = 0, lost = 0; // since the game was started
    ShowLoading(*ctx.window, "Drag race");
    const career::GarageCar& car = career::GarageCarAt(s.garage, s.garage.currentCar);
    const auto pedals = PedalTable(disc);
    RaceData theirs = AloneOf(alone);
    PutCar(vol, data, rival, theirs);
    const quarter::Run plan = quarter::Quick(theirs, options, pedals);
    RaceData rd = alone;
    RaceOptions ro = options;
    if (driver.who == quarter::Who::kYou) ro.manual = s.garage.byte401A != 0 && options.manual; // the player's gearbox
    rd.transmissions.assign(1, uint8_t(ro.manual));
    PutCar(vol, data, rival, rd);
    rd.lanes = 5, rd.gridSlots = {0, 1}, rd.entryKinds = {sim::kEntryPlayer1, sim::kEntryPlayer2};

    quarter::Duel duel(plan.plan, rival.reaction, seed, pedals);
    duel.Drive(driver.who, driver.next());
    RaceViewConfig view = base;
    view.duel = &duel;
    const auto record = career::history::BestQuarter(car);
    view.machineRecord = record ? uint32_t(record->value) : 0xFFFFFFFFu;
    view.duelAgain = [&] {
        quarter::DuelSlip slip;
        slip.who = driver.who;
        slip.cars[0] = own.car, slip.cars[1] = rival.line.car;
        slip.power[0] = own.power, slip.power[1] = rival.line.power, slip.kg[0] = own.kg, slip.kg[1] = rival.line.kg;
        for (int i = 0; i < 2; i++) slip.runs[i] = duel.Result(i), slip.reaction[i] = duel.Reaction(i);
        if (!slip.runs[0].finished) return false;
        slip.estimated = !slip.runs[1].finished;
        if (slip.estimated) slip.runs[1] = plan, slip.reaction[1] = rival.reaction * 1000 / quarter::Duel::kSteps;
        slip.red = duel.Red();
        (slip.Won() ? won : lost)++;
        if (driver.who != quarter::Who::kDriver) {
            if (slip.Won()) career::feats::Add(career::feats::kStreetKing);
            else if (!slip.red && slip.Total(0) - slip.Total(1) < career::lines::kCloseDuelMs) career::feats::Unlock(career::feats::kAlmost);
            career::lines::AfterDuel(slip.Won(), slip.red, std::abs(slip.Total(0) - slip.Total(1)));
        }
        career::lines::AfterQuarter(slip.red ? 0 : slip.runs[0].Time(), career::feats::CarNote("car", car));
        slip.won = won, slip.lost = lost;
        std::printf("drag race: %s, reaction %d ms, %d ms; %s, reaction %d ms, %d ms%s: %s\n", slip.cars[0].c_str(), int(slip.reaction[0]), int(slip.runs[0].Time()), slip.cars[1].c_str(),
                    int(slip.reaction[1]), int(slip.runs[1].Time()), slip.estimated ? " (estimated)" : "", slip.red ? "red light" : slip.Won() ? "won" : "lost");
        driver.ran();
        duel.Drive(driver.who, driver.next());
        return quarter::ShowDuelSlip(*ctx.window, slip);
    };
    RaceFlow flow;
    flow.title = "Drag race";
    flow.raceEndMode = base.hudMode;
    flow.carNames = {CarName(data, car.modelId), CarName(data, rival.carId)};
    flow.startAtOnce = flow.callerHandlesResults = true;
    RunRaceView(*ctx.window, ctx.panels, disc, vol, rd, 2, ro, view, &flow);
}

// Ours, in the machine test's place: the quarter mile (quarter_mile.h), alone or against a rival, once more for every A. The
// game itself drives, or the player, or the B-Spec driver.
// Its race is the 400 m test's, the line moved to 402.336 m from the start. The time goes into the car's history.
void RunQuarterMile(const DiscImage& disc, const GtfsVolume& vol, career::CareerState& s, const career::CareerData& data, const career::EventMenuData& menu, MenuRaceContext& ctx) {
    using namespace gt2::career;
    using history::Entry;
    if (s.garage.currentCar < 0) return;
    if (ctx.window) ShowLoading(*ctx.window, "Quarter mile");
    const EventInfoTable infos = BuildEventInfos(data, menu);
    const CourseInfoTable courses = ParseCourseInfo(vol.Read(".crsinfo"));
    auto sheet = std::make_unique<TuneSheet>();
    std::vector<uint8_t> scratch(0x400, 0);
    MachineTestRace m = PrepareMachineTest(s, data, menu, infos, courses, kQuarterMileEvent, *sheet, scratch.data());
    career::GarageCar& car = career::GarageCarAt(s.garage, s.garage.currentCar);
    car.wordA2 = 0; // no dirt
    RaceData rd;
    RaceOptions ro = ctx.race;
    LoadRaceBlock(disc, vol, m.raceBlock, m.settings, m.course, ro, rd);
    ro.manual = !(car.powerFlags & 0x4000); // a gearbox of fewer than 3 gears shifts by itself
    rd.transmissions.assign(1, uint8_t(ro.manual));
    ro.aiPlayer = false, ro.laps = 1, ro.countdown = true;
    rd.shell.mark = quarter::FinishMark(rd, ro);
    const quarter::Run best = quarter::Best(rd, ro, PedalTable(disc));

    quarter::Slip slip;
    slip.car = data.cars.Find(car.modelId) ? data.cars.Find(car.modelId)->Shown() : UnpackCarId(car.modelId);
    slip.power = HistoryPower(car.powerFlags & 0x3FFF);
    slip.trouble = TroubleOf(data.tables, car.config);
    {
        CarConfig config = car.config;
        sim::CarParams record{};
        BuildMenuRecord(data.tables, config, record);
        int16_t weight;
        std::memcpy(&weight, reinterpret_cast<const uint8_t*>(&record) + 0x5A, 2);
        slip.kg = weight;
    }
    RaceViewConfig view = ctx.view;
    view.hudMode = m.subMode;
    view.sponsorCategory = m.tag;
    view.bspec.reset(), view.pitCar = nullptr, view.fuel.reset();
    const auto readBefore = [&] {
        slip.before.clear();
        for (const Entry& e : history::Of(car))
            if (e.kind == Entry::kQuarter) slip.before.push_back({e.value, e.position / 10.0, e.day, int(std::lround(e.power)), quarter::WhoOf(e.text)});
    };
    const auto note = [&] { // the run into the car's history, and its place among all of them
        const quarter::Run& run = slip.run;
        std::printf("quarter mile: %s, %s, %.1f km/h, 0-100 %d ms, launch %d rpm, tried %s\n", quarter::NameOf(slip.who), quarter::Seconds(run.Time()).c_str(), run.Speed(), int(run.to100), run.plan.launchRpm, quarter::Seconds(best.Time()).c_str());
        career::feats::Restart(career::feats::kOneMorePull);
        if (run.Time() < 11000) career::feats::Unlock(career::feats::kTenSecond);
        career::lines::AfterQuarter(slip.reaction < 0 ? 0 : run.Time(), career::feats::CarNote("car", car));
        career::feats::Save();
        readBefore();
        Entry e;
        e.kind = Entry::kQuarter, e.day = s.record.days, e.value = run.Time(), e.position = int(std::lround(run.Speed() * 10)), e.laps = std::max(0, int(run.to100)), e.power = slip.power, e.text = quarter::NoteOf(slip.who);
        e.parts = FittedParts(data.tables, car.carId, car.config);
        const auto last = std::find_if(slip.before.rbegin(), slip.before.rend(), [&](const auto& old) { return old.who == slip.who; });
        if (slip.reaction >= 0 && (last == slip.before.rend() || last->ms != run.Time())) { // a perfect run takes the same time again: once is enough
            try {
                history::Add(car, e);
            } catch (const std::exception& error) {
                std::printf("quarter mile: %s\n", error.what());
                slip.trouble.insert(slip.trouble.begin(), "The time could not be saved.");
            }
        }
        slip.board.clear(), slip.place = -1;
        for (const history::Quarter& q : history::Quarters()) {
            if (slip.board.size() == quarter::kBoard) break;
            if (q.number == car.config.word7E && q.entry.value == run.Time() && q.entry.text == e.text && slip.reaction >= 0 && slip.place < 0) slip.place = int(slip.board.size());
            const CarInfoRecord* known = data.cars.Find(q.carId);
            slip.board.push_back({known ? known->Shown() : UnpackCarId(q.carId), q.entry.value, q.entry.position / 10.0, q.entry.laps, q.entry.day, int(std::lround(q.entry.power)), quarter::WhoOf(q.entry.text)});
        }
    };
    if (!ctx.window) {
        slip.run = best;
        if (slip.run.finished) note();
        return;
    }
    uint32_t dice = uint32_t(std::chrono::steady_clock::now().time_since_epoch().count());
    const auto skill = [&] { return bspec::SkillOf(bspec::Get(), bspec::kStrip, car.carId); };
    const auto driverOf = [&](quarter::Who who) {
        return QuarterDriver{who, [&, who] { return who == quarter::Who::kDriver ? quarter::DriveLike(best.plan, skill().total, dice += 7919u) : quarter::Driven{best.plan, 0}; },
                             [&, who] { if (who == quarter::Who::kDriver) bspec::Learn(bspec::kStrip, car.carId, quarter::kMetres / 1000, 0); }};
    };
    const auto pedals = PedalTable(disc);
    const auto timeTest = [&](const QuarterDriver& driver) {
        quarter::Duel run(pedals, dice += 104729u);
        run.Drive(driver.who, driver.next());
        slip.who = driver.who;
        RaceViewConfig alone = view;
        const auto quickest = [&] { // of the same driver
            alone.machineRecord = 0xFFFFFFFFu;
            for (const Entry& e : history::Of(car))
                if (e.kind == Entry::kQuarter && e.value > 0 && quarter::WhoOf(e.text) == driver.who) alone.machineRecord = std::min(alone.machineRecord, uint32_t(e.value));
        };
        quickest();
        alone.duel = &run;
        alone.duelAgain = [&] {
            slip.run = run.Result(0), slip.reaction = run.Reaction(0);
            if (!slip.run.finished) return false; // a car that does not get there
            note();
            driver.ran();
            run.Drive(driver.who, driver.next());
            quickest();
            return quarter::ShowSlip(*ctx.window, slip);
        };
        RaceData own = rd;
        RaceOptions options = ro;
        if (driver.who == quarter::Who::kYou) options.manual = s.garage.byte401A != 0 && ro.manual; // the player's gearbox
        own.transmissions.assign(1, uint8_t(options.manual));
        RaceFlow flow;
        flow.title = "Quarter mile";
        flow.raceEndMode = m.subMode;
        flow.carNames = {CarName(data, car.modelId)};
        flow.startAtOnce = flow.callerHandlesResults = true;
        RunRaceView(*ctx.window, ctx.panels, disc, vol, own, 1, options, alone, &flow);
    };
    std::vector<QuarterRival> cars;
    static quarter::Choice choice; // the drivers as the last time
    choice.rival = 0;
    while (true) {
        if (cars.empty()) cars = QuarterRivals(vol, s, data, rd, ro, pedals, best.Time(), dice += 7919u);
        const auto level = skill();
        char known[96];
        std::snprintf(known, sizeof known, "level %d, quarter mile %d%%, this car %d%%", level.level, int(level.course * 100), int(level.car * 100));
        quarter::Field field{slip.car, best.Time(), {{"Nobody, a time test", "", 0, 0, 0}}, known};
        for (const QuarterRival& r : cars) field.rivals.push_back(r.line);
        const auto asked = quarter::ChooseRival(*ctx.window, field, choice);
        if (asked == quarter::Asked::kBack) return;
        if (asked == quarter::Asked::kOthers) cars.clear();
        else if (choice.rival > 0) RunDuel(disc, vol, s, data, rd, ro, view, slip, cars[size_t(choice.rival) - 1], driverOf(choice.Drives()), dice += 104729u, ctx);
        else timeTest(driverOf(choice.Drives()));
    }
}

} // namespace

static const std::string kDriverLearnt = "Your driver has learnt something.";

RaceViewConfig::BSpec OwnDriver(const std::string& course, uint32_t carId, uint32_t seed) {
    const auto skill = career::bspec::SkillOf(career::bspec::Get(), course, carId);
    char about[96];
    std::snprintf(about, sizeof about, "driver level %d, track %d%%, car %d%%", skill.level, int(skill.course * 100), int(skill.car * 100));
    return {career::bspec::PersonaOf(skill, seed), about};
}

void DriveLog::Keep(CarConfig& config) const {
    if (trims.empty()) return;
    const dyno::Trim& last = trims.back().trim;
    if (last.tcs >= 0) fuel::SwitchTcs(config, last.tcs != 0);
    if (last.tcs > 0) config.tcsLevel = abs::WithLevel(config.tcsLevel, last.tcs);
    if (last.pops >= 0) {
        fuel::SetPops(config, last.pops);
        if (const auto map = dyno::Find(config.pad82); map && last.overrun && dyno::Overrun(*map) != last.overrun) // the word has room for two settings only: the map takes the degrees
            if (const uint16_t id = dyno::Save(dyno::WithPops(*map, last.pops, last.overrun))) config.pad82 = id;
    }
    if (last.valve >= 0) fuel::OpenValve(config, last.valve != 0);
}

std::optional<wear::PitCar> PitCarOf(const career::CareerState& state, const career::GarageCar& car, const CarParamTables& tables, int powerCap) {
    if (!car.config.word7E) return std::nullopt;
    try {
        wear::PitCar out;
        out.wear = wear::Of(car.config), out.parts = DynoPartsOf(tables, car.config), out.map = dyno::RunningMap(car.config, out.parts);
        CarConfig config = car.config;
        SetPowerCap(config, powerCap);
        sim::CarParams record{};
        career::BuildMenuRecord(tables, config, record);
        uint8_t figures[0x200]{};
        career::CarPowerFigures(record, figures);
        out.peakNm = (figures[4] | figures[5] << 8) * .980665;
        if (const auto row = FindCatalogueRow(tables, car.carId)) out.price = CarCatalogueAt(tables, *row).price;
        for (int k = 1; k <= 2; k++) out.partPrice[k] = career::FittedPartPrice(tables, car.carId, out.parts, wear::kService + k);
        out.money = state.garage.money;
        out.chassis = career::history::ChassisOf(car), out.kit = career::ChassisKitOf(tables, car);
        backyard::OddFit odd;
        for (const auto& l : career::history::LooseNow(tables, car)) {
            backyard::AddTrouble(odd, l.trouble);
            if (l.trouble < backyard::kTroubles) out.loose.push_back({backyard::kTrouble[l.trouble].name, backyard::kTrouble[l.trouble].text});
        }
        out.kit.odd = {odd.power, odd.shake, odd.brakes};
        return out;
    } catch (const std::exception& e) {
        std::printf("wear: %s\n", e.what());
        return std::nullopt;
    }
}

RaceViewConfig::Fuel FuelOf(career::CareerState& state, const CarParamTables& tables, const std::string& name) {
    namespace tank = career::tank;
    const auto car = [&state]() -> career::GarageCar& { return career::GarageCarAt(state.garage, state.garage.currentCar); };
    return {name, [car, &tables] { return tank::Of(tables, car()); },
            [car, &tables](double litres) { tank::Put(car(), tank::Capacity(tables, car().carId), litres); },
            // Nobody is left standing for want of a few credits.
            [&state](double litres) { state.garage.money = std::max<int64_t>(0, int64_t(state.garage.money) - tank::Price(litres)); },
            state.garage.currentCar >= 0 ? career::history::Km(car()) : 0, state.garage.currentCar >= 0 && career::history::TurnedBack(car())};
}

// Ours: the race for the achievements (game/career/achievements.h).
int PowerOf(sim::CarParams record) {
    uint8_t figures[0x200]{};
    return career::CarPowerFigures(record, figures);
}
void CountFeats(career::GarageCar& car, const CarParamTables& tables, const RaceData& rd, const RaceViewResult& r, int place, const wear::Wear& before, const chassis::Wear& chassisBefore, int racesBefore) {
    career::feats::Result f;
    const auto parts = DynoPartsOf(tables, car.config);
    f.race = r.feats, f.place = place, f.own = r.drivenSteps * 2 <= r.steps, f.racesBefore = racesBefore;
    f.diesel = parts.diesel, f.carburettor = parts.carburettor, f.backyard = parts.backyard != 0;
    f.bald = std::max(chassisBefore.front, chassisBefore.rear) >= .95;
    bool aggressive = dyno::RunningMap(car.config, parts).mode == dyno::kAggressive;
    for (const auto& t : r.drive.trims) aggressive |= t.trim.mode == dyno::kAggressive;
    f.wornOutAggressive = aggressive && before.engine < wear::kWornOut - 1e-6 && wear::Of(car.config).engine >= wear::kWornOut - 1e-6;
    for (size_t i = 0; i < rd.params.size(); i++) (i ? f.rivals.emplace_back() : f.power) = PowerOf(rd.params[i]);
    career::feats::AfterRace(f, car);
}

std::vector<std::string> NoteOwnRace(career::CareerState& s, const CarParamTables& tables, const std::string& course, double km, int laps, int position, const RaceViewResult& r, int powerCap) {
    std::vector<std::string> lines;
    if (s.garage.currentCar < 0) return lines;
    career::GarageCar& car = career::GarageCarAt(s.garage, s.garage.currentCar);
    career::history::Entry e;
    e.kind = career::history::Entry::kRace, e.day = s.record.days, e.position = position, e.laps = laps, e.text = course;
    e.value = int(std::lround(km * 10));
    career::history::Add(car, e);
    if (r.steps > 0 && r.drivenSteps > 0) {
        const auto level = [&] { return career::bspec::SkillOf(career::bspec::Get(), course, car.carId).level; };
        const int before = level();
        career::bspec::Learn(course, car.carId, km * std::min(1.0, double(r.drivenSteps) / r.steps), r.drivenSteps * 2 > r.steps ? position : 0);
        const int now = level();
        lines.push_back(now > before ? "Your driver is now level " + std::to_string(now) + "." : kDriverLearnt);
    }
    r.drive.Keep(car.config);
    for (std::string& note : WearCar(s, car, tables, km, r.repairs, r.drive, powerCap)) lines.push_back(std::move(note));
    return lines;
}

ReplayFile LicenceDemoReplay(const DiscImage& disc, const GtfsVolume& vol, int licence, int test, std::vector<uint8_t>* params) {
    if (licence < 0 || licence > 5 || test < 0 || test > 9) throw std::runtime_error("licence demo: no such test");
    const GuestImage exe = LoadExeImage(disc);
    std::string path; // 0x80010228: the path list 0x8009118C, entry 225 -> u16 0x801E2EF0 + 225 * 2 = 0x801E30B2
    for (uint32_t a = exe.Get<uint32_t>(0x8009118Cu + 225u * 4u); exe.Get<uint8_t>(a) != 0 && path.size() < 64; a++) path.push_back(char(exe.Get<uint8_t>(a)));
    if (!path.empty() && path[0] == '/') path.erase(0, 1);
    const GtfsEntry* first = vol.Find(path);
    if (!first) throw std::runtime_error("licence demo: no " + path + " in GT2.VOL");
    const uint32_t number = uint32_t(int32_t(first->index) + int32_t(exe.Get<int8_t>(0x80091C8Cu + uint32_t(licence))) * 10 + test); // 0x80069EF8
    const GtfsEntry* entry = nullptr;
    for (const GtfsEntry& e : vol.Files())
        if (e.index == number) entry = &e;
    if (!entry) throw std::runtime_error("licence demo: no VOL file " + std::to_string(number));
    const std::vector<uint8_t> bytes = vol.Read(*entry);
    constexpr size_t kStream = 0x801D5F84u - 0x801D585Cu, kParams = 0x801DA49Cu - 0x801D585Cu;
    if (bytes.size() < kParams + 0x1C0) throw std::runtime_error("licence demo: short file " + entry->path);
    ReplayFile r;
    std::copy(bytes.begin(), bytes.begin() + kReplayRaceBlockSize, r.raceBlock.begin());
    r.raceBlock[9] = 1; // 0x80069F28: 0x801D5865 = 1
    if (r.CarCount() > kReplayCars) throw std::runtime_error("licence demo: car count above 6");
    for (size_t i = 0; i < r.CarCount(); i++) {
        ReplayEntry e;
        std::copy(bytes.begin() + std::ptrdiff_t(kReplayRaceBlockSize + i * kReplayCarStride), bytes.begin() + std::ptrdiff_t(kReplayRaceBlockSize + (i + 1) * kReplayCarStride),
                  e.slot.begin());
        std::memcpy(&e.carId, e.slot.data(), 4);
        r.cars.push_back(e);
    }
    const size_t used = size_t(bytes[kStream + 0x10] | bytes[kStream + 0x11] << 8);
    if (kStream + 0x19 + used > kParams) throw std::runtime_error("licence demo: stream overruns the file");
    r.stream.assign(bytes.begin() + std::ptrdiff_t(kStream), bytes.begin() + std::ptrdiff_t(kStream + 0x19 + used));
    if (params) params->assign(bytes.begin() + std::ptrdiff_t(kParams), bytes.begin() + std::ptrdiff_t(kParams + 0x1C0));
    std::printf("licence demo: %s (VOL %u), %s, %d frames\n", entry->path.c_str(), number, r.EventName().c_str(), ReplayStream::FromBytes(r.stream).Frames());
    return r;
}

bool ParseLicenceLabel(const std::string& label, int& licence, int& test) {
    static const char* const kNames[] = {"S", "IA", "IB", "IC", "A", "B"};
    const size_t dash = label.find('-');
    if (dash == std::string::npos) return false;
    const std::string l = label.substr(0, dash);
    for (int i = 0; i < 6; i++)
        if (l == kNames[i]) {
            licence = i;
            test = std::atoi(label.c_str() + dash + 1) - 1;
            return test >= 0 && test <= 9;
        }
    return false;
}

bool RunNewRecordScreen(GameWindow& window, Panels& panels, std::string& name) {
    const RaceMenuAssets& assets = panels.MenuAssets(Panels::Screen::kLicence);
    screens::NewRecordView view(assets); // the race overlay's effects (0x80060840) are not played here: no player in this path
    view.Enter(name);
    float clear[3];
    std::copy(std::begin(window.Renderer().clearColor), std::end(window.Renderer().clearColor), clear);
    window.Renderer().clearColor[0] = window.Renderer().clearColor[1] = window.Renderer().clearColor[2] = 0.0f;
    RecordScreenPad input;
    bool ok = false;
    while (window.BeginFrame()) {
        const MenuListPad pad = input.Read(window);
        if (view.Update(&pad)) {
            name = view.keyboard.name;
            ok = true;
            PresentRecordFrame(window, panels, screens::BuildNewRecordFrame(assets, view.keyboard));
            break;
        }
        PresentRecordFrame(window, panels, screens::BuildNewRecordFrame(assets, view.keyboard));
    }
    std::copy(clear, clear + 3, window.Renderer().clearColor);
    std::printf("new record: %s \"%s\" (f%d)\n", ok ? "OK" : "window closed", view.keyboard.name.c_str(), window.Field());
    return ok;
}

void RunLicenceRecordsScreen(GameWindow& window, Panels& panels, const career::CareerState& career, int licence, int test) {
    const RaceMenuAssets& assets = panels.MenuAssets(Panels::Screen::kLicence);
    screens::RecordsView view(assets);
    view.Enter(licence, test);
    float clear[3];
    std::copy(std::begin(window.Renderer().clearColor), std::end(window.Renderer().clearColor), clear);
    window.Renderer().clearColor[0] = window.Renderer().clearColor[1] = window.Renderer().clearColor[2] = 0.0f;
    RecordScreenPad input;
    while (window.BeginFrame()) {
        MenuListPad pad = input.Read(window);
        if (window.Pressed(gt2::keys::kEscape)) pad.pressed |= menu_list_pad::kTriangle;
        if (view.Update(&pad)) break;
        PresentRecordFrame(window, panels, screens::BuildRecordsFrame(assets, view.State(career)));
    }
    std::copy(clear, clear + 3, window.Renderer().clearColor);
}

int RunCareerEvent(const DiscImage& disc, const GtfsVolume& vol, const CareerOptions& co, RaceOptions raceOptions, double seconds) {
    using namespace gt2::career;
    const std::vector<uint8_t> inputBytes = ReadFileBytes(co.savePath);
    CareerSave save = LoadCareer(co.savePath);
    const bool inputIsCard = inputBytes.size() >= 128 * 1024 && inputBytes[0] == 'M' && inputBytes[1] == 'C';
    std::printf("career %s: CRC %08X (%s); %s\n", co.savePath.c_str(), save.storedCrc, save.CrcOk() ? "ok" : "MISMATCH", DescribeCareer(save.state).c_str());
    { // round trip of the unchanged career: the same bytes as read
        std::vector<uint8_t> again;
        if (inputIsCard) {
            again = inputBytes;
            StoreCareerOnCard(again, save);
        } else {
            again = BuildCareerSaveFile(save);
        }
        std::printf("save round trip (unchanged career): %s\n", again == inputBytes ? "byte-identical" : "DIFFERS");
    }
    const CareerData data = CareerData::Load(disc, vol);
    const EventMenuData menu = EventMenuData::Load(data.ovl4);
    const EventInfoTable infos = BuildEventInfos(data, menu);
    const CareerState before = save.state;
    if (MachineTestMode(menu, co.eventName) >= 0) { // a machine test (no entry check: the map's page offers it to any current car)
        MenuRaceContext ctx;
        ctx.race = raceOptions;
        ctx.headlessSeconds = seconds;
        ctx.seed = co.seed;
        RunMachineTest(disc, vol, save.state, data, menu, co.eventName, ctx);
    } else {
    uint32_t message = 0;
    const int32_t entry = CheckEntry(data, menu, infos, save.state, co.eventName, message);
    std::printf("entry check (0x8001973C): %d %s (message 0x%08X)\n", entry, EntryText(entry), message);
    if (entry != 1 && !co.force) return 1;
    RunEventHeadless(disc, vol, data, menu, save.state, co.eventName, co.seed, raceOptions, seconds);
    }
    std::printf("career before: %s\ncareer after:  %s\n", DescribeCareer(before).c_str(), DescribeCareer(save.state).c_str());
    if (!co.saveOut.empty()) {
        SaveCareer(co.saveOut, save, inputIsCard ? std::span<const uint8_t>(inputBytes) : std::span<const uint8_t>());
        const CareerSave reread = LoadCareer(co.saveOut);
        const bool same = gt2::career::CareerStatesEqual(reread.state, save.state);
        std::printf("saved %s: CRC %08X (%s), reloaded state %s\n", co.saveOut.c_str(), reread.storedCrc, reread.CrcOk() ? "ok" : "MISMATCH", same ? "identical" : "DIFFERS");
        if (!same || !reread.CrcOk()) return 1;
    }
    return 0;
}

bool RunMenuRace(const DiscImage& disc, const GtfsVolume& vol, career::CareerSave& save, const std::string& name, int racePath, MenuRaceContext& ctx) {
    using namespace gt2::career;
    CareerState& s = save.state;
    const CareerData data = CareerData::Load(disc, vol);
    const EventMenuData menu = EventMenuData::Load(data.ovl4);
    std::printf("career before: %s\n", DescribeCareer(s).c_str());
    struct SoundScope { // the race overlay screens' effects while this race runs (Panels::Sound), closed for the menus
        Panels* panels;
        SoundScope(Panels* p, bool on) : panels(p) {
            if (panels) panels->SetSound(on);
        }
        ~SoundScope() {
            if (panels) panels->CloseSound();
        }
    } soundScope(ctx.panels, ctx.view.sound && ctx.window != nullptr);
    // The race options of THIS career (+0xAE replay info, +0xAF camera position, +0xB0 chase view, +0xB1 course map, +0xB2
    // view angle, +0xB3 / +0xB4 volumes): the race overlay reads the career block (0x801C98E0 + offset), not the settings
    // file the process started with - a change on the title's OPTIONS page reaches the next race of the menus.
    const shell::PcSettings* startupSettings = ctx.view.pcSettings;
    shell::PcSettings raceSettings = startupSettings ? *startupSettings : shell::PcSettings{};
    raceSettings.options = shell::ReadGameOptions(s);
    raceSettings.haveCareerOptions = true;
    ctx.view.pcSettings = &raceSettings;
    ctx.view.keepMusicVolume = [&s, &raceSettings](uint8_t volume) { shell::SetOptionValue(s, shell::kMusicVolume, volume), raceSettings.options.musicVolume = volume; };
    struct RestoreSettings { // ctx outlives this call: do not leave it pointing at the local
        MenuRaceContext& c;
        const shell::PcSettings* previous;
        ~RestoreSettings() { c.view.pcSettings = previous, c.view.keepMusicVolume = {}; }
    } restoreSettings{ctx, startupSettings};

    // ---- licence tests (names starting with 'L'; the menus checked the entry with 0x80019B88)
    if (!name.empty() && name[0] == 'L') {
        const LicenseData lic = LicenseData::Load(vol);
        AdvanceDay(s); // 0x80013628: licence tests count as races for the day counter (retries / other tests of the overlay do not)
        // The race overlay's licence menu can switch to another test of the licence (its selector, row 0): the race of that
        // test is built like the first (0x8004E320 -> 0x8004C7A0 = ovl4 0x80010078's code) and started at once.
        std::string testName = name;
        bool startAtOnce = false;
        for (;;) {
        const LicenseTest test = lic.Test(testName);
        const int32_t licence = LicenceOfTest(menu, testName);
        int32_t testIndex = 0;
        if (!LicenceTestOfName(testName, testIndex)) throw std::runtime_error("licence test name " + testName + " has no test number");
        int nextTest = -1; // the selector's test when the view ended with it (kChangeTest / a demonstration of it)
        static const char* const kLicenceNames[] = {"S", "IA", "IB", "IC", "A", "B"};
        std::printf("licence test %s: licence %s (race block +0x0B = %d), test %d (+0x0C), course %s, car %s, type %u\n", testName.c_str(), kLicenceNames[licence], licence, testIndex,
                    test.course.c_str(), UnpackCarId(lic.RaceCar(test).carId).c_str(), test.Type());
        // 0x80013864: the menus prepare the prize block before a licence test with 0x80018C8C(block, name): for a licence
        // name (0x80018608) 0x80018C14 finds the licence of the prefix and the format of ovl4 0x80050C1C with 0 names its
        // FIRST test ("LJB00"), whose row (+0x78 prizes, +0x84 prize cars, +0x98 bonus: the event row layout) builds the
        // block like an event's (seed: the VSync counter). 0x8004DF04 gives prize car 0 when the licence becomes all gold.
        PrizeBlock licencePrizes{};
        {
            const LicenseTest first = lic.Test(testName.substr(0, 3) + "00");
            const RaceEvent row = ParseRaceEvent(first.bytes, lic.Names(), first.row);
            auto prizeSheet = std::make_unique<TuneSheet>();
            std::vector<uint8_t> prizeScratch(0x400, 0);
            PreparePrizes(licencePrizes, row, ctx.seed, data, *prizeSheet, BuildScratch{prizeScratch.data()});
            if (licencePrizes.prizeCarCount > 0)
                std::printf("licence %s: all-gold prize car %s (row %s +0x84)\n", kLicenceNames[licence], UnpackCarId(licencePrizes.prizeCars[0].modelId).c_str(), first.name.c_str());
        }
        RaceData rd;
        DataOptions options;
        options.license = &test;
        LoadRaceTrack(disc, vol, test.course, options, rd);
        BuildLicenseCar(vol, lic, test, rd);
        RaceOptions ro = ctx.race;
        ro.laps = 255; // the licence dump's lap count (0x801D586B)
        ro.license = &test;
        const std::string label = std::string(kLicenceNames[licence]) + "-" + std::to_string(testIndex + 1);
        std::optional<RaceFlow::LicenceBonus> licenceBonus; // 0x8004E104's W+0 / W+0x2C -> the BONUS view 0x8005B4B8
        auto recordResult = [&](int32_t result, uint32_t time) {
            std::vector<std::string> lines;
            licenceBonus.reset();
            static const char* const kFail[] = {"", "", "", "Failed - past the end of the box", "Failed - off the course", "Failed - hit the wall"};
            if (result == sim::kLicenseResultPass) lines.push_back("Passed  " + FormatMs(int32_t(time)));
            else lines.push_back(result >= 3 && result <= 5 ? kFail[result] : "Failed");
            lines.push_back("Gold " + FormatMs(int32_t(test.MedalTime(1))) + "  Silver " + FormatMs(int32_t(test.MedalTime(2))) + "  Bronze " + FormatMs(int32_t(test.MedalTime(3))));
            if (result != sim::kLicenseResultPass) return lines;
            const bool heldBefore = LicenceHeld(s, licence), goldBefore = LicenceAllGold(s, licence);
            const int32_t prize = RecordLicenceResult(s, licence, testIndex, time, test.settings.data()); // ovl0 0x8004DD80
            static const char* const kPrize[] = {"no prize", "passed (fourth prize)", "BRONZE", "SILVER", "GOLD"};
            const LicenceTestRecord& rec = s.licences[licence][testIndex];
            std::printf("licence %s: prize %d (%s), career record +1 = %d, +2 = %u (0x8004DD80)\n", label.c_str(), prize, kPrize[std::clamp(prize, 0, 4)], int(int8_t(rec.passed)),
                        rec.byte2);
            lines.push_back(std::string("Prize  ") + kPrize[std::clamp(prize, 0, 4)]);
            const bool licenceWon = !heldBefore && LicenceHeld(s, licence); // W+0
            bool carWon = false;                                             // W+0x2C
            if (licenceWon) lines.push_back(std::string("Licence ") + kLicenceNames[licence] + " obtained!");
            if (!goldBefore && LicenceAllGold(s, licence)) {
                // 0x8004E104 -> 0x8004DF04: prize block car 0 (0x801D55CC) into the garage (0x8005E7F0; full garage: no car).
                const int32_t added = AddPreparedCar(s.garage, licencePrizes.prizeCars[0]);
                carWon = added != 0;
                lines.push_back(added ? "All gold! Prize car added to the garage" : "All gold! (the garage is full: no prize car)");
                std::printf("licence %s: all tests gold - prize car %s %s (0x8004DF04)\n", kLicenceNames[licence], UnpackCarId(licencePrizes.prizeCars[0].modelId).c_str(),
                            added ? "added" : "not added (garage full)");
            }
            if (licenceWon || carWon) licenceBonus = RaceFlow::LicenceBonus{licence, licenceWon, carWon};
            return lines;
        };
        if (!ctx.window) { // headless: the stand-in test driver
            sim::RaceSim race;
            SetupRace(race, rd, 1, ro);
            std::vector<sim::PadRecord> pads(1);
            for (int step = 0; step < int(ctx.headlessSeconds * 30); step++) {
                pads[0] = ro.aiPlayer ? sim::PadRecord{} : LicenseDriverPad(race, test, ro.licenseDecel);
                race.Step(pads.data());
                if (race.CarAt(0).body.finishFlag != 0) break;
            }
            const sim::RaceShellState& st = race.Shell().State();
            for (const std::string& line : recordResult(st.licenseResult, st.licenseTime)) std::printf("  %s\n", line.c_str());
            if (st.licenseResult == sim::kLicenseResultPass) { // 0x8004E104 -> 0x8005DE8C; the name entry needs the window
                const int32_t rank = LicenceRecordRank(s.licences[licence][testIndex], LicenceLapRecord(st.licenseTime));
                if (rank >= 0) std::printf("licence %s: the time ranks %d of 5 (NEW RECORD) - headless: no name entry, not stored\n", label.c_str(), rank + 1);
            }
        } else {
            RaceFlow flow;
            flow.title = "Licence " + label + " (" + testName + ")";
            flow.licence = true;
            flow.raceEndMode = 3; // 0x801D5866 of a licence test
            for (uint32_t k = 0; k < 4; k++) flow.medalTimes[k] = test.MedalTime(k + 1); // 0x8003D7B8(record + 0x44, 1..4)
            { // 0x8002B170: a fourth prize counts for a never-passed test whose fourth-prize count reaches record + 0x74
                const LicenceTestRecord& rec = s.licences[licence][testIndex];
                flow.fourthPrizeCounts = int8_t(rec.passed) == 0 && uint32_t(rec.byte2) + 1 == uint32_t(test.settings[0x30]);
            }
            flow.carNames = {CarName(data, lic.RaceCar(test).carId)};
            if (ctx.panels) { // the race overlay's licence test menu (0x8004F474)
                // The menu of test t (0x8004CCF8: license_info_us; 0x8004CA90: the test record's launch speed and medal times;
                // 0x8004D7D0: the test's car of the menus' table 0x801DA4B8 + t * 0x44 + licence * 0x2A8: name, power, drive).
                auto menuOfTest = [&, licence](int t) {
                    gt2::screens::LicenceMenuState m = gt2::screens::LicenceMenuDefaults(ctx.panels->MenuAssets(Panels::Screen::kLicence), licence, t);
                    const LicenseTest other = t == testIndex ? test : lic.Test(LicenceTestName(testName, t));
                    RaceData carData;
                    if (t == testIndex) carData.params = rd.params;
                    else BuildLicenseCar(vol, lic, other, carData);
                    m.carName = CarName(data, lic.RaceCar(other).carId);
                    std::vector<uint8_t> figures(0x6C, 0);
                    m.carPower = int16_t(career::CarPowerFigures(carData.params[0], figures.data())); // max power (0x80075328), shown * 1000 / 0x3F6
                    m.carDrive = int16_t(carData.params[0].driveType);
                    m.launchSpeed = other.settings[0];
                    for (uint32_t k = 0; k < 3; k++) m.medalTimes[k] = other.MedalTime(k + 1);
                    for (size_t k = 0; k < 10; k++) m.medals[k] = uint8_t(s.licences[licence][k].passed);
                    m.bestTime = s.licences[licence][t].times[0].time[0];
                    return m;
                };
                flow.licenceMenu = menuOfTest(testIndex);
                flow.licenceMenuOfTest = menuOfTest;
                // "Records ..." (row 3): the RECORD view of the selector's test (0x8004FDC4: block + 0x4B8; left / right = the
                // other tests of the licence).
                flow.records = [&, licence] { RunLicenceRecordsScreen(*ctx.window, *ctx.panels, s, licence, flow.licenceMenu ? flow.licenceMenu->test : testIndex); };
                flow.transmission = &s.garage.byte401A; // 0x801D156E: the TRANSMISSION bar of Start (0x8004EEB0)
                flow.startAtOnce = startAtOnce;
            }
            flow.info.push_back(CourseDisplayName(vol, rd) + "  -  " + CarName(data, lic.RaceCar(test).carId));
            flow.info.push_back("Gold " + FormatMs(int32_t(test.MedalTime(1))) + "  Silver " + FormatMs(int32_t(test.MedalTime(2))) + "  Bronze " +
                                FormatMs(int32_t(test.MedalTime(3))));
            static const char* const kPrize[] = {"-", "passed", "bronze", "silver", "gold"};
            const int8_t held = int8_t(s.licences[licence][testIndex].passed);
            flow.info.push_back(std::string("Your best  ") + (held >= 0 && held <= 4 ? kPrize[held] : "?"));
            flow.finished = [&](const RaceViewResult& r) {
                std::vector<std::string> lines = recordResult(r.licenseResult, r.licenseTime);
                if (r.licenseResult == sim::kLicenseResultPass) {
                    // 0x8004E104: a passed time that ranks among the test's five best (0x8005DE8C) opens NEW RECORD
                    // (0x8005B494); OK stores it with the entered name (0x8005DEFC). Ours: right after the race task.
                    const career::TimeRecord lap = LicenceLapRecord(r.licenseTime);
                    LicenceTestRecord& best = s.licences[licence][testIndex];
                    const int32_t rank = LicenceRecordRank(best, lap);
                    if (rank >= 0 && ctx.panels) {
                        std::string entered = EnteredName(s);
                        if (RunNewRecordScreen(*ctx.window, *ctx.panels, entered)) {
                            SetEnteredName(s, entered);
                            StoreLicenceRecord(best, lap, entered);
                            lines.push_back("New record  " + std::to_string(rank + 1) + ".  " + entered);
                            std::printf("licence %s: new record %d of 5 \"%s\" (0x8005DEFC)\n", label.c_str(), rank + 1, entered.c_str());
                        }
                    }
                    if (flow.licenceMenu) {
                        for (size_t t = 0; t < 10; t++) flow.licenceMenu->medals[t] = uint8_t(s.licences[licence][t].passed);
                        flow.licenceMenu->bestTime = s.licences[licence][testIndex].times[0].time[0];
                    }
                }
                const LicenceTestRecord& rec = s.licences[licence][testIndex]; // for the next try's display
                flow.fourthPrizeCounts = int8_t(rec.passed) == 0 && uint32_t(rec.byte2) + 1 == uint32_t(test.settings[0x30]);
                flow.licenceBonus = licenceBonus; // this test completed the licence / added the all-gold car: the BONUS view
                return lines;
            };
            if (ctx.panels) {
                // The BONUS's "Save Game?" bar: SAVE GAME (the card manager's view 0x8005B588).
                flow.saveGame = [&] { RunSaveGameScreen(*ctx.window, *ctx.panels, disc, vol, s, ctx.card1Path, ctx.card2Path); };
                // "Save Replay ..." (row 4, code -2): the card manager's view 0x8005B51C with the last run's replay.
                flow.saveReplay = [&](const ReplayFile& replay, const sim::PlayerResults& results) {
                    ReplayFile f = replay;
                    MenuRaceBlock(f, s);
                    SetSponsorCategory(f, test.tag);
                    f.raceBlock[0xB] = uint8_t(licence);   // 0x801D5867 (ovl4 0x80010078)
                    f.raceBlock[0xC] = uint8_t(testIndex); // 0x801D5868
                    if (!f.cars.empty()) std::fill(f.cars[0].slot.begin() + 0x90, f.cars[0].slot.end(), uint8_t(0)); // the licence car's slot has no name (captured)
                    const std::array<uint8_t, 0x10> tail = LicenceRaceTail();
                    LentMenu lent;
                    lent.view = flow.lentMenu;
                    lent.resetup = flow.resetupMenu;
                    RunSaveReplayScreen(*ctx.window, *ctx.panels, disc, vol, Panels::Screen::kLicence, f, rd.params[0], results, ctx.card1Path, ctx.card2Path, &tail, lent);
                };
                flow.demonstration = true; // row 5 (code -5): the test's demo run (LicenceDemoReplay)
            }
            RaceViewConfig view = ctx.view;
            view.hudMode = 3;
            view.sponsorCategory = test.tag; // race block + 0x44 with + 9 = 1 (0x80010078): 0x800275E8's category ("0": no boards)
            for (;;) {
                const RaceViewResult r = RunRaceView(*ctx.window, ctx.panels, disc, vol, rd, 1, ro, view, &flow);
                if (r.exit == RaceExit::kClosed) std::printf("licence %s: the window was closed\n", label.c_str());
                if (r.exit == RaceExit::kChangeTest) { // Start on another test of the selector: that test's race at once
                    nextTest = r.licenceTest;
                    startAtOnce = true;
                    std::printf("licence %s: the selector's test %d is started (0x8004E320 -> 0x8004C7A0)\n", label.c_str(), nextTest + 1);
                    break;
                }
                if (r.exit != RaceExit::kDemonstration) break;
                // 0x8004E494: the demo file into 0x801D585C (its parameter record to 0x801DE8BA), M+0x240 = 0, code 0 -> the replay
                // state; its end (or its pause's Exit) -> 0x80017A28 -> the licence menu again (the Replay row off: no race of ours).
                // The selector's test (block + 0x4B8): a race block of another test is built first (0x8004C7A0), so the menu
                // after the demonstration is that test's.
                const int demoTest = r.licenceTest >= 0 ? r.licenceTest : testIndex;
                ReplayFile demo = LicenceDemoReplay(disc, vol, licence, demoTest);
                RaceData demoData;
                RaceOptions demoOptions = ctx.race;
                LoadReplayRace(disc, vol, demo, demoData, demoOptions);
                RaceViewConfig demoView = ctx.view;
                demoView.hudMode = 3;
                demoView.replay = &demo;
                demoView.replayEndLeaves = true;
                demoView.replayOut.clear();
                demoView.sponsorCategory = SponsorCategoryOf(demo); // the demo file's race block (+ 9, + 0x44)
                demoView.sponsorSeed = demo.SponsorSeed(); // race block + 0x54
                demoView.sponsorSeedGiven = true;
                const RaceViewResult d = RunRaceView(*ctx.window, ctx.panels, disc, vol, demoData, demoData.params.size(), demoOptions, demoView, nullptr);
                std::printf("licence %s: the demonstration ended after %d steps\n", label.c_str(), d.steps);
                if (d.exit == RaceExit::kClosed || ctx.window->Closed()) break;
                if (demoTest != testIndex) { // the menu of the demonstrated test
                    nextTest = demoTest;
                    startAtOnce = false;
                    break;
                }
            }
        }
        if (nextTest >= 0 && ctx.window && !ctx.window->Closed()) {
            testName = LicenceTestName(testName, nextTest);
            continue;
        }
        break;
        }
        std::printf("career after:  %s\n", DescribeCareer(s).c_str());
        return true;
    }

    if (name == kRacingLicenceRace) {
        RunRacingLicence(disc, vol, s, data, ctx);
        return true;
    }
    if (name == kQuarterMileRace) {
        RunQuarterMile(disc, vol, s, data, menu, ctx);
        return true;
    }
    // ---- the machine test (ovl4 0x8001861C: G400 / G1000 / GMAX -> race sub-modes 7 / 8 / 9, set up by 0x80012C6C)
    if (MachineTestMode(menu, name) >= 0) {
        RunMachineTest(disc, vol, s, data, menu, name, ctx);
        std::printf("career after:  %s\n", DescribeCareer(s).c_str());
        return true;
    }

    // ---- the map's Demo item (race path 3): the event's full race, every entry AI driven (ovl0 sub-mode 12:
    // 0x80017784 starts it at once; 0x80017A28 leaves for the map without a result), no entry check.
    if (IsMapDemoRace(racePath)) {
        std::unique_ptr<EventPlan> plan = PrepareEvent(disc, vol, data, menu, s, name, ctx.seed, true);
        RaceData rd;
        BuildEventRace(disc, vol, data, *plan, 0, rd);
        // Sub-mode 12 runs as a demo race: the GT loop's demo byte (loop + 0 = 1) sends it through the replay run
        // (state 11 -> 12, task + 0x2E8 = 1), so 0x800A951C is set at 0x8001584C - the trackside cameras (0x800109FC)
        // and the demo's rules (no result, no race music).
        rd.constants.flag800A951C = 1;
        RaceOptions ro = ctx.race;
        ro.laps = RaceLaps(*plan, 0);
        ro.aiPlayer = true; // the event's AI demonstrates the race: no player car from the garage

        const std::string course = CourseDisplayName(vol, rd);
        if (!ctx.window) { // headless: the AI runs the event's field
            std::printf("demo %s: race demonstration on %s, %zu car(s), %u lap(s)\n", name.c_str(), course.c_str(), plan->grid.size(), unsigned(ro.laps));
            RunHeadlessRace(rd, plan->grid.size(), ro, ctx.headlessSeconds);
        } else {
            RaceFlow flow;
            flow.title = name;
            if (ctx.panels) { // the overlay's race view (no menu: the demonstration starts at once)
                flow.eventMenu = gt2::screens::EventMenuState{};
                flow.eventMenu->course = course;
            }
            flow.startAtOnce = true;
            flow.mapDemo = true;
            for (const career::GridCar& gc : plan->grid) flow.carNames.push_back(CarName(data, gc.carId));
            RaceViewConfig view = ctx.view;
            view.hudMode = 2; // the event race's HUD (sub-mode 12 uses the race block fields of a scored event)
            view.sponsorCategory = plan->event.tag; // race block + 0x44 with + 9 = 1: 0x800275E8's category
            const RaceViewResult r = RunRaceView(*ctx.window, ctx.panels, disc, vol, rd, plan->grid.size(), ro, view, &flow);
            std::printf("demo %s: the race demonstration ended (%s)\n", name.c_str(), r.exit == RaceExit::kClosed ? "window closed" : "Exit");
        }
        std::printf("career after:  %s\n", DescribeCareer(s).c_str());
        return true;
    }

    // ---- events and championships
    int powerCap = 0; // ours: the player agreed in the menus that the ECU holds a car over the limit down to it (PS)
    if (racePath == 2) { // the menus checked the entry (0x8001973C); again here only to report it
        const EventInfoTable infos = BuildEventInfos(data, menu);
        uint32_t message = 0;
        int32_t entry = CheckEntry(data, menu, infos, s, name, message);
        std::printf("entry check (0x8001973C): %d %s\n", entry, EntryText(entry));
        if (entry == -7 && ctx.window && PowerCapEcuOf(data.tables, career::GarageCarAt(s.garage, s.garage.currentCar).config) == PowerCapEcu::kOpen &&
            (entry = CheckEntry(data, menu, infos, s, name, message, true)) == 1) {
            powerCap = infos.infos.at(size_t(career::MenuEventIndex(menu, name))).powerLimit;
            std::printf("the ECU holds the car down to %d PS for this event\n", powerCap);
        }
        if (entry != 1) return false;
    }
    if (!ctx.window) {
        RunEventHeadless(disc, vol, data, menu, s, name, ctx.seed, ctx.race, ctx.headlessSeconds);
        std::printf("career after:  %s\n", DescribeCareer(s).c_str());
        return true;
    }
    ShowLoading(*ctx.window, "GT mode race");
    std::unique_ptr<EventPlan> plan = PrepareEvent(disc, vol, data, menu, s, name, ctx.seed);
    LoadingMark("the rivals");
    if (OverlayGt4ModelSet()) { // ours: the models are read while the course and the rest are set up
        std::vector<std::string> ids;
        for (const career::GridCar& gc : plan->grid) ids.push_back(UnpackCarId(data.tables.RowAs<RacingModifyRow>(kTableRacingModify, gc.config.racingModify).modelId));
        StartModelSetPreload(gt4ModelSetRoot, gt2::os::DataRoot() / "gt4-preload-recent.txt"); // running since the title, as a rule
        PreloadRaceCars(gt4ModelSetRoot, ids);
    }
    SetPowerCap(plan->grid[0].config, powerCap); // the race's copy: the garage car keeps its power
    ctx.view.ghostOption = s.options[0xB4]; // career + 0xB5 (0x801C9995): the ghost look of a dirt event's opponent
    career::GarageCar& car = gt2::career::GarageCarAt(s.garage, s.garage.currentCar);
    std::array<uint8_t, 0x10> eventTail{};
    {
        const EventInfoTable infos = BuildEventInfos(data, menu);
        const std::string prefix = plan->name.substr(0, std::min<size_t>(3, plan->name.size()));
        const career::EventInfo info = plan->resultIndex >= 0 && size_t(plan->resultIndex) < infos.infos.size() ? infos.infos[size_t(plan->resultIndex)] : career::EventInfo{};
        eventTail = EventRaceTail(plan->resultIndex, prefix == menu.prefixes[2], s.garage.currentCar, info, (car.powerFlags & 0x4000) != 0);
    }
    SettingsScreen settings(car, data);
    if (ctx.partName) settings.SetPartNames([&ctx, id = car.carId](int part) { return ctx.partName(id, part); });
    // CHANGE PARTS reads the race block's + 0x586 (the event's power limit) and + 0x588 (course flags: bit 0 tarmac tyres, bits 1..2
    // the aspiration rules) - the tail the menus leave (EventRaceTail, 0x80019578 / 0x800195BC / 0x800194FC).
    settings.SetRaceLimits(int16_t(eventTail[0xA] | eventTail[0xB] << 8), uint16_t(eventTail[0xC] | eventTail[0xD] << 8), powerCap > 0);
    uint32_t clock = ctx.seed;
    bool completed = true;
    int racesWon = 0;
    for (int32_t race = 0; race < plan->races; race++) {
        RaceData rd;
        BuildEventRace(disc, vol, data, *plan, race, rd);
        rd.dirtLevel = car.wordA2 = 0; // 0x80017784: race block + 0x58 = the garage car's + 0xA2 (+ 0x582 / + 0x584 >= 0)
        RaceOptions ro = ctx.race;
        ro.laps = EffectiveLaps(*plan, race, ro.laps);
        RaceFlow flow;
        flow.raceStarted = [&] { AddRaceEntry(s.record); }; // 0x80017500: Test Run / Start Race, every race of a series
        flow.raceEnded = [&](const RaceViewResult&) { // 0x80017964: the player's dirt back into the garage car
            car.wordA2 = 0; // ours: no car wash any more (the dyno took its place), so the cars stay clean
            rd.dirtLevel = 0;
        };
        flow.title = plan->championship ? std::string(plan->series.names[race]) + "  (race " + std::to_string(race + 1) + " of " + std::to_string(plan->races) + ")" : name;
        flow.info.push_back(CourseDisplayName(vol, rd) + ", " + std::to_string(ro.laps) + " lap(s), " + std::to_string(plan->grid.size()) + " cars");
        flow.info.push_back("Your car  " + CarName(data, car.modelId));
        flow.info.push_back("Prize for 1st  " + MenuThousands(uint32_t(plan->prizes.prize[0])) + " cr");
        flow.settings = &settings;
        // Ours: what our page of this menu shows (event_card.h).
        const auto powerOf = [&](size_t slot) {
            sim::CarParams record = rd.params[slot];
            std::vector<uint8_t> figures(0x6C, 0);
            return int(career::CarPowerFigures(record, figures.data()));
        };
        EventCardInfo card;
        SetCourse(card, rd.track);
        card.course = CourseDisplayName(vol, rd), card.laps = int(ro.laps), card.race = race, card.races = plan->races;
        for (size_t i = 0; i < std::min(rd.params.size(), plan->grid.size()); i++) card.field.push_back({CarName(data, plan->grid[i].carId), powerOf(i)});
        card.mass = rd.params[0].weightKg, card.drive = rd.params[0].driveType, card.powerLimit = plan->event.powerLimit;
        for (size_t i = 0; i < card.prizes.size(); i++) card.prizes[i] = int(plan->prizes.prize[i]);
        flow.settingsChanged = [&] { // 0x80056FF0 wrote the garage slot; the race slot's configuration follows (flags | 0x40)
            plan->grid[0].config = car.config;
            plan->grid[0].config.flags = uint8_t(plan->grid[0].config.flags | 0x40);
            SetPowerCap(plan->grid[0].config, powerCap);
            CarConfig config = plan->grid[0].config;
            rd.configs[0] = config; // ours: the gauges, the smoke and the rims read it
            rd.params[0] = BuildCarParams(vol, data.tables, config);
            rd.bodies[0] = CarBodyOf(vol, data.tables, config); // a racing modification changes the body model
            rd.sound[0].soundId = extras::SoundIdOf(data.tables, config);
            rd.sound[0].exhaustByte = backyard::ExhaustSound(config);
            rd.sound[0].turbo = (config.flags & 2) != 0;
            if (flow.eventCard) flow.eventCard->field[0].power = powerOf(0), flow.eventCard->mass = rd.params[0].weightKg;
        };
        flow.continueLabel = plan->championship && race + 1 < plan->races ? "Next race" : "Continue";
        // 0x801D5866: "Start Race" of the event menu sets sub-mode 2 for a road event race, single or series (ovl0
        // 0x800178B0 -> 0x8001710C writes race block +0xA; watched in the capture route of CBM0001, a single race); a
        // dirt event's block is mode 11, whose results are the RALLY table.
        flow.raceEndMode = plan->dirt ? 11 : 2;
        // A replay of this race as Save Replay packs it (0x801D585C as the menus / 0x80017098 left it): the options' copies, the
        // race's name (+ 0x10, ovl4 0x8005E548 / the event), and in a Test Run (one car) the other five entries kept with + 0x8C = 0.
        auto eventReplay = [&](const ReplayFile& replay) {
            ReplayFile f = replay;
            MenuRaceBlock(f, s);
            SetSponsorCategory(f, plan->event.tag);
            const std::string raceName = plan->championship ? std::string(plan->series.names[race]) : name;
            std::fill(f.raceBlock.begin() + 0x10, f.raceBlock.begin() + 0x20, uint8_t(0));
            for (size_t k = 0; k < raceName.size() && k < 15; k++) f.raceBlock[0x10 + k] = uint8_t(raceName[k]);
            if (f.CarCount() == 1 && plan->grid.size() > 1) {
                const ReplayFile all = BuildReplayFile(vol, rd, plan->grid.size(), ro, ReplayStream::FromBytes(replay.stream));
                for (size_t i = 1; i < all.cars.size(); i++) {
                    ReplayEntry e = all.cars[i];
                    e.slot[0x8C] = 0;
                    f.cars.push_back(e);
                }
            }
            return f;
        };
        if (ctx.panels) { // the race overlay's event menu (0x800585C0, "SINGLE RACE")
            gt2::screens::EventMenuState m;
            m.course = CourseDisplayName(vol, rd);
            // The view's title: "SINGLE RACE" (0x801C6E29, captured); a championship race: the view image's own title
            // "SESSION %d" (0x801C78DE) with the race number (not captured: see docs/formats/race_screens.md).
            const gt2::RaceMenuAssets& menuAssets = ctx.panels->MenuAssets(Panels::Screen::kSettings);
            char title[64];
            std::snprintf(title, sizeof title, menuAssets.Text(plan->championship ? 0x801C78DEu : 0x801C6E29u).c_str(), race + 1);
            m.title = title;
            flow.eventMenu = m;
            flow.eventCard = card;
            // "Save Replay ..." (row 3, code -2 -> view 0x8005B51C) after a Test Run; the menu's car (M+0x241) is race slot 0's.
            flow.saveReplay = [&](const ReplayFile& replay, const sim::PlayerResults& results) {
                LentMenu lent;
                lent.view = flow.lentMenu;
                lent.resetup = flow.resetupMenu;
                lent.carId = flow.menuCarId, lent.paint = flow.menuCarPaint;
                RunSaveReplayScreen(*ctx.window, *ctx.panels, disc, vol, Panels::Screen::kSettings, eventReplay(replay), rd.params[0], results, ctx.card1Path, ctx.card2Path,
                                    &eventTail, lent);
            };
            flow.menuCarId = plan->grid[0].carId;
            flow.menuCarPaint = int(PaintIndexOf(data, plan->grid[0].carId, special::With(uint8_t(plan->grid[0].paint), plan->grid[0].special)));
            // TRANSMISSION before Test Run / Start Race (0x80058108) unless race block + 0x588 bit 3: the race overlay's entry
            // 0x80011F64 copies the garage car's + 0x98 bit 14 there (0x800178E4: a gearbox of fewer than 3 gears).
            flow.transmission = &s.garage.byte401A;
            flow.transmissionDialog = (car.powerFlags & 0x4000) == 0;
        }
        flow.seriesRaces = plan->races;
        flow.seriesPoints.assign(plan->standings.pointsTotal.begin(), plan->standings.pointsTotal.begin() + plan->grid.size());
        for (const career::GridCar& gc : plan->grid) flow.carNames.push_back(CarName(data, gc.carId));
        std::optional<career::RaceOutcome> outcome; // for the post-race views
        const std::string historyCourse = CourseDisplayName(vol, rd);
        const int historyLaps = int(EffectiveLaps(*plan, race, 0));
        std::vector<std::string> notes; // ours: what the race did to the car and the driver
        wear::Wear wornBefore;
        chassis::Wear chassisBefore;
        double racedKm = 0;
        flow.finished = [&](const RaceViewResult& r) {
            EventRaceOutcome o;
            o.finished = r.finished;
            o.position = r.position;
            o.orderPosition = r.orderPosition;
            o.positions = r.positionsAtPlayerFinish;
            o.steps = r.steps;
            clock += uint32_t(r.steps);
            std::vector<std::string> lines = {"Time " + FormatMs(r.finishTime) + "    Best lap " + FormatMs(r.bestLap)};
            for (const std::string& l : ApplyEventRace(*plan, s, race, o, clock, &outcome)) lines.push_back(l);
            if (outcome && outcome->position > 0 && s.garage.currentCar >= 0) { // ours: the race goes into the car's history
                wornBefore = wear::Of(car.config), chassisBefore = career::history::ChassisOf(car), racedKm = historyLaps * (rd.extras.courseLength / 65536.0) / 1000;
                const auto past = career::history::Of(car);
                const int raced = int(std::ranges::count(past, career::history::Entry::kRace, &career::history::Entry::kind));
                notes = NoteOwnRace(s, data.tables, historyCourse, racedKm, historyLaps, outcome->position, r, powerCap);
                CountFeats(car, data.tables, rd, r, outcome->position, wornBefore, chassisBefore, raced);
                racesWon += outcome->position == 1 && r.drivenSteps * 2 <= r.steps;
                lines.insert(lines.end(), notes.begin(), notes.end());
            }
            return lines;
        };
        RaceViewConfig view = ctx.view;
        view.sponsorCategory = plan->event.tag; // race block + 0x44 with + 9 = 1: 0x800275E8's category ("0": no boards)
        view.bspec = OwnDriver(historyCourse, car.carId, ctx.seed + s.record.days * 31u + uint32_t(race)); // ours: the player's own driver may take the wheel
        view.pitCar = [&] { return PitCarOf(s, car, data.tables, powerCap); };
        view.fuel = FuelOf(s, data.tables, CarName(data, car.modelId));
        view.hudMode = 2; // race block + 0xA = 2 (0x8001710C): the lap block with the position, Record / Best Lap (captured: work/re/ai_ev1 f10000)
        const RaceViewResult r = RunRaceView(*ctx.window, ctx.panels, disc, vol, rd, plan->grid.size(), ro, view, &flow);
        if (r.exit != RaceExit::kFinished) {
            completed = false;
            std::printf("event %s: left at race %d without a result (%s)\n", name.c_str(), race + 1, r.exit == RaceExit::kClosed ? "window closed" : "Exit");
            break;
        }
        if (ctx.panels && !ctx.window->Closed()) { // the race overlay's post-race views (race mode 0x801D5866 = 2)
            PostRaceShow show;
            // The views' CD music (0x800481C8(8) / 0x800481E8): after the race's finish jingle, until the leave view. Its
            // own output, opened lazily and closed before the replay (the replay race opens its own).
            std::unique_ptr<audio::MenuMusic> postMusic;
            auto playPostMusic = [&](int track) {
                if (!view.sound || !view.music) return;
                if (track < 0) {
                    if (postMusic) postMusic->Stop();
                    return;
                }
                if (!postMusic) {
                    postMusic = std::make_unique<audio::MenuMusic>();
                    if (!postMusic->Open(view.discPath, LoadExeImage(disc))) {
                        postMusic.reset();
                        return;
                    }
                }
                if (postMusic->Current() != track) postMusic->Play(track, uint8_t(shell::OptionValue(s, shell::kMusicVolume)));
            };
            screens::ResultsInput results;
            results.place = r.position;                             // s16 0x801D5E88
            results.totalTime = uint32_t(r.finishTime);             // 0x801D5F80
            results.fastestLap = uint32_t(r.bestLap);               // 0x801D5F58
            results.course = CourseDisplayName(vol, rd);            // 0x801D587C
            results.saveBar = false;                                // 0x80050D00: 0 in race mode 2 (the dialog "Next")
            results.laps = r.lapTimes;                              // 0x801D5E90 + i * 0x14 (the last 10 laps)
            results.firstLap = r.lapNumber - int(r.lapTimes.size()) + 1; // s16 0x801D5E8A - count + 1
            results.remark = career::lines::AfterRace(r.position, int(plan->grid.size()), r.feats.gap, outcome && career::lines::PrizeIsBig(outcome->prize, int64_t(s.garage.money) - outcome->prize)); // ours
            show.results = results;
            if (outcome) {
                screens::BonusInput bonus;
                bonus.kind = plan->championship ? screens::BonusKind::kChampionshipRace : screens::BonusKind::kSingleRace;
                bonus.place = outcome->position;
                bonus.prize = uint32_t(outcome->prize);
                bonus.money = uint32_t(s.garage.money);
                bonus.prizeCar = outcome->prizeCar >= 0 && outcome->prizeCarAdded;
                show.bonus = bonus;
            }
            screens::PostMenuInput pm;
            pm.mode = plan->dirt ? 11 : 2; // 0x801D5866: a dirt event's block is mode 11 ("RALLY" post-race menu)
            pm.race = plan->championship ? race : 0;                // s16 0x801D5DF4
            pm.races = plan->championship ? plan->races : 0;        // s16 0x801D5DF6 (0 for a single race, captured)
            pm.place = r.position;
            pm.totalTime = results.totalTime;
            pm.fastestLap = results.fastestLap;
            pm.course = results.course;
            show.menu = pm;
            show.carId = plan->grid[0].carId;
            show.paint = int(PaintIndexOf(data, plan->grid[0].carId, special::With(uint8_t(plan->grid[0].paint), plan->grid[0].special)));
            show.results->vsync = uint32_t(ctx.window->Field()); // 0x80050BC4 seeds the car's pose with the VSync counter
            show.saveGame = [&] { RunSaveGameScreen(*ctx.window, *ctx.panels, disc, vol, s, ctx.card1Path, ctx.card2Path); };
            // The race's replay (the race view's recorded stream): the menu's Replay (state 11 -> 12 -> 13 -> 6) and Save Replay.
            std::optional<ReplayFile> replay;
            ro.manual = r.manual; // the gearbox chosen before the start, not the command line's
            if (!r.recordedStream.empty()) replay = eventReplay(BuildReplayFile(vol, rd, plan->grid.size(), ro, ReplayStream::FromBytes(r.recordedStream)));
            if (replay) replay->drive = PackDriveRecord(r.drive);
            show.replay = replay.has_value() || !r.sessionReplay.stream.empty();
            const sim::PlayerResults raceResults = r.playerResults;
            if (replay)
                show.saveReplay = [&](const LentMenu& lent) {
                    RunSaveReplayScreen(*ctx.window, *ctx.panels, disc, vol, Panels::Screen::kSettings, *replay, rd.params[0], raceResults, ctx.card1Path, ctx.card2Path,
                                        &eventTail, lent);
                };
            PostRaceChoice choice = RunPostRaceViews(*ctx.window, *ctx.panels, show, ctx.view.autoAdvance, playPostMusic);
            while (choice == PostRaceChoice::kReplay && show.replay) { // the replay, then the menu again (without RESULTS / BONUS)
                postMusic.reset(); // the replay race opens its own output
                RaceData replayData;
                BuildEventRace(disc, vol, data, *plan, race, replayData);
                if (!replayData.transmissions.empty()) replayData.transmissions[0] = uint8_t(r.manual);
                RaceViewConfig replayView = ctx.view;
                replayView.hudMode = 2;
                replayView.driveReplay = &r.drive;
                if (replay) {
                    replayView.sponsorCategory = SponsorCategoryOf(*replay);
                    replayView.replay = &*replay;
                } else replayView.sessionReplay = &r.sessionReplay;
                replayView.replayEndLeaves = true;
                replayView.replayOut.clear();
                const RaceViewResult rr = RunRaceView(*ctx.window, ctx.panels, disc, vol, replayData, plan->grid.size(), ro, replayView, nullptr);
                if (rr.exit == RaceExit::kClosed || ctx.window->Closed()) {
                    choice = PostRaceChoice::kClosed;
                    break;
                }
                show.results.reset();
                show.bonus.reset();
                choice = RunPostRaceViews(*ctx.window, *ctx.panels, show, ctx.view.autoAdvance, playPostMusic);
            }
            // Ours: what the race did to the car's parts; the original's views have no room for it.
            if (const auto pit = PitCarOf(s, car, data.tables); choice != PostRaceChoice::kClosed && pit && (racedKm > 0 || !notes.empty())) {
                postMusic.reset();
                RunRaceNotes(*ctx.window, CarName(data, car.carId), wornBefore, wear::Of(car.config), pit->parts, racedKm, career::history::Km(car), notes, &chassisBefore, &pit->chassis, &pit->kit);
            }
            if (choice != PostRaceChoice::kContinue && race + 1 < plan->races) {
                completed = false;
                std::printf("event %s: left after race %d (%s)\n", name.c_str(), race + 1, choice == PostRaceChoice::kExit ? "Exit" : "window closed");
                break;
            }
        }
    }
    if (completed && plan->championship) {
        if (racesWon == plan->races && plan->races > 1) career::feats::Unlock(career::feats::kCleanSweep);
        career::ChampionshipEnd end;
        const std::vector<std::string> lines = FinishEvent(*plan, s, menu, clock, &end);
        for (const std::string& line : lines) std::printf("  %s\n", line.c_str());
        // 0x80017A28 after the last race's post-race menu ("Continue"): a champion gets the championship end view
        // 0x8005D534 (0x80059800: bonus, the random prize car, the trophy; captured 2026-09-19, GT300 won with the FTO LM:
        // the view follows the menu's Continue, then the leave view 0x8005AE30 and back to the GT-mode menus); anyone
        // else goes straight back to the menus.
        if (ctx.panels && !ctx.window->Closed() && end.champion) {
            PostRaceShow show;
            screens::BonusInput bonus;
            bonus.kind = screens::BonusKind::kChampionshipEnd;
            bonus.place = 1;
            bonus.prize = uint32_t(end.prize.prize);
            bonus.money = uint32_t(s.garage.money);
            bonus.prizeCar = end.prize.prizeCar >= 0 && end.prize.prizeCarAdded;
            show.bonus = bonus;
            show.saveGame = [&] { RunSaveGameScreen(*ctx.window, *ctx.panels, disc, vol, s, ctx.card1Path, ctx.card2Path); };
            RunPostRaceViews(*ctx.window, *ctx.panels, show, ctx.view.autoAdvance);
        }
    }
    std::printf("career after:  %s\n", DescribeCareer(s).c_str());
    return true;
}

} // namespace gt2game

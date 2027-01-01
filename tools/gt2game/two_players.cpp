#include "two_players.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <exception>
#include <map>
#include <set>
#include <string_view>
#include <utility>

#include "arcade_race.h"
#include "game/career/career_state.h"
#include "game/career/garage.h"
#include "game/sim/race_sim.h"
#include "game_window.h"
#include "gt2formats/manual_swap.h"
#include "gt2formats/semi_auto.h"
#include "gt2formats/car_info.h"
#include "gt2formats/car_params.h"
#include "gt2formats/car_wear.h"
#include "gt2formats/course_data.h"
#include "gt2formats/gt_menu.h"
#include "gt2formats/gtmode_tables.h"
#include "gt2vfs/gtfs.h"
#include "gt2view/movie_view.h"
#include "loading.h"
#include "page_window.h"
#include "panel.h"
#include "platform/os/keys.h"
#include "split_race.h"

namespace gt2game {
using namespace gt2;
namespace {
namespace ps = input::ps1;
constexpr uint16_t kLeave = ps::kSquare | ps::kCircle;
constexpr int kMostLaps = 20;

struct Course {
    std::string file, name;
};
// The disc's tarmac circuits. The dirt ones want their own tyres, a road from here to there has no laps.
// Left out too: the pieces of the licence tests, the developers' own courses, and the thinned copies of the 2 player Battle.
std::vector<Course> Courses(const GtfsVolume& vol) {
    const CourseInfoTable info = ParseCourseInfo(vol.Read(".crsinfo"));
    std::vector<Course> out;
    for (const GtfsEntry& f : vol.Files()) {
        if (f.path.rfind("crsobj/", 0) != 0 || f.path.find(".tro") == std::string::npos) continue;
        const std::string file = f.path.substr(7, f.path.find('.') - 7);
        const int at = info.FindByFileName(file);
        if (at < 0 || info.entries[size_t(at)].name.empty() || (info.entries[size_t(at)].flags & (4 | 0x20))) continue;
        const std::string& name = info.entries[size_t(at)].name;
        if (name.rfind("L_", 0) == 0 || std::islower(uint8_t(name[0])) || file.find("2p") != std::string::npos) continue;
        if (file == "Gtest" || file == "laguna2" || file == "maxspeed") continue;
        const bool reverse = file.find("rev") != std::string::npos || file[0] == 'R' || file.ends_with("_r");
        if (std::any_of(out.begin(), out.end(), [&](const Course& c) { return c.file == file; })) continue;
        out.push_back({file, reverse ? name + ", reverse" : name});
    }
    std::stable_sort(out.begin(), out.end(), [](const Course& a, const Course& b) { return a.name < b.name; });
    return out;
}

// Where the cars of the page's lists come from, in the same order.
struct Source {
    int garage = -1; // the slot, or a car of the catalogue
    uint32_t id = 0;
};
struct Choice {
    std::shared_ptr<const std::vector<duo::List>> lists;
    std::vector<std::vector<Source>> from;
    bool garage = false; // list 0 is the garage
    const Source& Of(const duo::Side& s) const { return from[size_t(s.list)][size_t(s.car)]; }
};
std::string Lower(std::string s) {
    for (char& c : s) c = char(std::tolower(uint8_t(c)));
    return s;
}
// One name for a make the two games, or the dealers' signs, spell in several ways.
std::string MakeOf(const std::string& make, const std::string& name) {
    static constexpr std::pair<const char*, const char*> kSame[] = {{"Alfa", "Alfa Romeo"}, {"Audi / Auto Union", "Audi"}, {"Mercedes", "Mercedes-Benz"}, {"Mercedes-Benz / AMG", "Mercedes-Benz"}, {"Tommykaira", "Tommy kaira"}};
    for (const auto& [from, to] : kSame) if (make == from) return to;
    if (make == "MINI and MG") return name.starts_with("MG") ? "MG" : "MINI";
    return make;
}
struct Lent {
    duo::Car car;
    std::string make;
    uint32_t id = 0;
};
// Every car the game still has: the disc's, racing cars too, and the expansion's. As new, straight from the catalogue.
std::vector<Lent> EveryCar(const GtfsVolume& vol, const CarParamTables& tables, const CarInfoDirectory& infos) {
    const MenuPages pages = MenuPages::Load(vol);
    std::vector<Lent> out;
    const auto add = [&](uint32_t id, std::string name, std::string make) {
        auto config = CatalogueCarConfig(tables, id);
        if (!config || !infos.Find(id)) return;
        std::string tidy; // GT4 pads some names
        for (const char c : name) if (c != ' ' || (!tidy.empty() && tidy.back() != ' ')) tidy += c;
        while (!tidy.empty() && tidy.back() == ' ') tidy.pop_back();
        if (tidy.empty()) return;
        if (make.empty()) make = tidy.substr(0, tidy.find(' '));
        make = MakeOf(make, tidy);
        sim::CarParams record{};
        uint8_t figures[0x200]{};
        career::BuildMenuRecord(tables, *config, record);
        const int power = career::CarPowerFigures(record, figures);
        out.push_back({{std::move(tidy), power, int(record.weightKg), std::min<int>(record.driveType, 4), false, !ShiftsByHand(id, record.gearCount, false)}, std::move(make), id});
    };
    std::set<uint32_t> expansion;
    for (const auto& s : pages.ShowroomCars()) expansion.insert(s.id);
    for (uint32_t i = 0; i < CarCatalogueCount(tables); i++) {
        const auto row = CarCatalogueAt(tables, i);
        const uint32_t id = row.spec.carId;
        if (expansion.contains(id) || WithdrawnCar(id) || ForgottenCar(id)) continue;
        const auto* info = infos.Find(id);
        if (!info || !info->AvailableIn(kLanguageUsa)) continue;
        const auto dealer = pages.DealerOf(MenuPages::kUsedLotPage + row.maker);
        add(id, info->Shown(), dealer ? dealer->name : std::string());
    }
    for (const auto& s : pages.ShowroomCars())
        if (!s.twin && !ForgottenCar(s.id)) add(s.id, s.name, s.make == pages.ShowroomOwnBrand() ? std::string() : s.make);
    // One spelling for a make both games have.
    std::map<std::string, std::string> spelling;
    for (Lent& c : out) c.make = spelling.emplace(Lower(c.make), c.make).first->second;
    std::stable_sort(out.begin(), out.end(), [](const Lent& a, const Lent& b) {
        const std::string x = Lower(a.make), y = Lower(b.make);
        return x != y ? x < y : Lower(a.car.name) < Lower(b.car.name);
    });
    return out;
}

Choice CarsOf(const career::CareerState& s, const CarParamTables& tables, const CarInfoDirectory& infos, const std::vector<Lent>& every) {
    std::vector<duo::List> lists;
    Choice out;
    const auto begin = [&](const std::string& name, bool lent) { lists.push_back({name, {}, lent}), out.from.emplace_back(); };
    const auto put = [&](const duo::Car& car, Source from) { lists.back().cars.push_back(car), out.from.back().push_back(from); };
    for (int i = 0; i < s.garage.count; i++) {
        const career::GarageCar& g = career::GarageCarAt(s.garage, i);
        const auto* info = infos.Find(g.modelId);
        if (ForgottenCar(g.carId) || !info) continue;
        if (!std::exchange(out.garage, true)) begin("My garage", false);
        put({manual::NameOf(tables, g.carId, g.config, info->name), g.powerFlags & 0x3FFF, g.weightDrive & 0x1FFF, g.weightDrive >> 13, wear::NoStart(wear::Of(g.config)), !ShiftsByHand(g.modelId, 3, manual::Converted(tables, g.config))}, {i, g.carId});
    }
    if (!every.empty()) {
        begin("All cars", true);
        for (const Lent& c : every) put(c.car, {-1, c.id});
        for (size_t i = 0; i < every.size(); i++) {
            if (!i || every[i].make != every[i - 1].make) begin(every[i].make, true);
            put(every[i].car, {-1, every[i].id});
        }
    }
    out.lists = std::make_shared<const std::vector<duo::List>>(std::move(lists));
    return out;
}

void Put(gt2view::SceneRenderer& r, const std::vector<uint32_t>& pixels) { r.UploadExternalTexture(gt2view::MovieView::kTexelBase, uint32_t(pixels.size()), pixels.data()); }

// A direction held down: once, then again and again.
struct Repeat {
    int held = 0;
    int Step(int way) {
        held = way ? held + 1 : 0;
        return held == 1 || (held > 20 && held % 4 == 0) ? way : 0;
    }
};

struct Session {
    duo::Lobby lobby;
    std::string course = "roma_short"; // file
    int laps = 3, boost = 0;
    std::array<int, 2> wins{};
    std::array<std::map<int, int>, 2> places; // the car each player stood at, list by list
    bool known = false;
};

// Both join and choose, each on their own half. False: back to the map.
bool Meet(GameWindow& window, Session& s) {
    const PageWindow restore(window);
    auto& renderer = window.Renderer();
    auto& in = window.Input();
    std::fill_n(renderer.clearColor, 3, 0.f);
    window.SetTitle("2 players");
    for (auto& side : s.lobby.sides) side.ready = false;
    SeatDesk desk;
    std::array<Repeat, 2> repeat, across;
    duo::Lobby shown;
    bool first = true;
    const auto sit = [&](input::InputSystem::Seat seat) {
        for (size_t p = 0; p < 2; p++)
            if (!in.SeatOf(p).taken) {
                in.Sit(p, seat);
                std::printf("2 players: player %d plays with %s\n", int(p) + 1, seat.keyboard ? "the keyboard" : in.DeviceName(seat.device).c_str());
                return;
            }
    };
    int both = 0; // fields since both are ready
    while (window.BeginFrame()) {
        bool out = false, touched = false;
        for (size_t p = 0; p < 2; p++) {
            duo::Side& side = s.lobby.sides[p];
            if (in.SeatOf(p).Lost()) in.Sit(p, {}), side.ready = false;
            const auto& seat = in.SeatOf(p);
            side.joined = seat.taken, side.keyboard = seat.keyboard, side.sony = in.DeviceIsSony(seat.device);
            if (!seat.taken) { side.ready = false; continue; }
            const int lists = int(s.lobby.lists->size()), turn = across[p].Step(int(window.SeatHeld(p, ps::kRight)) - int(window.SeatHeld(p, ps::kLeft)));
            if (!side.ready && turn && lists > 1) {
                s.places[p][side.list] = side.car;
                side.list = (side.list + turn + lists) % lists, side.car = s.places[p][side.list];
            }
            const int count = int((*s.lobby.lists)[size_t(side.list)].cars.size());
            side.car = std::clamp(side.car, 0, count - 1);
            const int way = repeat[p].Step(int(window.SeatHeld(p, ps::kDown)) - int(window.SeatHeld(p, ps::kUp)));
            if (!side.ready && way) side.car = std::clamp(side.car + way, 0, count - 1);
            if (!side.ready) side.car = std::clamp(side.car + 7 * (int(window.SeatPressed(p, ps::kR1)) - int(window.SeatPressed(p, ps::kL1))), 0, count - 1);
            if (window.SeatPressed(p, kLeave)) {
                touched = true;
                if (side.ready) side.ready = false;
                else in.Sit(p, {}), side.joined = false;
            } else if (window.SeatPressed(p, ps::kCross) && !s.lobby.CarOf(side).dead) side.ready = true;
        }
        for (const int device : desk.Update(in, window.Field())) sit({true, false, device});
        if (window.KeyPressed(keys::kReturn) && !in.SeatOf(0).keyboard && !in.SeatOf(1).keyboard) sit({true, true, -1});
        if (!touched) { // whoever has no seat can only leave the page
            const bool nobody = !in.SeatOf(0).taken && !in.SeatOf(1).taken;
            for (int i = 0; i < in.DeviceCount(); i++) out = out || (nobody && (in.DevicePressed(i) & kLeave));
            out = out || (!in.SeatOf(0).keyboard && !in.SeatOf(1).keyboard && window.KeyPressed(keys::kEscape));
        }
        for (size_t p = 0; p < 2; p++) s.lobby.sides[p].joined = in.SeatOf(p).taken;
        if (first || !(shown == s.lobby)) Put(renderer, duo::Draw(shown = s.lobby)), first = false;
        window.EndFrame(PageItems(renderer), {}, std::chrono::nanoseconds(16'683'333));
        if (out) return false;
        both = s.lobby.sides[0].ready && s.lobby.sides[1].ready ? both + 1 : 0;
        if (both > 20) return true; // long enough to be seen
    }
    return false;
}

// Either of them chooses the course. False: back to the cars.
bool Arrange(GameWindow& window, const GtfsVolume& vol, const std::vector<Course>& courses, Session& s, const std::string& problem) {
    const PageWindow restore(window);
    auto& renderer = window.Renderer();
    auto& in = window.Input();
    std::fill_n(renderer.clearColor, 3, 0.f);
    window.SetTitle("2 players");
    duo::Setup setup, shown;
    setup.courses = int(courses.size()), setup.problem = problem, setup.row = problem.empty() && s.known ? duo::kRowStart : duo::kRowCourse;
    const auto at = std::find_if(courses.begin(), courses.end(), [&](const Course& c) { return c.file == s.course; });
    int chosen = at == courses.end() ? 0 : int(at - courses.begin()), loaded = -1;
    Repeat side, down;
    while (window.BeginFrame()) {
        const auto held = [&](uint16_t b) { return int(window.SeatHeld(0, b) || window.SeatHeld(1, b)); };
        const auto press = [&](uint16_t b) { return window.SeatPressed(0, b) || window.SeatPressed(1, b); };
        const bool lost = in.SeatOf(0).Lost() || in.SeatOf(1).Lost(), start = press(ps::kCross | ps::kStart), back = press(kLeave) || window.KeyPressed(keys::kEscape) || lost;
        setup.row = std::clamp(setup.row + down.Step(held(ps::kDown) - held(ps::kUp)), 0, duo::kRows - 1);
        if (const int by = side.Step(held(ps::kRight) - held(ps::kLeft))) {
            setup.problem.clear();
            if (setup.row == duo::kRowCourse) chosen = (chosen + by + setup.courses) % setup.courses;
            else if (setup.row == duo::kRowLaps) s.laps = std::clamp(s.laps + by, 1, kMostLaps);
            else if (setup.row == duo::kRowBoost) s.boost = std::clamp(s.boost + by, 0, 2);
        }
        if (loaded != chosen) {
            loaded = setup.number = chosen, s.course = courses[size_t(chosen)].file;
            setup.course = {};
            try {
                SetCourse(setup.course, ParseTrack(vol.Read("crsobj/" + s.course + ".tro")));
            } catch (const std::exception& e) {
                std::printf("2 players: %s: %s\n", s.course.c_str(), e.what());
            }
            setup.course.course = courses[size_t(chosen)].name, setup.course.ring = true;
        }
        setup.laps = s.laps, setup.boost = s.boost, setup.sony = s.lobby.sides[0].sony;
        if (!(setup == shown)) Put(renderer, duo::Draw(shown = setup));
        window.EndFrame(PageItems(renderer), {}, std::chrono::nanoseconds(16'683'333));
        if (back) return false;
        if (start) return s.known = true;
    }
    return false;
}

int After(GameWindow& window, duo::Result r) { // of duo::kAfter
    const PageWindow restore(window);
    auto& renderer = window.Renderer();
    std::fill_n(renderer.clearColor, 3, 0.f);
    window.SetTitle("2 players");
    Repeat side;
    bool dirty = true;
    while (window.BeginFrame()) {
        const auto held = [&](uint16_t b) { return int(window.SeatHeld(0, b) || window.SeatHeld(1, b)); };
        if (const int by = side.Step(held(ps::kRight) - held(ps::kLeft))) r.row = std::clamp(r.row + by, 0, 3), dirty = true;
        const bool go = window.SeatPressed(0, ps::kCross) || window.SeatPressed(1, ps::kCross) || window.KeyPressed(keys::kReturn), back = window.KeyPressed(keys::kEscape);
        if (std::exchange(dirty, false)) Put(renderer, duo::Draw(r));
        window.EndFrame(PageItems(renderer), {}, std::chrono::nanoseconds(16'683'333));
        if (go) return r.row;
        if (back) return 3;
    }
    return 3;
}

SplitRaceResult Race(GameWindow& window, Panels* panels, const DiscImage& disc, const GtfsVolume& vol, const RaceOptions& base, const RaceViewConfig& view, const career::CareerState& state,
                     const CarParamTables& tables, const CarInfoDirectory& infos, const Choice& choice, const Session& s, const std::string& name) {
    ShowLoading(window, name);
    sim::ShellState shell;                     // the 2 player Battle's: a standing start
    shell.gameMode = 0, shell.byte801D5869 = 1;
    shell.modeFlag60 = 0;                      // no damage, as in the career's races
    std::array<uint8_t, kLicenseSettingsSize> settings{};
    settings[1] = 2, settings[3] = 5;          // disc_data.h RaceSettings::controlWord, and every grip and speed as it is
    std::fill(settings.begin() + 4, settings.begin() + 0x14, uint8_t(100));
    const bool boost = sim::RaceLoadSettings(0, 0, uint8_t(s.boost), settings);
    DataOptions o;
    o.shell = &shell, o.eventSettings = &settings;
    RaceData data;
    LoadRaceTrack(disc, vol, s.course, o, data);
    data.catchUpEnabled = boost;
    data.constants.catchUp = sim::CatchUpFromSettings(settings, boost);
    RaceOptions race = base;
    race.laps = uint8_t(s.laps), race.countdown = true, race.license = nullptr;
    SplitRaceConfig split;
    split.view = view;
    split.view.hudMode = 2, split.street = true;
    split.padBlock1 = split.padBlock2 = view.padBlock; // the friend's pad has the same buttons
    for (size_t p = 0; p < 2; p++) {
        const duo::Side& side = s.lobby.sides[p];
        const Source& from = choice.Of(side);
        uint32_t model = from.id, paint = 0;
        CarConfig config; // a copy: the garage's car keeps its state
        if (from.garage >= 0) {
            const career::GarageCar& car = career::GarageCarAt(state.garage, from.garage);
            const auto* info = infos.Find(car.modelId);
            model = car.modelId, config = car.config, paint = info ? info->ShownPaint(car.paint) : 0u;
        } else {
            config = CatalogueCarConfig(tables, model).value();
            const auto* info = infos.Find(model);
            if (const Source& other = choice.Of(s.lobby.sides[0]); p == 1 && other.garage < 0 && other.id == model && info && info->paintIds.size() > 1) paint = 1; // told apart
        }
        reinterpret_cast<uint8_t*>(&config)[0x7A] |= 0x40; // GT-mode tables
        AddCarRecord(vol, tables, model, config, paint, data);
        data.transmissions.push_back(uint8_t(ByHand(data, p))); // the car decides
        split.names[p] = p ? "PLAYER 2" : "PLAYER 1";
    }
    data.gridSlots = {0, 1}, data.entryKinds = {sim::kEntryPlayer1, sim::kEntryPlayer2};
    ApplyIntroHold(disc, data, race);
    LoadingMark("course and car data");
    return RunSplitRace(window, panels, disc, vol, data, race, split);
}

struct Seats { // of the window's input, for as long as the two play
    input::InputSystem& in;
    explicit Seats(input::InputSystem& input) : in(input) { in.SetSeats(true); }
    ~Seats() { in.SetSeats(false); }
};
} // namespace

void RunTwoPlayers(GameWindow& window, Panels* panels, const DiscImage& disc, const GtfsVolume& vol, const RaceOptions& race, const RaceViewConfig& view, const career::CareerState& state) {
    const CarParamTables tables = CarParamTables::Load(vol);
    const auto infos = CarInfoDirectory::Load(vol);
    const std::vector<Course> courses = Courses(vol);
    static const std::vector<Lent> every = EveryCar(vol, tables, infos); // the same for as long as the game runs
    const Choice choice = CarsOf(state, tables, infos, every);
    const auto& lists = *choice.lists;
    std::printf("2 players: %zu courses, %zu cars of the garage, %zu of the game, %zu lists\n", courses.size(), choice.garage ? lists[0].cars.size() : 0, every.size(), lists.size());
    if (courses.empty() || lists.empty()) return;
    static Session s; // the choices last until the game is closed
    s.wins = {};
    static bool hadGarage = choice.garage;
    if (std::exchange(hadGarage, choice.garage) != choice.garage) s.places = {}, s.lobby.sides[0].list = s.lobby.sides[1].list = 0; // the lists have moved
    s.lobby.lists = choice.lists;
    for (auto& side : s.lobby.sides) {
        side.list = std::clamp(side.list, 0, int(lists.size()) - 1);
        side.car = std::clamp(side.car, 0, int(lists[size_t(side.list)].cars.size()) - 1);
    }
    if (!s.known) {
        for (size_t i = 0; choice.garage && i < choice.from[0].size(); i++)
            if (choice.from[0][i].garage == int(state.garage.currentCar))
                for (auto& side : s.lobby.sides) side.list = 0, side.car = int(i);
    }
    const Seats seats(window.Input());
    enum { kCars, kCourse, kRace } step = kCars;
    std::string problem;
    while (!window.Closed()) {
        if (step == kCars) {
            if (!Meet(window, s)) return;
            step = kCourse;
        } else if (step == kCourse) {
            step = Arrange(window, vol, courses, s, std::exchange(problem, {})) ? kRace : kCars;
        } else {
            const auto course = std::find_if(courses.begin(), courses.end(), [&](const Course& c) { return c.file == s.course; });
            const std::string name = course == courses.end() ? s.course : course->name;
            SplitRaceResult r;
            try {
                r = Race(window, panels, disc, vol, race, view, state, tables, infos, choice, s, name);
            } catch (const std::exception& e) {
                std::printf("2 players: the race could not start: %s\n", e.what());
                const bool crowded = std::string_view(e.what()).find("no free car slot") != std::string_view::npos;
                problem = crowded ? "These two cars do not fit in one race. Change one of them." : e.what(), step = kCourse;
                window.BlockMenuInputUntilRelease(), window.ResetPacing();
                continue;
            }
            LoadingDone();
            window.Input().StopFeedback();
            if (r.exit == RaceExit::kClosed || window.Closed()) return;
            duo::Result out;
            out.finished = r.finished, out.course = name, out.laps = s.laps, out.sony = s.lobby.sides[0].sony;
            const auto ended = [&](size_t p) { return r.places[p] > 0 ? r.places[p] : 99; };
            if (r.finished && ended(0) != ended(1)) out.winner = ended(1) < ended(0), s.wins[size_t(out.winner)]++;
            out.wins = s.wins;
            for (size_t p = 0; p < 2; p++) {
                const sim::PlayerResults& q = r.results[p];
                out.cars[p] = s.lobby.CarOf(s.lobby.sides[p]).name;
                if (!r.finished) continue;
                out.total[p] = r.places[p] > 0 ? q.finishTime : 0, out.best[p] = q.count > 0 ? q.best.time : 0;
                for (int k = 0; k < std::min<int>(q.count, 10); k++) out.times[p].push_back(q.laps[k].time);
            }
            std::printf("2 players: %s, %s; %s %d ms, %s %d ms\n", name.c_str(), !out.finished ? "stopped" : out.winner < 0 ? "a draw" : out.winner ? "player 2 won" : "player 1 won",
                        out.cars[0].c_str(), out.total[0], out.cars[1].c_str(), out.total[1]);
            const int next = After(window, out);
            if (next == 3) return;
            step = next == 0 ? kRace : next == 1 ? kCourse : kCars;
        }
    }
}

} // namespace gt2game

#include "gt2export/rim_paint.h"
#include "game/career/movie_lines.h"
#include "race_lines.h"
#include "online_race.h"
#include "online_controls.h"
#include "platform/xr/vr_input_merge.h"
// The interactive race in the game window (see race_view.h). The frame loop is the former main.cpp race loop.
#include "race_view.h"
#include "drive_record.h"
#include "aids_shown.h"
#include "drift_contest.h"
#include "racing_licence.h"
#include "drift_driver.h"
#include "quarter_mile.h"
#include "native_race.h"
#include "texture_comparison.h"
#include "gt2formats/abs_parts.h"
#include "gt2formats/manual_swap.h"
#include "gt2formats/semi_auto.h"
#include "gt2formats/shift_lockout.h"
#include "gear_guard.h"
#include "lock_watch.h"
#include "gt2formats/lap_delta.h"
#include "gt2formats/licence_pages.h"
#include "licence_card.h"
#include "page_window.h"
#include "pause_panel_view.h"
#include "gt2formats/car_wear.h"
#include "game/sim/banger_race.h"
#include "gt2formats/backyard_mods.h"
#include "gt2formats/exhaust_smoke.h"
#include "gt2view/exhaust_flame.h"
#include "gt2view/tailpipe.h"
#include "gt2view/race_road_contact.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <fstream>
#include <iomanip>
#include <limits>
#include <map>
#include <stdexcept>
#include <thread>

#include "frame_interp.h"
#include "ride_pose.h"
#include "look_around.h"
#include "tv_camera.h"
#include "photo_mode.h"
#include "photo_saver.h"
#include "desktop_field_pacing.h"
#include "wheel_race_trace.h"
#include "wheel_shift_hint.h"
#include "wheel_feedback.h"
#include "wheel_driving_aids.h"
#include "wheel_gearbox.h"
#include "xr_field_pacing.h"
#include "graphics_options.h"
#include "menu_race_setup.h"
#include "pc_overlay.h"
#include "game/audio/music_player.h"
#include "game/audio/race_audio.h"
#include "game/audio/race_music.h"
#include "game/camera/game_camera.h"
#include "game/career/achievements.h"
#include "game/career/career_state.h"
#include "game/career/events.h"
#include "game/menu/menu_car.h"
#include "game/pc_features.h"
#include "game/sim/impact_events.h"
#include "game/sim/pad_rumble.h"
#include "game/sim/tyre_heat.h"
#include "game/shell/title_draw.h"
#include "game/shell/title_options.h"
#include "gt2view/machine_test_views.h"
#include "gt2view/race_result_screens.h"
#include "gt2view/race_menu_views.h"
#include "gt2view/race_record_screens.h"
#include "gt2view/race_session_screens.h"
#include "gt2formats/car_model.h"
#include "gt2formats/car_info.h"
#include "gt2formats/car_params.h"
#include "gt2formats/styling.h"
#include "gt2formats/dyno_tune.h"
#include "gt2formats/dyno_log.h"
#include "gt2formats/engine_heat.h"
#include "gt2formats/road_feel.h"
#include "gt2formats/fuel_parts.h"
#include "gt2formats/gauge_parts.h"
#include "gt2formats/gtmode_tables.h"
#include "game_window.h"
#include "manifold_board.h"
#include "notice_board.h"
#include "switch_panel.h"
#include "trim_board.h"
#include "page_canvas.h"
#include "loading.h"
#include "driver_choice.h"
#include "no_drift.h"
#include "gt2formats/course_data.h"
#include "gt2formats/overlay_data.h"
#include "gt2formats/sponsor_boards.h"
#include "gt2formats/xa_audio.h"
#include "gt2vfs/disc_image.h"
#include "gt2vfs/gtfs.h"
#include "gt2view/hud.h"
#include "gt2view/particles.h"
#include "racing_line_race.h"
#include "tunnel_race.h"
#include "tyre_marks_race.h"
#include "gt2view/scene_assets.h"
#include "gt2view/procedural_cockpit.h"
#include "mod_scene.h"
#include "mods.h"
#include "panel.h"
#include "platform/input/ps1_pad.h"
#include "platform/input/input_diagnostics.h"
#include "settings_screen.h"
#include "title_attract.h"
#include "title_mode.h"
#include "turbo_fit.h"
#include "period_cars.h"
#include "platform/os/keys.h"
#include "platform/os/paths.h"

using namespace gt2;
using namespace gt2view;

namespace gt2game {

namespace {
// Where the race is decided, as a course distance (16.16 m): the line of the laps (0), or what the shell takes instead of it
// (race_shell.cpp: a mark along the way, the last sector line of a road from one place to another, a licence test's goal or box).
int64_t FinishDistance(const RaceData& data) {
    const auto& lines = data.course.startLineDistances;
    const auto& test = data.shell.license;
    switch (data.constants.gameMode) {
        case 3: return test.type == 2 ? int64_t(test.boxStart) * 10 * 65536 : test.type == 3 && !lines.empty() ? lines.back() : 0;
        case 7: return data.shell.mark ? data.shell.mark : 0x1900000;
        case 8: return 0x3E80000;
        default: return data.shell.pointToPoint && !lines.empty() ? lines.back() : 0;
    }
}

std::filesystem::path lapStore; // SetLapStore

// The pad block of the race overlay's views (0x80083998's copy: pressed since the last read, auto-repeat pulses) from the
// keyboard / script / the pad's menu keys: arrows = d-pad, Enter = cross, Space = circle, Backspace / Esc = triangle, Delete =
// square, Q / Page Up = L1, W / Page Down = R1, Home = start (held directions repeat after 20 fields, then every 5).
class MenuPadReader {
public:
    gt2::MenuListPad Read(const GameWindow& window) {
        namespace pb = gt2::menu_list_pad;
        static const std::pair<int, uint32_t> kKeys[] = {
            {keys::kUp, pb::kUp}, {keys::kDown, pb::kDown}, {keys::kLeft, pb::kLeft}, {keys::kRight, pb::kRight}, {keys::kReturn, pb::kCross}, {keys::kSpace, pb::kCircle},
            {keys::kBack, pb::kTriangle}, {keys::kEscape, pb::kTriangle}, {keys::kDelete, pb::kSquare}, {'Q', pb::kL1}, {keys::kPageUp, pb::kL1}, {'W', pb::kR1},
            {keys::kPageDown, pb::kR1}, {keys::kHome, pb::kStart}, {keys::kTab, pb::kSelect}};
        gt2::MenuListPad pad;
        for (const auto& [key, bit] : kKeys) {
            if (window.Held(key)) pad.held |= bit;
            if (window.Pressed(key)) pad.pressed |= bit;
        }
        constexpr uint32_t kRepeating = pb::kUp | pb::kDown | pb::kLeft | pb::kRight;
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

// The car's render matrix (car + 0x81C / + 0x830), shared by the wheel spawns and the impact-point spawns.
SmokePool::CarInput SmokePose(const sim::RaceSim& race, size_t car) {
    SmokePool::CarInput in;
    const sim::CarPose pose = race.Pose(car);
    for (size_t i = 0; i < 3; i++) {
        for (size_t j = 0; j < 3; j++) in.rotation[i][j] = pose.rotation[i][j];
        in.translation[i] = pose.worldPosition[i];
    }
    return in;
}

// The tyre smoke inputs of one car as 0x800133F0 reads them (gt2view/particles.h SmokePool::CarInput): the physics
// render matrix (car + 0x81C / + 0x830), the wheel records (x = -/+ half track of the axle, y = ride reference -
// travel, z = the .cdo wheel entry's third s16 given in `wheelZ`) and the wheels' skid levels (wheel + 0x1C).
SmokePool::CarInput SmokeInput(const sim::RaceSim& race, size_t car, const std::array<int16_t, 4>& wheelZ) {
    SmokePool::CarInput in = SmokePose(race, car);
    const std::array<sim::WheelVisual, 4> wheels = race.Wheels(car);
    const sim::CarBody& body = race.CarAt(car).body;
    for (size_t w = 0; w < 4; w++) {
        const int16_t halfTrack = body.halfTrack[w >> 1];
        in.wheels[w].x = int16_t((w & 1) ? halfTrack : -halfTrack);
        in.wheels[w].y = wheels[w].verticalOffset;
        in.wheels[w].z = wheelZ[w];
        in.wheels[w].skidLevel = body.wheels[w].skidLevel;
    }
    return in;
}

// The wheel mesh area of a race car as its setup 0x80017FA0 generates it (car_mesh.h): per axle the body's wheel radius,
// width (body + 0x3EC) and tyre height, the dish depth of its configuration's wheel word (CarConfig +0x00).
WheelArea WheelAreaOf(const sim::RaceSim& race, size_t car, const RaceData& data, const WheelTemplates& templates, const std::array<int16_t, 4>& dishes) {
    const sim::CarBody& body = race.CarAt(car).body;
    const int16_t dish = WheelDishDepth(car < data.configs.size() ? data.configs[car].word00 : 0, dishes);
    std::array<WheelAxleDims, 2> dims;
    for (size_t axle = 0; axle < 2; axle++) dims[axle] = RaceWheelDims(body.wheelRadius[axle], body.rimRadius[axle], body.tyreHeight[axle], dish);
    if (car < data.configs.size()) rims::ApplySize(dims, data.configs[car].word00);
    return GenerateWheelArea(dims, templates);
}

enum class Phase { kPreRace, kSettings, kRacing, kPaused, kResult };

// The inputs of the race-end display 0x8002B170 (gt2view/race_overlay_screens.h) from the race and the flow.
gt2::raceui::RaceEndState RaceEndOf(const sim::RaceSim& race, const RaceFlow& flow, const RaceOptions& options) {
    gt2::raceui::RaceEndState s;
    const sim::RaceShellState& shell = race.Shell().State();
    s.subMode = flow.raceEndMode;
    s.timer = shell.endTimer;
    s.auxTimer = shell.endTimerAux;
    s.seriesRaces = flow.seriesRaces;
    s.lapCount = int(options.laps);
    s.licenceResult = shell.licenseResult;
    s.licenceTime = shell.licenseTime;
    for (size_t k = 0; k < 4; k++) s.medalTimes[k] = flow.medalTimes[k];
    s.fourthPrizeCounts = flow.fourthPrizeCounts;
    for (size_t k = 0; k < race.CarCount(); k++) { // the race order (0x801C8578)
        const int car = race.RaceOrder()[k];
        if (car < 0 || size_t(car) >= race.CarCount()) continue;
        gt2::raceui::RaceEndRow r;
        r.name = size_t(car) < flow.carNames.size() ? flow.carNames[size_t(car)] : std::string();
        r.player = car == 0;
        r.car = car;
        r.finishTime = race.CarAt(size_t(car)).finishTime;
        r.finished = race.CarAt(size_t(car)).body.finishFlag != 0;
        r.laps = race.CarAt(size_t(car)).body.lap;
        r.racePoints = shell.pointsRace[size_t(car)];
        r.totalPoints = (size_t(car) < flow.seriesPoints.size() ? flow.seriesPoints[size_t(car)] : 0) + r.racePoints;
        s.rows.push_back(r);
    }
    if (flow.seriesRaces > 1) {
        s.standings = s.rows;
        std::sort(s.standings.begin(), s.standings.end(), [](const auto& a, const auto& b) {
            return a.totalPoints != b.totalPoints ? a.totalPoints > b.totalPoints : a.car < b.car;
        });
    }
    return s;
}

} // namespace

void SetLapStore(const std::filesystem::path& folder) { lapStore = folder; }

// The name in the game's car list, or the text itself when it is not the id of a car (a name can have five letters too).
static std::string NameOfCarId(const GtfsVolume& vol, const std::string& id) {
    std::string name = id;
    try {
        const CarInfoDirectory cars = CarInfoDirectory::Load(vol);
        if (const CarInfoRecord* car = cars.FindBase(PackCarId(id)); car && !car->rawName.empty()) name = car->rawName;
    } catch (const std::exception&) {
    }
    for (char& c : name)
        if (uint8_t(c) >= 0x80) c = 'e'; // as in the career: the race font has no Latin-1 accents
    return name;
}

RaceViewResult RunRaceView(GameWindow& window, Panels* panels, const DiscImage& disc, const GtfsVolume& vol, RaceData& data, size_t carCount,
                           const RaceOptions& raceOptions, const RaceViewConfig& config, RaceFlow* flow) {
    SceneRenderer& renderer = window.Renderer();
    const std::string& trackName = data.trackName;
#ifdef __ANDROID__
    SelectRaceRefresh(window, trackName.starts_with("gt4_"));
#endif
    OnlineRace* online = config.online;
    // Licence tests and time trials (the ghosts and the medals) are the original's: their times stay comparable.
    const bool streetAllowed = !config.duel && !config.licenceLap && data.constants.gameMode != 3 && data.constants.gameMode != 6;
    if (config.duel || config.licenceLap) data.constants.tyreHeat = data.constants.lockUps = data.constants.kickdown = false; // tyre_heat.h, the same
    auto simulationMode = [&] {
        if (config.sessionReplay) return config.sessionReplay->physics.at(0).mode;
        if(config.replay && config.replay->street)return sim::SimulationMode::Street;
        if(online || config.replay || config.ghostReplay || config.duel)return sim::SimulationMode::Gt2;
        if(config.contest || (config.licenceLap && config.licenceLap->Street()))return sim::SimulationMode::Street;
        const auto requested = RequestedSimulationMode();
        if (config.bangers && requested != sim::SimulationMode::Gt2) return sim::SimulationMode::Street; // the GT4 physics know no faults
        return requested == sim::SimulationMode::Street && !streetAllowed ? sim::SimulationMode::Gt2 : requested;
    }();
    const size_t localCar = online ? online->LocalCar() : 0;
    if (localCar >= carCount || (online && (flow || config.sessionReplay || config.replay || config.ghostReplay || !config.replayOut.empty())))
        throw std::invalid_argument("invalid online race presentation configuration");
    const std::string carId = data.carIds.empty() ? std::string() : data.carIds[localCar];
    std::map<std::string, std::string> replayNames; // car id -> the name a replay shows
    RaceViewResult result;

    // Race music (game/audio/race_music.h, 0x800299D8): the executable's track table; the pre-race intro raises the
    // start hold to its length (the StartRace raise of the shell, RaceShellOptions::introFields), the race track is
    // drawn from the task generator (the original's state is arbitrary here: seeded from the clock) or --music N.
    const std::vector<MusicTrack> musicTracks = ReadMusicTable(LoadExeImage(disc));
    uint32_t musicRandom = uint32_t(std::chrono::steady_clock::now().time_since_epoch().count());
    if (config.deterministic) musicRandom = 0x1234u; // scripted runs: the same intro / track every time
    audio::RaceMusicInputs musicInputs;
    musicInputs.gameMode = data.constants.gameMode;
    musicInputs.demoFlag = data.constants.flag800A951C;
    auto initRaceMusic = [&](sim::RaceShellState* state) {
        audio::RaceMusicBytes m;
        uint16_t holdInitial = 0, hold = raceOptions.countdown ? 1 : 0; // the shell's hold is non-zero exactly with the countdown
        audio::InitRaceMusic(m, musicRandom, musicInputs, musicTracks, holdInitial, hold);
        if (hold > 1) data.shell.introFields = hold;
        if (config.musicTrack >= 0) m.raceTrack = uint8_t(config.musicTrack);
        if (state) {
            state->musicRequestFlag = m.loop;
            state->musicRequest = m.request;
            state->musicRaceTrack = m.raceTrack;
            state->music2F0 = m.next;
            state->music2F1 = m.kind;
        }
        return m;
    };
    if (!online) initRaceMusic(nullptr); // sets the intro's hold before the race is set up

    // The title's race options (settings.txt mirrors the career's option bytes): Chase View (+0xB0) = the physics' view
    // mode (0x801C9990, the chase cameras' lag), Camera Position / View Angle / Course Map below.
    const shell::PcSettings* settings = config.pcSettings;
    const bool haveOptions = settings && settings->haveCareerOptions;
    if (haveOptions && !online) data.constants.viewMode = settings->options.chaseView; // the same byte (career + 0xB0 = 0x801C9990)

    sim::RaceSim offlineRace;
    sim::RaceSim& race = online ? online->Race() : offlineRace;
    const auto holdAsDriven = [&] { if (config.sessionReplay && config.sessionHold > 0) sim::SetStartHold(race.Shell().State(), uint16_t(config.sessionHold)); };
    if (!online) SetupRace(race, data, carCount, raceOptions), holdAsDriven();
    if (!online) AttachNativeRace(race,disc,vol,data,simulationMode);
    LoadingMark("the race");
    bool nativeRaceUsed = race.HasExternalDynamics(); // or the physics changed on the way: no replay file holds such a race
    data.street = race.StreetPhysics();
    // Replays (gt2formats/replay.h): player 1's input is recorded like the original's (0x80013EF0 -> 0x80013C90 ->
    // 0x800166CC) and the car is driven from the recorded frame; a replay (--replay, or P after the finish) runs the race
    // again from its start with a stream played back (the physics and the AI are deterministic).
    ReplayDriver replayDriver;
    replayDriver.pedalTable = PedalTable(disc);
    std::vector<uint8_t> replayStream = config.replay ? config.replay->stream : std::vector<uint8_t>{}; // what a replay plays
    bool replaying = config.replay != nullptr || config.ghostReplay || config.sessionReplay;
    std::vector<PhysicsChange> physics{{0, simulationMode}}, playback;
    size_t nextChange = 1;
    // Ours, the B-Spec driver. `drive` is the running race's log, `playbackDrive` that of the race a replay shows.
    DriveLog drive, playbackDrive, lastDrive;
    RaceOptions activeOptions = raceOptions; // as driven: with the gearbox chosen before the start
    size_t nextSwitch = 0, nextPit = 0, nextCall = 0, nextFault = 0;
    // Ours, the pit crew: what the next stop is to do. The car drives itself down the lane, so left and right choose.
    struct PitStop {
        std::optional<wear::PitCrew> crew;
        std::vector<RaceViewResult::Repair> repairs;
        std::vector<wear::PitChoice> choices;
        int chosen = 0, boxFrames = 0;
        bool open = false, working = false;
        int judgedLap = 0; // the B-Spec driver thinks about a repair once a lap
        double km = 0, powerBefore = 1; // the share of the power at the stop's beginning
    } pit;
    int timeScale = 1, drivenSteps = 0;
    int heatSteps = 0; // of drive.tyreStress
    double driven = 0; // km of this race on the clock: it never runs backwards
    // Ours, coils, injectors and turbos that give up on the road (gt2formats/race_faults.h), the player's and now and then a rival's. A replay has the log of them.
    struct Troubles {
        struct Of { size_t car; wear::RoadTrouble road; bool cut = false, boxed = false; int limped = 0, surge = 0; unsigned told = 0; }; // told: bits of RoadTrouble::What
        std::optional<wear::PitCar> own;
        std::vector<Of> cars; // the player's first
        wear::Wear raced;     // what his car runs with
        bool scan = false, fresh = true;
        std::vector<std::pair<size_t, sim::RaceSim::Chassis>> chassis; // whose tyres and brakes are worn, the player's first
        bool faded = false;
        unsigned felt = 0; // the worn parts that have been named
        bool missed = false; // the last gear did not go in
        int slipping = 0;    // steps in a row the clutch has slipped
        feel::Road road;     // what the other worn parts do to the drive
        bool misfire = false;
        std::string title, detail;
        int until = 0;        // the notice, a step
    } trouble;
    struct { // the Banger Cup, every car
        std::vector<banger::Racer> cars;
        std::vector<RaceViewResult::Bangers::Event> events;
        bool over = false;        // the race is, for him
        int still = 0, since = 0; // steps the player's dead car has stood; since it died
    } bangers;
    struct {
        career::feats::Race race;
        int won = -1, hidden = 0, blown = -30; // the step the player was first home; steps a rival was in his smoke
        int16_t valve = 0;
        bool started = false, wasBad = false;
        LockWatch locks;
    } watch;
    RaceLines filmLines;
    // Ours, the player's tank (game/career/fuel_tank.h). A replay only knows the step at which it was empty.
    namespace tank = career::tank;
    struct {
        bool on = false, dry = false;
        tank::Car car;
        double thirst = 1, burnt = 0, order = 0; // order: what the pit crew puts in
        int warned = -1;                         // the step of the warning
        bool low = false;
        // The trip computer: it runs without the tank too, as in a Test Run.
        bool measured = false, metered = false;
        double tripLitres = 0, tripKm = 0, nowLitres = 0, nowKm = 0; // since the start; over about the last half second
        gt2view::Consumption shown;
        double needle = 0, needleWas = 0; // km per litre, eased every step: the figures change five times a second, a needle glides
    } fuel;
    bool driveToggle = false, driverStarts = false; // driverStarts: chosen before the race
    bool driftShow = false; // the driver at the wheel goes sideways (drift_driver.h)
    drift::Driver drifter;
    if (config.driveReplay) playbackDrive = *config.driveReplay;
    else if (config.replay && !config.replay->drive.empty()) { // a saved one brings it along
        try { playbackDrive = UnpackDriveRecord(config.replay->drive); } catch (const std::exception& e) { std::printf("%s\n", e.what()); }
    }
    std::vector<uint32_t> banner;
    SwitchPanel switches;
    std::string bannerText;
    uint32_t bannerVersion = 0;
    if (config.sessionReplay) {
        replayStream = config.sessionReplay->stream;
        playback = config.sessionReplay->physics;
    } else if (replaying) playback = physics;
    auto startInput = [&] {
        if (online) return; // networking owns input and rollback; no legacy recorder callbacks
        if (config.ghostReplay) { // the sim reads the ring (RaceSim::Step, pad slot 2 with 0x800A951C)
            replayDriver.mode = ReplayDriver::Mode::kOff;
            replayDriver.Attach(race);
            return;
        }
        if (replaying) replayDriver.StartPlayback(replayStream, data.constants.gameMode);
        else replayDriver.StartRecording(data.constants.gameMode);
        replayDriver.Attach(race);
    };
    startInput();
    auto replayOver = [&] { return replayDriver.ended || (config.ghostReplay && race.HasGhost() && race.Ghost().replayEnded); }; // 0x800A8D68
    bool replayWritten = false;
    // Player 1's controller as the race overlay reads it (platform/input/ps1_pad.h): the pad object 0x800A9528, polled every
    // field (0x8007FC30 with the race's handlers), its logical pad built every race frame (0x80014BB4 from BeginFrame) through
    // the key tables of the pad block, the motors fed after every step (the tail of 0x800133F0). The keyboard is merged at
    // the logical level (below). The buffer is larger than the object: the original writes a function above 8 that takes an
    // axis past it (ps1_pad.h BuildRaceLogical).
    namespace padobj = input::pad_object;
    const input::PadTables padTables = input::PadTables::Load(LoadExeImage(disc));
    std::vector<uint8_t> padBlock = config.padBlock;
    if (padBlock.size() != input::pad_block::kSize) { // the new game's pad block (0x800104A0: EXE tables, pad configuration)
        const career::CareerState fresh = career::NewCareer(career::ReadNewGameDefaults(disc));
        const uint8_t* b = reinterpret_cast<const uint8_t*>(&fresh) + 0x0A;
        padBlock.assign(b, b + input::pad_block::kSize);
    }
    std::array<uint8_t, 0x200> padObject{};
    input::InitTracker(padObject.data() + padobj::kTracker, padTables);
    std::array<uint8_t, 0x200> padScratch{}; // the logical pad of fields without a race frame (discarded)
    auto keyTablesFor = [&](const input::Ps1PadFrame& f) { // ours: the triggers profile for pads with analogue triggers
        std::array<uint8_t, 4 * input::pad_block::kTableSize> t{};
        std::copy(padBlock.begin(), padBlock.begin() + std::ptrdiff_t(t.size()), t.begin());
        if (config.triggerPedals && f.pressure) {
            const std::array<uint8_t, 11> analog = input::TriggerPedalTable(t.data() + input::pad_block::kTableSize);
            std::copy(analog.begin(), analog.end(), t.begin() + input::pad_block::kTableSize);
        }
        return t;
    };
    // The right stick looks around unless it already drives: pedals, custom steering or the original's key configuration.
    auto rightStickLooks = [&] {
        if (!OverlayRightStickLook()) return false;
        const input::Ps1PadFrame& f = window.RacePad();
        if (OverlayDesktopCustomBindings()) return OverlayDesktopBindings().steeringStick == 0;
        const auto tables = keyTablesFor(f);
        return !RightStickInKeyTable(std::span(tables).subspan(input::pad_block::kTableSize, input::pad_block::kTableSize));
    };
    uint8_t padTypeLogged = 0xFF;
    // 0x801D5867 of a licence test: its licence, 0 S .. 5 B (ovl4 0x80010078 writes 0x80010000(test name) there); the HUD
    // (0x8002E63C) draws the course map in game mode 3 only when it is 0.
    int licenceIndex = 0;
    if (raceOptions.license) {
        try {
            licenceIndex = career::LicenceOfTest(career::EventMenuData::Load(LoadOverlayImage(disc, 4)), raceOptions.license->name);
        } catch (const std::exception& e) {
            std::printf("hud: licence of %s unknown (%s)\n", raceOptions.license->name.c_str(), e.what());
        }
    }
    auto writeReplay = [&] { // --replay-out: the recorded race in the .gmr layout
        if (nativeRaceUsed || config.replayOut.empty() || replaying || replayWritten || replayDriver.stream.Frames() == 0) return;
        ReplayStream s = replayDriver.stream;
        s.End(false); // 0x800167D0: the last run flushed
        ReplayFile file = BuildReplayFile(vol, data, race.CarCount(), activeOptions, s);
        file.drive = PackDriveRecord(drive);
        // the original's replay file format (.gmr) or a memory card image (.mcd: the title's Replay Theater lists it)
        if (WriteReplayOut(config.replayOut, file, data.params.empty() ? nullptr : &data.params[0], disc)) {
            std::printf("replay: %d frames (%u bytes coded)\n", s.Frames(), unsigned(s.Used()));
            replayWritten = true;
        }
    };
    ShellLog shellLog;
    shellLog.license = raceOptions.license;
    if (!online) shellLog.Attach(race);
    // Visual damage (gt2view/visual_damage.h): offline races feed the impacts of every step directly and
    // clear the repaired car through ShellLog's repaired hook; online races consume the session's
    // confirmed events (EventKind::Impact / Repair) below and clear everything on an authority restore.
    // Visual damage is read once per race from Graphics and performance.
    const bool visualDamageEnabled = pc::visualDamage;
    const bool breakLamps = visualDamageEnabled && pc::lampDamage;
    std::vector<gt2::VisualDamage> damage(race.CarCount());
    std::vector<bool> damagePushed(race.CarCount(), false); // the car's dents were on its slot at the last frame
    std::vector<int> ghostSlots(race.CarCount(), -1); // the alias slot the ghost look last used (-1 = none)
    if (visualDamageEnabled && !online) shellLog.visualDamage = &damage;
    bool standingsPrinted = false;
    std::printf("race: %s, %zu car(s), %u lap(s), hold %u fields, player heading %d, chunk %d\n", trackName.c_str(), race.CarCount(), raceOptions.laps, race.HoldFrames(),
                race.Telemetry(localCar).heading, race.CarAt(localCar).body.chunkIndex);

    renderer.clearColor[0] = 0.45f; renderer.clearColor[1] = 0.58f; renderer.clearColor[2] = 0.78f;
    SceneAssets assets(renderer, vol, true, visualDamageEnabled);
    assets.SetOriginalOpponentModels(data.originalCatalogueOpponents);
    // Post-race previews share the race allocation; a separate slot zero would
    // overwrite geometry/textures still needed when restarting this race.
    struct PanelAssetsScope {
        Panels* panels;
        ~PanelAssetsScope() { if (panels) panels->SetCarAssets(nullptr); }
    } panelAssetsScope{panels};
    if (panels) panels->SetCarAssets(&assets);
    assets.SetGt4Enabled(OverlayGt4ModelSet());
    ProceduralCockpit cockpit(renderer);
    // Sponsor boards (sponsor_boards.h, 0x800275E8): the original seeds its generator with the VSync counter at the
    // race load; a screenshot / scripted run uses a fixed seed (the attract race's, 0x14D57) so that it is reproducible.
    SponsorTable sponsorTable; // outlives the uploads: they refer to its logo images
    std::vector<SponsorUpload> sponsors;
    try {
        const uint32_t seed = config.sponsorSeedGiven ? config.sponsorSeed : (!config.shotPath.empty() || config.deterministic) ? 0x14D57u : uint32_t(gt2::os::TickCountMs() / 17u);
        const CourseInfoTable info = ParseCourseInfo(vol.Read(".crsinfo"));
        uint16_t flags = data.courseIndex >= 0 ? info.entries[size_t(data.courseIndex)].flags : uint16_t(0x40);
        if (data.modCourse) flags = data.modCourse->info.hasEntry ? data.modCourse->info.flags : uint16_t(0x40); // a mod course's own flags (mods.h)
        sponsorTable = ParseSponsorTable(vol.Read(".crstims.tsd"));
        sponsors = PlaceSponsorBoards(sponsorTable, LoadSponsorSlots(LoadOverlayImage(disc, kRaceOverlayIndex)), config.sponsorCategory, seed, flags);
        std::printf("sponsor boards: category %s, seed 0x%X, %zu slots\n", config.sponsorCategory.c_str(), seed, sponsors.size());
    } catch (const std::exception& e) {
        std::printf("sponsor boards: none (%s)\n", e.what());
        sponsors.clear();
    }
    if (data.modCourse) { // a mod course: its texture pack, backdrop and flags (mod_scene.h)
        const SceneAssets::TrackSources sources = ModTrackSources(*data.modCourse);
        assets.UseTrack(trackName, data.track, -1, &sponsors, &sources);
    } else {
        assets.UseTrack(trackName, data.track, -1, &sponsors);
    }
    LoadingMark("scenery");
    PreloadModOpponents(assets, data); // --ai-cars mod cars with glTF bodies: loaded under their race ids first (mod_scene.h)
    int carSlot;
    if (data.modCar && data.mod.externalMesh) { // a mod body: the glTF through the renderer's external texture path
        SceneAssets::ExternalCar external;
        external.mesh = data.mod.mesh.get();
        external.scale = float(data.mod.meshScale);
        external.reflection = int(data.mod.meshReflection); // the reflection pass of the glTF body (car_json.md "Reflections")
        for (size_t k = 0; k < 3; k++) { external.wheelFront[k] = float(data.mod.wheelFront[k]); external.wheelRear[k] = float(data.mod.wheelRear[k]); }
        for (size_t k = 0; k < 2; k++) { external.wheelRadius[k] = float(data.mod.wheelRadius[k]); external.wheelWidth[k] = float(data.mod.wheelWidth[k]); }
        carSlot = assets.UseExternalCar(carId, external);
    } else {
        carSlot = -1;
    }
    { // the body models with the wheels of the race's car setup (loaded here so that later look-ups find them)
        WheelTemplates wheelTemplates = GeneratedWheelTemplates();
        std::array<int16_t, 4> dishes = kWheelDishDepths;
        try {
            const GuestImage exe = LoadExeImage(disc);
            wheelTemplates = LoadWheelTemplates(exe);
            dishes = LoadWheelDishDepths(exe);
        } catch (const std::exception& e) {
            std::printf("wheels: the executable's templates are not available (%s), generated ones used\n", e.what());
        }
        const CarParamTables partTables = CarParamTables::Load(vol);
        for (size_t i = 0; i < race.CarCount() && i < data.carIds.size(); i++) {
            const WheelArea area = WheelAreaOf(race, i, data, wheelTemplates, dishes);
            const auto& body=race.CarAt(i).body;
            SceneAssets::RaceWheelGeometry geometry;
            for(size_t axle=0;axle<2;++axle) {geometry.radius[axle]=body.wheelRadius[axle]/4096.f;geometry.rideHeight[axle]=body.rideHeight[axle]/4096.f;}
            if (!(i == localCar && data.modCar) && i < data.configs.size()) geometry.drop = gt2::SpringDrop(partTables, data.configs[i]);
            const uint32_t look = !(i == localCar && data.modCar) && i < data.configs.size() ? gt2::LookOf(partTables, data.configs[i]) : 0;
            if (i == localCar && carSlot < 0) carSlot = assets.UseCar(data.modCar ? data.mod.modelId : carId, std::string(), &area, &geometry, true, look);
            else if (const ResolvedCar* m = OpponentMod(data, i); m && !m->externalMesh) assets.UseCar(m->modelId, "race:"+std::to_string(i)+":"+data.carIds[i], &area, &geometry); // a mod AI car on a disc body: under its id
            else if (i != localCar) assets.SetCarStyling(assets.UseCar(data.carIds[i], "race:"+std::to_string(i)+":"+data.carIds[i], &area, &geometry, true, look), i < data.configs.size() ? gt2::StylingBits(data.configs[i]) : uint16_t(0));
            if (i == localCar && !data.modCar && i < data.configs.size()) assets.SetCarStyling(carSlot, gt2::StylingBits(data.configs[i]));
        }
        if (carSlot < 0 && !(data.modCar && data.mod.externalMesh)) carSlot = assets.UseCar(data.modCar ? data.mod.modelId : carId);
        if (panels && localCar < data.configs.size() && localCar < data.carIds.size() && !data.modCar)
            panels->SetCarWheels(PackCarId(data.carIds[localCar]), data.configs[localCar].word00, gt2::LookOf(partTables, data.configs[localCar]), gt2::SpringDrop(partTables, data.configs[localCar]), gt2::StylingBits(data.configs[localCar]));
        // Fitted wheels (the race load ovl0 0x80028F5C, every car: CarConfig +0x00 -> 0x800615E8 loads the carwheel/ TIM,
        // its CLUT over the chosen paint's CLUT 0 = the rims' CLUT, 0x800678E8(buffer, slot, 0) its 48 x 48 image over the
        // car texture's top-left texels; game/menu/menu_car.h MenuWheelFile / LoadMenuWheelTexture).
        try {
            const menu::MenuWheelFiles wheelFiles = menu::LoadMenuWheelFiles(vol, LoadExeImage(disc));
            for (size_t i = 0; i < race.CarCount() && i < data.carIds.size() && i < data.configs.size(); i++) {
                if ((i == 0 && data.modCar) || OpponentMod(data, i)) continue; // a mod's own wheels
                const uint32_t word = data.configs[i].word00;
                const int file = menu::MenuWheelFile(wheelFiles, word);
                if (file < 0 && !rims::Dressed(word)) continue;
                const int slot = i == localCar ? carSlot : assets.UseCar(data.carIds[i],"race:"+std::to_string(i)+":"+data.carIds[i]);
                if (slot < 0) continue;
                assets.SetCarRim(slot, word);
                if (file < 0) continue;
                const menu::MenuWheelTexture wheel = menu::LoadMenuWheelTexture(vol, wheelFiles.paths[size_t(file)]);
                assets.SetCarWheelTexture(slot, wheel.image, wheel.words, wheel.rows, wheel.clut);
                std::printf("wheels: car %zu (%s) fitted with %s\n", i, data.carIds[i].c_str(), wheelFiles.paths[size_t(file)].c_str());
            }
        } catch (const std::exception& e) {
            std::printf("wheels: fitted wheels not loaded (%s)\n", e.what());
        }
    }
    if (carSlot < 0) throw std::runtime_error("no free car slot in the scene");
    // A mod course's objects (external glTF meshes, mod_scene.h): in the scene slots left after the cars.
    LoadingMark("cars");
    const std::vector<CourseObjectDraw> courseObjects = data.modCourse ? LoadCourseObjects(assets, *data.modCourse) : std::vector<CourseObjectDraw>{};
    // Tyre smoke (gt2view/particles.h): the original's sprite pool, updated before and fed after every step. The
    // wheel records' z comes from each car's .cdo (a mod mesh: its wheel centres).
    bool particles = config.particles;
    SmokePool smoke;
    ImpactDebris debris;
    ExhaustFlame exhaustFlame; // the player's car
    OverrunFlame overrunFlame; // now and then a long one, with the overrun up high
    std::vector<std::array<int16_t, 4>> smokeWheelZ(race.CarCount(), std::array<int16_t, 4>{});
    // Our own smoke (smoke.h) in the original's place unless the HUD page asks for that one, and what the player's exhaust adds.
    SmokeCloud cloud;
    TyreMarks tyreMarks; // the rubber on the road, every car's
    TunnelMap tunnels;   // where the course runs under a roof (tunnel_map.h)
    RaceLine raceLine;   // where to drive and where to brake (racing_line.h)
    ExhaustSmoke exhaustSmoke;
    ManifoldWarning manifold;
    bool cloudTextures = false;
    struct PlayerEngine {
        wear::Wear wear;
        bool turbo = false, diesel = false;
        double power = 1; // the share of a fresh engine's: the lamp on the dash
        std::optional<std::pair<dyno::Parts, dyno::Map>> tune;
        std::optional<dyno::Map> own; // the ECU's map as it is in the garage, as tables; for the datalog, and for the engine if `mapped`
        std::array<std::optional<dyno::Map>, dyno::kModes> others; // the same of the car's other maps
        bool mapped = false;   // the tables are the player's: they count at part throttle too
        dyno::Datalog log;     // of this drive
        EngineHeat heat;       // of this race
        double noted = 0;      // of its harm, in the log
        int lamp = 0;          // of the dash
        std::vector<wear::Fault> faults;
        bool capped = false;   // for an event's power limit: nothing at the wheel gives more
        bool eased = false;    // the B-Spec driver has gone down to Normal to let it cool
        int easedFrom = 0;     // the map to go back to
        std::array<std::array<float, 3>, 2> last{};
        bool known = false;
    } engine;
    sim::AidLamps aidLamps;
    // What the player turns at the wheel: the boost controller, the ECU, the driver's aids.
    struct EngineTrims {
        dyno::Trim now;
        TrimSetup setup;
        int item = 0;                         // TrimItem
        int panel = 0;                        // in the pause: one of those, or kPanelGauges, kPanelSize
        bool gaugesTurned = false;            // there, and not yet saved
        dyno::Trim kept;                      // what a restarted race takes over: the settings the car keeps
        bool restore = false;
        bool fresh = true;                    // the race does not know the ECU's tables yet
        size_t next = 0;                      // of the replayed log
        bool paused = false;                  // the pad turns them in the pause, not the pause menu
        bool direct = false;                  // from the wheel, past that menu: closing them goes back to the race
        int shownUntil = 0;                   // the banner, a step
        int pressUntil = 0;                   // the sticker of a button that does one thing: up, down, a click of a stick
        TrimText press;
        std::array<int, 4> held{};            // fields a direction has been down
    } trims;
    const auto readFaults = [&](const dyno::Parts& parts) { engine.lamp = wear::Lamp(engine.wear, parts, engine.power), engine.faults = wear::FaultsOf(engine.wear, parts); };
    const auto readEngine = [&] {
        engine = {}, trims = {};
        if (!(!online && localCar < data.configs.size() && localCar < data.carIds.size() && data.carIds[localCar].size() == 5 && !data.modCar)) return;
        try {
            const CarConfig& own = data.configs[localCar];
            engine.wear = wear::Of(own);
            const dyno::Parts parts = DynoPartsOf(CarParamTables::Load(vol), own);
            engine.power = wear::PitCrew({engine.wear, parts, dyno::RunningMap(own, parts)}).Power();
            readFaults(parts);
            engine.turbo = parts.Turbo(), engine.diesel = dyno::Diesel(PackCarId(data.carIds[localCar]));
            auto& has = trims.setup.has;
            if (dyno::Active(PackCarId(data.carIds[localCar]), own)) {
                engine.tune.emplace(parts, dyno::RunningMap(own, parts));
                engine.tune->second = dyno::WithPops(engine.tune->second, fuel::Pops(own)), dyno::Clamp(engine.tune->second, parts);
                if (dyno::TablesFit(parts)) {
                    engine.own = dyno::CurrentMap(own.pad82, parts), dyno::Clamp(*engine.own, parts), engine.mapped = bool(engine.own->tables);
                    if (!engine.own->tables) dyno::SetTables(*engine.own, parts, dyno::TablesOf(parts, *engine.own));
                }
                has[kTrimMap] = engine.tune->second.modes && dyno::ModesFit(parts), engine.capped = trims.setup.capped = PowerCapOf(own) > 0;
                has[kTrimPops] = dyno::FuelTrims(parts) && !parts.pump, has[kTrimAntilag] = dyno::AntilagFits(parts);
            }
            if (localCar < data.params.size() && data.params[localCar].tcsGain10) trims.setup.tcsGains = TcsFalloffGains(CarParamTables::Load(vol), own); // a drift contest takes it away
            has[kTrimTcs] = !trims.setup.tcsGains.empty();
            if (localCar < data.params.size()) { // ABS where the wheels would lock without it, abs_parts.h
                has[kTrimAbs] = data.constants.lockUps && data.params[localCar].reserved15E[25] != sim::kNoAbsMark;
                has[kTrimEsp] = data.params[localCar].asmYawGain100 != 0;
            }
            if (!replaying) trims.kept.off = AidsOff()[data.carIds[localCar]] & ((has[kTrimAbs] ? dyno::kAbsOff : 0) | (has[kTrimEsp] ? dyno::kEspOff : 0)), trims.restore = trims.kept.off != 0;
            has[kTrimValve] = (own.exhaustByte & 3) != 0, trims.setup.valve = !fuel::ValveShut(own); // a sports exhaust has one
            has[kTrimColour] = dyno::Active(PackCarId(data.carIds[localCar]), own) && (gauges::Fitted(own.byte7B, gauges::kMixture) || (parts.Turbo() && gauges::Fitted(own.byte7B, gauges::kBoost)));
            has[kTrimLights] = true;
            if (!has[kTrimMap] && !parts.carburettor && !parts.pump) { // it says why; jets have one map and nothing to say about it
                has[kTrimMap] = true, trims.setup.oneMap = parts.computer ? "Flash the ECU on the dyno once: then Eco, Normal and Aggressive are here" : "Factory ECU: one map. An aftermarket ECU brings four";
                trims.item = kTrimMap + 1; // it is not what comes up first
            }
            if (!has[kTrimMap] || trims.setup.oneMap) // the aids are never the first: nobody switches them off by accident
                while (!has[size_t(trims.item)] || trims.item == kTrimAbs || trims.item == kTrimEsp || (trims.item == kTrimMap && trims.setup.oneMap)) trims.item = (trims.item + 1) % kTrimItems;
            trims.setup.tcs = fuel::TcsOff(own) ? 0 : std::clamp<int>(abs::Level(own), 1, std::max<int>(1, int(trims.setup.tcsGains.size())));
        } catch (const std::exception& e) {
            std::printf("exhaust smoke: disabled (%s)\n", e.what());
        }
    };
    readEngine();
    const auto cloudOn = [&] { return particles && !OverlayHudVisibility().classicSmoke; };
    // The tailpipes of the player's car: its own places where they are known, else behind the left rear wheel.
    struct { std::string car; Tailpipe at; bool known = false; } tailpipe;
    const auto findTailpipe = [&] { // any other car: where its bumper shows one
        const std::string& id = data.carIds[localCar];
        if (tailpipe.car != id && !data.modCar) {
            tailpipe.car = id, tailpipe.known = false;
            try {
                tailpipe.at = FindTailpipe(assets.SlotModel(carSlot), ParseCarTexture(vol.Read("carobj/" + id + ".cdp")));
                tailpipe.known = true;
                std::printf("tailpipe: %s, x %.2f y %.2f z %.2f%s%s\n", id.c_str(), tailpipe.at.x, tailpipe.at.y, tailpipe.at.z, tailpipe.at.twin ? ", twin" : "", tailpipe.at.found ? "" : ", guessed");
            } catch (const std::exception& e) {
                std::printf("tailpipe: %s: %s\n", id.c_str(), e.what());
            }
        }
        const float rear = smokeWheelZ[localCar][2] / 4096.f;
        const Tailpipe& pipe = tailpipe.at;
        if (tailpipe.known && !data.modCar) exhaustFlame.Place(pipe.twin ? -std::abs(pipe.x) : pipe.x, pipe.twin ? std::abs(pipe.x) : pipe.x, pipe.y, pipe.z);
        else exhaustFlame.Place(-.50f, -.46f, .08f, rear + (rear > 0 ? .85f : -.85f));
    };
    const auto placeExhaust = [&] {
        const std::string& id = data.carIds[localCar];
        const bool ownPipes = !data.modCar && assets.UsesGt4(carSlot) && !assets.Gt4Pipes(carSlot).empty(); // the body has pipes of its own
        if (id.starts_with("zsu1")) exhaustFlame.Place(-.385f, -.361f, .15f, 2.25f); // the WRX: one big pipe
        else if (id.starts_with("zvg1")) exhaustFlame.Place(-.53f, -.49f, .15f, 1.80f); // the Golf I: one small pipe on the left
        else if (OwnCarBodies().contains(id)) { // the E46 on their GT4 bodies
            if (id == "zbc3s" && assets.UsesGt4(carSlot)) { // the pipes of the body's own file (native-26-0)
                const auto left = assets.Gt4BodyPoint(carSlot, {-.332f, .184f, 2.45f}), right = assets.Gt4BodyPoint(carSlot, {-.243f, .184f, 2.45f});
                exhaustFlame.Place(left[0], right[0], left[1], left[2]);
            } else if ((id.starts_with("zbe8") || id.starts_with("zbf8")) && assets.UsesGt4(carSlot)) { // the E36: twin pipe on the left
                const auto left = assets.Gt4BodyPoint(carSlot, {-.548f, .208f, 2.265f}), right = assets.Gt4BodyPoint(carSlot, {-.473f, .208f, 2.265f});
                exhaustFlame.Place(left[0], right[0], left[1], left[2]);
            } else if (id.starts_with("zto2") && assets.UsesGt4(carSlot)) { // the AE86 N2: twin pipe on the left
                const auto left = assets.Gt4BodyPoint(carSlot, {-.460f, .048f, 2.115f}), right = assets.Gt4BodyPoint(carSlot, {-.390f, .048f, 2.115f});
                exhaustFlame.Place(left[0], right[0], left[1], left[2]);
            } else if (id.starts_with("zse1") && assets.UsesGt4(carSlot)) { // the Leon: one oval pipe on the left
                const auto left = assets.Gt4BodyPoint(carSlot, {-.320f, .045f, 1.970f}), right = assets.Gt4BodyPoint(carSlot, {-.320f, .045f, 1.970f});
                exhaustFlame.Place(left[0], right[0], left[1], left[2]);
            } else if (id.starts_with("zct5") && assets.UsesGt4(carSlot)) { // the Citroen C15: one small pipe on the left
                const auto left = assets.Gt4BodyPoint(carSlot, {-.590f, .187f, 1.885f}), right = assets.Gt4BodyPoint(carSlot, {-.548f, .187f, 1.885f});
                exhaustFlame.Place(left[0], right[0], left[1], left[2]);
            } else if (id.starts_with("zbd") && assets.UsesGt4(carSlot)) { // the E46 saloon: twin pipe on the left
                const auto left = assets.Gt4BodyPoint(carSlot, {-.55f, .174f, 2.32f}), right = assets.Gt4BodyPoint(carSlot, {-.475f, .174f, 2.32f});
                exhaustFlame.Place(left[0], right[0], left[1], left[2]);
            } else if (id.starts_with("zfp1") && assets.UsesGt4(carSlot)) { // the Punto: one oval pipe on the left
                const auto left = assets.Gt4BodyPoint(carSlot, {-.350f, .069f, 1.855f}), right = assets.Gt4BodyPoint(carSlot, {-.350f, .069f, 1.855f});
                exhaustFlame.Place(left[0], right[0], left[1], left[2]);
            } else if ((id.starts_with("zbh5") || id.starts_with("zbj5")) && assets.UsesGt4(carSlot)) { // the M140i and the M135i: one round pipe on each side
                const auto left = assets.Gt4BodyPoint(carSlot, {-.419f, .161f, 2.19f}), right = assets.Gt4BodyPoint(carSlot, {.419f, .161f, 2.19f});
                exhaustFlame.Place(left[0], right[0], left[1], left[2]);
            } else if (id == "zmt3n" && assets.UsesGt4(carSlot)) { // the M3 E30: one round pipe on the left
                const auto left = assets.Gt4BodyPoint(carSlot, {-.460f, .125f, 2.290f}), right = assets.Gt4BodyPoint(carSlot, {-.405f, .125f, 2.290f});
                exhaustFlame.Place(left[0], right[0], left[1], left[2]);
            } else if (id.starts_with("zfs") && assets.UsesGt4(carSlot)) { // the Polonez: one thin pipe on the right
                const auto left = assets.Gt4BodyPoint(carSlot, {.319f, .201f, 2.153f}), right = assets.Gt4BodyPoint(carSlot, {.363f, .201f, 2.153f});
                exhaustFlame.Place(left[0], right[0], left[1], left[2]);
            } else if (id.starts_with("zto6") && assets.UsesGt4(carSlot)) { // Tsuchiya's AE86: twin pipe on the left
                const auto left = assets.Gt4BodyPoint(carSlot, {-.485f, .113f, 2.145f}), right = assets.Gt4BodyPoint(carSlot, {-.417f, .113f, 2.145f});
                exhaustFlame.Place(left[0], right[0], left[1], left[2]);
            } else if (id.starts_with("zft") && assets.UsesGt4(carSlot)) { // the Fiat 126p: one small pipe on the left
                const float y = id == "zft6n" ? .108f : .088f;
                const auto left = assets.Gt4BodyPoint(carSlot, {-.318f, y, 1.570f}), right = assets.Gt4BodyPoint(carSlot, {-.282f, y, 1.570f});
                exhaustFlame.Place(left[0], right[0], left[1], left[2]);
            } else if (id.starts_with("zvg") && assets.UsesGt4(carSlot)) { // the Golf IV: the pipe hides under the bumper on the left
                const auto left = assets.Gt4BodyPoint(carSlot, {-.390f, .105f, 2.060f}), right = assets.Gt4BodyPoint(carSlot, {-.390f, .105f, 2.060f});
                exhaustFlame.Place(left[0], right[0], left[1], left[2]);
            } else if (id.starts_with("zsu3") && assets.UsesGt4(carSlot)) { // the Impreza GC8: one big pipe
                const auto left = assets.Gt4BodyPoint(carSlot, {-.3455f, .139f, 2.255f}), right = assets.Gt4BodyPoint(carSlot, {-.3455f, .139f, 2.255f});
                exhaustFlame.Place(left[0], right[0], left[1], left[2]);
            } else if (ownPipes) exhaustFlame.Place(assets.Gt4Pipes(carSlot));
            else if (id.starts_with("zbd")) exhaustFlame.Place(-.576f, -.566f, .174f, 2.33f);
            else if (id.starts_with("zbc") || id.starts_with("zbt")) exhaustFlame.Place(-.329f, -.243f, .184f, 2.46f);
            else findTailpipe();
        } else if (!id.starts_with("zbc") && !id.starts_with("zbd") && !id.starts_with("zbt")) {
            if (ownPipes) exhaustFlame.Place(assets.Gt4Pipes(carSlot));
            else findTailpipe();
        }
    };
    if (particles) {
        try {
            smoke.LoadFadeScale(LoadOverlayImage(disc, kRaceOverlayIndex));
            for (size_t i = 0; i < race.CarCount() && i < data.carIds.size(); i++) {
                if (i == 0 && data.modCar && data.mod.externalMesh) {
                    for (size_t w = 0; w < 4; w++) smokeWheelZ[i][w] = int16_t(std::lround((w < 2 ? data.mod.wheelFront[2] : data.mod.wheelRear[2]) * 4096.0));
                    continue;
                }
                if (const ResolvedCar* m = OpponentMod(data, i); m && m->externalMesh) {
                    for (size_t w = 0; w < 4; w++) smokeWheelZ[i][w] = int16_t(std::lround((w < 2 ? m->wheelFront[2] : m->wheelRear[2]) * 4096.0));
                    continue;
                }
                const int slot = i == localCar ? carSlot : assets.UseCar(data.carIds[i],"race:"+std::to_string(i)+":"+data.carIds[i]);
                if (slot >= 0)
                    for (size_t w = 0; w < 4; w++) smokeWheelZ[i][w] = assets.SlotModel(slot).wheels[w].x;
            }
        } catch (const std::exception& e) {
            std::printf("tyre smoke: disabled (%s)\n", e.what());
            particles = false;
        }
    }
    // HUD (gt2view/hud.h): the original's race font, gauge sheet and dial faces, fed from the simulation below.
    std::unique_ptr<Hud> hud;
    if (config.hud) {
        try {
            hud = std::make_unique<Hud>(renderer, vol, LoadExeImage(disc), LoadOverlayImage(disc, kRaceOverlayIndex));
            if(data.modCourse && data.modCourse->courseMap.empty()) {
                std::vector<std::array<float,3>> line;
                for(const auto& ch:data.track.chunks)line.push_back({ch.origin[0]/65536.0f,ch.origin[1]/65536.0f,ch.origin[2]/65536.0f});
                hud->UseCustomCourse(line);
            } else hud->UseCourse(data.modCourse ? data.modCourse->courseMap : trackName);
            EventCardInfo course;
            SetCourse(course, data.track, FinishDistance(data));
            for (auto& p : course.line) p[1] = -p[1]; // north to z
            hud->UseCourseLine(course.line, course.ring, course.mark);
        } catch (const std::exception& e) {
            std::printf("hud: disabled (%s)\n", e.what());
        }
    }
    // The mixture gauge of the dyno's cars: what the car's map gives at this engine speed (the race's own power comes
    // from the same map). A closed throttle cuts the fuel, part throttle runs at the normal mixture.
    LapDelta lapDelta; // the live gap to the best lap of this car on this course
    const auto startLapDelta = [&] {
        std::string name = trackName + "_" + carId;
        for (char& c : name) if (!std::isalnum(uint8_t(c)) && c != '_') c = '-';
        lapDelta.Start(data.extras.courseLength / 65536.0, lapStore.empty() || replaying || online || config.duel || config.contest || config.licenceLap ? std::filesystem::path() : lapStore / (name + ".txt"));
    };
    // What the player's engine does this moment by the ECU's tables: at this load, not flat out.
    const auto ownTables = [&](int mode) -> const dyno::Map& { // of the map the engine is on
        if (!engine.own->sets || mode == engine.own->mode || mode < 0 || mode >= dyno::kModes) return *engine.own;
        auto& other = engine.others[size_t(mode)];
        if (!other) {
            other = dyno::SetMode(*engine.own, mode);
            if (!other->tables) dyno::SetTables(*other, engine.tune->first, dyno::TablesOf(engine.tune->first, *other));
        }
        return *other;
    };
    const auto readDriven = [&](const sim::CarBody& body, const dyno::Map& running, double* load = nullptr) {
        return dyno::ReadDriven(engine.tune->first, ownTables(running.mode), running, body.engineRpm, sim::EngineCharge(body) / 4096.0, std::clamp(body.throttle / 4096.0, 0.0, 1.0), dyno::RaceHeat(running), load);
    };
    const auto keepLog = [&] { // for the dyno's Advanced pages; a drive of ten seconds or more
        if (engine.log.frames >= 300 && localCar < data.configs.size()) dyno::datalog::Keep(data.configs[localCar].pad82, engine.log);
        engine.log = {};
    };
    struct MixtureGauge {
        size_t car = SIZE_MAX;
        dyno::Trim trim;   // in `tune`'s map
        dyno::Map own;     // the map without it
        std::optional<std::pair<dyno::Parts, dyno::Map>> tune;
        double afr = 14.7, knock = 0, boost = 0; // boost: of the last frame, for the coolant
        double misfire = 0, fuelShort = 0; // seconds their lamps stay on
        EngineHeat heat;
        int step = -1;
        std::chrono::steady_clock::time_point last{};
    } mixture;
    const auto readMixture = [&](size_t car, const sim::CarBody& body, HudFrame& hf, int raceStep) {
        if (mixture.car != car) {
            mixture = {}, mixture.car = car;
            if (car < data.configs.size() && car < data.carIds.size() && data.carIds[car].size() == 5 && dyno::Active(PackCarId(data.carIds[car]), data.configs[car])) {
                try {
                    const dyno::Parts parts = DynoPartsOf(CarParamTables::Load(vol), data.configs[car]);
                    mixture.tune.emplace(parts, dyno::RunningMap(data.configs[car], parts)), mixture.own = mixture.tune->second;
                } catch (const std::exception& e) {
                    std::printf("hud: no mixture gauge (%s)\n", e.what());
                }
            }
        }
        if (car < data.configs.size()) hf.digitalBoost = gauges::Fitted(data.configs[car].byte7B, gauges::kBoost), hf.digitalMixture = gauges::Fitted(data.configs[car].byte7B, gauges::kMixture), hf.gaugeColour = OverlayGaugeColour();
        if (car == localCar && mixture.tune) {
            if (mixture.trim != trims.now) mixture.trim = trims.now, mixture.tune->second = dyno::Trimmed(mixture.own, mixture.tune->first, trims.now);
            if (trims.setup.Maps() && mixture.tune->first.Turbo()) hf.turbo = std::max(hf.turbo, dyno::BoostLimit10(mixture.tune->first) * 4096 / 10); // one scale for all of the maps
        }
        const auto now = std::chrono::steady_clock::now();
        const double seconds = std::min(std::chrono::duration<double>(now - mixture.last).count(), .25);
        const double step = 1 - std::exp(-seconds / .09); // the needle's lag
        mixture.last = now;
        const double load = std::clamp(hf.throttle / 4096.0, 0.0, 1.0);
        // The race's own time: a pause does not heat the engine.
        const double raced = mixture.step < 0 ? 0 : std::clamp((raceStep - mixture.step) / 30.0, 0.0, 1.0);
        mixture.step = raceStep;
        mixture.heat.Step(raced, {load, std::clamp(hf.rpm / double(std::max(1, hf.revLimitRpm)), 0.0, 1.0), uint16_t(hf.speedReadout) * .01609, mixture.boost, mixture.afr, mixture.knock > .5},
                          mixture.tune ? &mixture.tune->first : nullptr, mixture.tune ? &mixture.tune->second : nullptr);
        hf.coolant = car == localCar && !online ? engine.heat.coolant : mixture.heat.coolant;
        if (!mixture.tune) return;
        if (const auto& parts = mixture.tune->first; parts.original && parts.Turbo() && hf.turbo > 0 && hf.boost > 4096) { // the tables' figures of original cars are not a pressure
            const auto& boost = mixture.tune->second.boost10;
            const double top = *std::max_element(boost.begin(), boost.end()) / 10.0 * 4096;
            hf.boost = 4096 + int(std::min(1.0, (hf.boost - 4096) / double(std::max<int>(1, body.boostCap))) * top);
        }
        const bool mapped = car == localCar && engine.mapped && engine.tune && !online && !race.HasExternalDynamics();
        const auto at = mapped ? readDriven(body, mixture.tune->second) : dyno::Read(mixture.tune->first, mixture.tune->second, hf.rpm, dyno::RaceHeat(mixture.tune->second));
        const bool diesel = mixture.tune->first.diesel; // no throttle plate: the less fuel, the leaner
        const double afr = diesel ? load < .05 ? 30 : at.afr / std::max(load, .5) : load < .05 && hf.rpm > 1500 ? 16.5 : mapped ? at.afr : load < .6 ? 14.7 : 14.7 + (at.afr - 14.7) * std::min(1.0, (load - .6) / .3);
        const double off = car == localCar && !online && load > .3 ? wear::MixtureOff(engine.wear, mixture.tune->first) * std::min(1.0, (load - .3) / .4) + (race.Starves(size_t(localCar)) ? 2.5 : 0) : 0; // bad injectors, no fuel
        mixture.afr += (std::max(9.0, afr + off) - mixture.afr) * step;
        mixture.knock += ((load > (mapped ? .15 : .8) && body.revLimiterActive == 0 && at.knock > dyno::kKnockShown ? 1.0 : 0.0) - mixture.knock) * step;
        if (const auto& parts = mixture.tune->first; parts.backyard && parts.boostCap10 && hf.boost > 4096) // more than the map knows of
            hf.boost += int(backyard::MixtureOf(parts).boost * 4096 * std::min(1.0, (hf.boost - 4096) / 409.6 / parts.boostCap10));
        mixture.boost = mixture.tune->first.Turbo() ? std::max(0, hf.boost - 4096) / 4096.0 : 0;
        // A turbo that has not spooled up, or a worn one, does not trouble the coils or the pump yet.
        const auto& tuned = mixture.tune->first;
        const bool pulls = load > .8 && body.revLimiterActive == 0 && (!tuned.Turbo() || mixture.boost > at.boost * .8);
        mixture.misfire = pulls && at.misfire > 1e-6 ? 1.5 : std::max(0.0, mixture.misfire - seconds);
        mixture.fuelShort = pulls && at.injectorDuty > 1 ? 1.5 : std::max(0.0, mixture.fuelShort - seconds);
        hf.misfire = mixture.misfire > 0, hf.fuelShort = mixture.fuelShort > 0 ? tuned.carburettor || diesel ? 2 : 1 : 0;
        hf.mixture = true, hf.diesel = diesel, hf.afr = mixture.afr, hf.knock = mixture.knock > .5;
    };
    if (panels) panels->Upload();

    // Sound (game/audio): the cars' engine banks from the VOL, the effect bank, the ported per-frame logic on the
    // simulation's bodies, the native mixer on the default device. Optional: --no-sound, --shot, or no device.
    uint8_t musicVolume = shell::keptMusicVolume.value >= 0 ? uint8_t(shell::keptMusicVolume.value) : config.pcSettings && config.pcSettings->haveCareerOptions ? config.pcSettings->options.musicVolume : uint8_t(0xF0); // 0x801C9993 (0xF0 = new game); the radio of the pause turns it
    std::unique_ptr<audio::MusicPlayer> musicPlayer; // declared first: the mixer (in raceAudio) pulls from it until destroyed
    std::unique_ptr<audio::RaceAudio> raceAudio;
    if (config.sound && config.shotPath.empty()) {
        try {
            std::vector<audio::CarSoundSetup> setups(data.sound.begin(), data.sound.begin() + std::ptrdiff_t(carCount));
            for (size_t i = 0; i < setups.size(); i++) setups[i].controlClass = (i == localCar && !raceOptions.aiPlayer) ? 2 : 0, setups[i].diesel = i < data.carIds.size() && data.carIds[i].size() == 5 && dyno::Diesel(PackCarId(data.carIds[i]));
            const CarParamTables soundTables = CarParamTables::Load(vol);
            const auto engineNames = ParseUniStrDb(vol.Read(RegionalDataPath(vol, "carparam/usa_unistrdb.dat", "carparam/eng_unistrdb.dat")));
            for (size_t i = 0; i < setups.size() && i < data.configs.size() && !data.modCar; i++) {
                if (setups[i].controlClass == 2) setups[i].turboFit = TurboFitOf(soundTables, data.configs[i]), FitCarburettors(setups[i], soundTables, data.configs[i]);
                setups[i].kit = EngineKitOf(soundTables, data.configs[i]);
                setups[i].computed = ComputedCarOf(soundTables, engineNames, data.configs[i], setups[i].controlClass == 2);
            }
            raceAudio = std::make_unique<audio::RaceAudio>();
            raceAudio->Load(vol, LoadExeImage(disc), LoadOverlayImage(disc, kRaceOverlayIndex), setups, data.carIds);
            std::string error;
            if (!config.recordAudio.empty() && !raceAudio->RecordTo(config.recordAudio)) throw std::runtime_error("cannot write " + config.recordAudio);
            if (!raceAudio->OpenDevice(error)) { std::printf("sound: no output device (%s); running silently\n", error.c_str()); raceAudio.reset(); }
            else std::printf("sound: engine set %05u (exhaust %c%u), turbo sound %d at %.1f bar, recorded engine %d, %zu car(s)\n", data.sound[localCar].soundId, data.sound[localCar].exhaustByte >= 4 ? 't' : 'n',
                             unsigned(data.sound[localCar].exhaustByte & 3), setups[localCar].turboFit.sound, setups[localCar].turboFit.bar, int(setups[localCar].kit), setups.size());
        } catch (const std::exception& e) {
            std::printf("sound: disabled (%s)\n", e.what());
            raceAudio.reset();
        }
    }
    const shell::PcSettings* pc = config.pcSettings;
    if (raceAudio && !config.reverb) raceAudio->SetReverbEnabled(false);
    if (raceAudio) tunnels = TunnelsOf(data.track, race, data.extras.courseLength / 65536., data.shell.pointToPoint, [&](const std::array<float, 3>& p) { return assets.RoofHeight(p); });
    if (raceAudio && pc && pc->haveCareerOptions) raceAudio->SetMasterVolume(pc->options.sfxVolume); // options +0xB4 (title)
    // The race music: XA streamed from MUSIC.DAT into the mixer's CD input (game/audio/music_player.h).
    if (raceAudio && config.music) {
        try {
            musicPlayer = std::make_unique<audio::MusicPlayer>();
            musicPlayer->Open(config.discPath, LoadExeImage(disc));
            musicPlayer->SetVolume(musicVolume);
            raceAudio->AttachMusic(musicPlayer.get());
            std::printf("music: MUSIC.DAT at LBA %u, %zu tracks\n", musicPlayer->MusicLba(), musicPlayer->TrackCount());
        } catch (const std::exception& e) {
            std::printf("music: disabled (%s)\n", e.what());
            musicPlayer.reset();
        }
    }
    audio::RaceMusicBytes raceMusic = initRaceMusic(online ? nullptr : &race.Shell().State());
    std::printf("music: intro %d, race track %u, hold %u fields\n", int(int8_t(raceMusic.request)), unsigned(raceMusic.raceTrack), race.HoldFrames());
    // 0x80029B60 once per race frame: the shell's request bytes -> the stream driver.
    auto stepMusic = [&] {
        if (online) { audio::UpdateRaceMusic(raceMusic, musicPlayer.get()); return; }
        sim::RaceShellState& s = race.Shell().State();
        raceMusic.loop = s.musicRequestFlag;
        raceMusic.request = s.musicRequest;
        raceMusic.raceTrack = s.musicRaceTrack;
        raceMusic.next = s.music2F0;
        raceMusic.kind = s.music2F1;
        const uint8_t before = raceMusic.playing;
        audio::UpdateRaceMusic(raceMusic, musicPlayer.get());
        if (raceMusic.playing != before)
            std::printf("music: %s %d%s\n", int8_t(raceMusic.playing) < 0 ? "stop" : "play", int(int8_t(raceMusic.playing)), raceMusic.loop ? " (loop)" : "");
        s.musicRequestFlag = raceMusic.loop;
        s.musicRequest = raceMusic.request;
        s.music2F0 = raceMusic.next;
    };
    shellLog.audio = raceAudio.get();
    audio::Listener listener;
    Vec3 listenerEye{0, 0, 0};
    bool listenerValid = false;
    int stepsSinceListener = 0;
    std::vector<sim::PadRecord> pads(race.CarCount());
    int steps = 0;
    WheelRaceTrace wheelTrace;
    WheelShiftHint wheelShiftHint;
    WheelDrivingAids wheelDrivingAids;
    WheelGearbox wheelGearbox;
    GearGuard gearGuard; // a downshift the engine could not take
    struct { int until = 0; bool broke = false, reverse = false; int saved = 0; } moneyShift; // its notice in the middle of the screen
    int reverseGrinds = 0; // until this step: the teeth of reverse, which did not go in
    bool wheelGrinds = false; // the lever was pushed into a gear without the clutch
    int shiftRequest = 0;
    int cameraMode = 0; // --old-camera only

    // The race camera (game/camera): the original's camera object, updated after every physics step like 0x800100F4.
    // Options: the title's Camera Position / View Angle (--camera / --view-angle override), the overlay's tables, the
    // course's trackside cameras (used when the shell's demo flag is set: --attract), the cars' LOD 0 shapes.
    const camera::CameraConstants cameraConstants = camera::LoadCameraConstants(LoadOverlayImage(disc, kRaceOverlayIndex));
    std::vector<uint8_t> cameraTro; // the course's trackside cameras (a mod course: its own list, mod_scene.h)
    camera::ReplayCameraData replayCameras;
    if (data.modCourse) replayCameras = ModReplayCameras(*data.modCourse, cameraTro);
    else {
        cameraTro = vol.Read("crsobj/" + trackName + ".tro");
        replayCameras = camera::ReplayCamerasOfTro(cameraTro);
    }
    camera::GameCamera raceCamera;
    const auto followFirst = [&] { if (config.sessionReplay && config.sessionHold > 0) raceCamera.Camera().replayMode = 1, raceCamera.Camera().onboardView = 1; }; // a lap to learn from is seen from behind the car; the camera button changes that
    int selectedView = 0;
    {
        std::vector<camera::CarShape> shapes;
        for (size_t i = 0; i < race.CarCount(); i++) {
            const ResolvedCar* opponent = OpponentMod(data, i);
            const bool externalMesh = (i == 0 && data.modCar && data.mod.externalMesh) || (opponent && opponent->externalMesh); // no .cdo: the default shape
            const std::string id = i == 0 && data.modCar ? data.mod.modelId : opponent ? opponent->modelId : i < data.carIds.size() ? data.carIds[i] : std::string();
            shapes.push_back(externalMesh || id.empty() ? camera::CarShape{} : camera::CarShapeOf(ParseCarModel(vol.Read("carobj/" + id + ".cdo"))));
        }
        camera::GameCamera::Options o;
        o.player = uint8_t(localCar);
        o.seatedStart = (window.StereoAvailable() && !config.oldCamera) || config.duel;
        if (haveOptions) {
            o.cameraPosition = settings->options.cameraPosition;
            o.viewAngle = settings->options.viewAngle;
            o.replayInfo = settings->options.replayInfo;
        }
        selectedView = OverlayRaceView() >= 0 ? OverlayRaceView() : ViewOfCameraPosition(o.cameraPosition);
        if (config.cameraPosition >= 0) selectedView = config.cameraPosition;
        if (selectedView < 0 || selectedView > 4) selectedView = 0;
        o.cameraPosition = ObjectPositionOfView(selectedView, config.oldCamera);
        if (config.viewAngle >= 0) o.viewAngle = uint8_t(config.viewAngle);
        if (o.viewAngle > 2) o.viewAngle = 1;
        o.gameMode = online ? 2 : data.constants.gameMode;
        o.replay = uint8_t(data.constants.flag800A951C != 0 || replaying ? 1 : 0); // the attract race / a replay: the trackside cameras
        raceCamera.Setup(cameraConstants, data.track, replayCameras, std::move(shapes), o);
        raceCamera.SetPosition(ObjectPositionOfView(selectedView, config.oldCamera));
        raceCamera.Start(race), followFirst();
        std::printf("camera: position %u, view angle %u (H %d)%s\n", unsigned(o.cameraPosition), unsigned(o.viewAngle), int(raceCamera.Camera().H),
                    o.replay ? ", trackside replay cameras" : "");
    }
    // The replays' television camera (tv_camera.h). It reads the course when the first replay picture is drawn.
    TvCamera tvCamera;
    const GltfMesh* courseMesh = nullptr;
    if (data.modCourse)
        for (const auto& object : data.modCourse->objects)
            if (object.courseGeometry) courseMesh = object.loaded.get();
    tvCamera.Setup(data.track, courseMesh, replayCameras);
    std::vector<TvCamera::Car> tvCars;
    bool tvCut = false; // since the listener was last placed: no Doppler from a cut
    std::printf("camera: selected view %d (0 cockpit, 1 hood, 2 chase near, 3 chase far, 4 hidden car)\n", selectedView);
    bool cameraPressed = false; // C since the last step: the camera button (logical 0x100, 0x800 in a replay)
    uint32_t replayButtons = 0; // O / I since the last step: the replay controls 0x400 / 0x200 (camera + 0x6C)
    bool replayEndLogged = false;

    // A fresh race on the grid (the standalone Backspace, the flow's Start / retry): 0x800299D8 again (+0x2EC = 0xFF
    // restarts the intro), the smoke pool cleared like 0x8001681C at the race load.
    // The graphics settings (graphics_options.h; presentation only). Display frame rate: every display refresh draws a state
    // between the last two 30 Hz steps (frame_interp.h); the steps themselves are unchanged. Scripted / shot / --fast runs
    // keep the original's frame-locked presentation (their frames must be reproducible), unless --interp-alpha asks for a
    // fixed in-between state.
    bool headlights = OverlayHeadlights() || (config.licenceLap && config.licenceLap->Night());
    bool lightsHeld = false;
    // Ours: three flashes of the high beams (a click of the left stick) and the hazards (down on the D-pad).
    struct Signals {
        enum { kFlash = 8, kFlashes = 3, kBlink = 21 }; // steps, 30 a second
        int from = -1000, pressed = -1000; // pop-up lamps come up first
        bool hazards = false;
        bool Flashing(int step) const { return step >= from && step < from + kFlash * kFlashes && (step - from) % kFlash < 5; }
        bool Raised(int step) const { return step >= pressed && step < from + kFlash * kFlashes; }
        bool Amber(int step) const { return hazards && step % kBlink < 11; }
    } signals;
    uint16_t stickClicks = 0;
    // Ours: a button still down from the pause menu (X on Continue is a gear in the race) does nothing until it is let go.
    // Steering, throttle and brake (logical functions 0..3, the stick curve) work at once.
    constexpr uint32_t kAfterPause = ~(kPadLeft | kPadRight | kPadThrottle | kPadBrake | kPadStickCurve);
    uint32_t pauseHeld = 0;
    bool resumed = false; // in this frame
    shell::GraphicsSettings graphics = CurrentGraphics();
    renderer.SetOptions(RenderOptionsOf(graphics));
    const bool deterministicRun = config.deterministic || !config.shotPath.empty();
    auto warpPacing = [&]() { return window.XrPaced() && (OverlayRefreshRate()==36 || OverlayRefreshRate()==45); };
    bool highRate = (warpPacing() || graphics.frameRate == shell::GraphicsSettings::kFrameRateDisplay) && !deterministicRun && window.Pacing();
    bool interpolating = highRate || config.interpAlpha >= 0;
    std::printf("graphics: %s; presentation %s%s\n", DescribeGraphics(graphics).c_str(),
                highRate ? "at the display rate, interpolated" : "frame-locked to the fields (original)",
                config.interpAlpha >= 0 ? " (fixed in-between state --interp-alpha)" : "");
    RenderSnapshot previous; // the render state before the last step (the interpolation's start)
    RidePose ride;
    auto displayedPose = [&](size_t i) {
        return i == localCar ? ride.Body(race.Pose(i)) : race.Pose(i);
    };
    auto displayedGround = [&](size_t i) {
        return i == localCar ? ride.Ground(race.VisualPose(i)) : race.VisualPose(i);
    };
    FrameLog frameLog(config.frameLog);

    uint8_t ghostToggle = 1; // 0x800AF232 (game mode 6): 1 at the race start 0x8001584C, Select flips it (0x80015B64)
    // The event menu's Test Run (RaceFlow): the race block as 0x80017098 leaves it (1 car, 100 laps, countdown 0, sub-mode 1);
    // "Start Race" puts the event's back (0x8001710C). The race set up by resetRace.
    size_t activeCars = carCount;
    activeOptions = raceOptions;
    const uint8_t eventGameMode = data.constants.gameMode;
    const gt2::sim::TyreWearConstants eventTyreWear = data.constants.wear;
    const int eventTyreWearScale = data.tyreWearScale;
    bool testRun = false;
    std::optional<std::chrono::steady_clock::time_point> resultsStarted;
    // The TRANSMISSION bar's choice for the menus' races (race slot 0 + 0x8F; unset = RaceOptions::manual).
    std::optional<bool> manualChoice;
    if (flow && flow->transmission && panels && (flow->licenceMenu || flow->eventMenu || flow->machineTest)) manualChoice = ByHand(data, 0); // ours: the car decides, no bar asks (semi_auto.h)
    auto selectRace = [&](bool test) {
        testRun = test;
        activeCars = test ? kTestRunSetup.cars : carCount;
        activeOptions = raceOptions;
        if (manualChoice) activeOptions.manual = *manualChoice;
        if (manualChoice && !data.transmissions.empty()) data.transmissions[0] = uint8_t(*manualChoice ? 1 : 0);
        if (test) {
            activeOptions.laps = kTestRunSetup.laps;
            activeOptions.countdown = kTestRunSetup.countdown;
        }
        data.constants.gameMode = test ? kTestRunSetup.gameMode : eventGameMode;
        data.constants.cpuVariation.level = uint8_t(cpuLevel); // chosen on the page before the race
        // A Test Run keeps the game's rules: wear the PC option injected does not apply (an endurance event's own
        // wear does); "Start Race" restores the event's wear like its game mode above.
        data.constants.wear = test ? gt2::sim::WearForTestRun(eventTyreWear, eventTyreWearScale) : eventTyreWear;
        data.tyreWearScale = test ? 0 : eventTyreWearScale;
    };
    gt2::vr::BrakeReverse vrBrakeReverse;
    uint32_t vrControlsHeld = 0;
    const auto keepFuel = [&] {
        if (!std::exchange(fuel.on, false)) return;
        config.fuel->keep(fuel.car.litres);
        std::printf("fuel: %.1f l stay in the tank\n", fuel.car.litres);
    };
    struct FuelKeeper { std::function<void()> keep; ~FuelKeeper() { keep(); } } const fuelKeeper{keepFuel}; // whichever way the race is left
    const auto fuelKm = [&] { return (config.fuelLaps ? config.fuelLaps : raceOptions.laps) * (data.extras.courseLength / 65536.0) / 1000; };
    const auto raceKm = [&] { return raceOptions.laps * (data.extras.courseLength / 65536.0) / 1000; };
    std::vector<chassis::Note> tyreNotes; // at the start of the race
    const auto chassisOf = [](const chassis::Wear& w, const chassis::Kit& kit) {
        return sim::RaceSim::Chassis{uint8_t(chassis::GripLoss(w.front, w.old)), uint8_t(chassis::GripLoss(w.rear, w.old)), uint8_t(std::min(85, chassis::BrakeLoss(w) + kit.odd.brakes)), uint8_t(chassis::Judder(w)), chassis::FadeAt(w, kit), chassis::SymptomsOf(w, kit)};
    };
    const auto startBangers = [&](uint32_t seed) { // every car worn in a way of its own, and now and then a coil or an injector that will not see the finish
        bangers.cars.assign(race.CarCount(), {});
        for (size_t i = 0; i < race.CarCount() && i < data.carIds.size() && i < data.params.size(); i++) {
            const uint32_t dice = (seed ^ uint32_t(i + 1) * 0x9E3779B1u) * 0xC2B2AE35u;
            const auto of = [&](int shift) { return .3 + .4 * ((dice >> shift & 15) / 15.0); };
            auto& b = bangers.cars[i];
            banger::Lot lot;
            dyno::Parts parts;
            wear::Wear raced;
            const bool rival = i != localCar;
            if (rival) {
                const uint32_t id = PackCarId(data.carIds[i]);
                parts.computer = dyno::FuelComputer(id), parts.carburettor = !parts.computer, parts.diesel = dyno::Diesel(id);
                lot.worn = {of(0), of(4), of(8), .6, of(12)}, lot.strain = 1.3;
                (parts.diesel || dice >> 16 & 1 ? raced.injectors : raced.coils) = .7;
                b.base = chassisOf({.5, .6, of(8), of(8), true}, {});
            } else {
                const auto& worn = trouble.own->chassis;
                parts = trouble.own->parts, raced = trouble.raced;
                lot.worn = {raced.engine, worn.more[chassis::kGearbox], std::max(worn.pads, worn.discs), std::max(worn.front, worn.rear), worn.more[chassis::kExhaust]};
                lot.strain = backyard::StrainOf(parts).engine;
                b.base = trouble.chassis[0].second;
            }
            b.car = banger::Car(lot, dice), b.now = b.base;
            if (rival) trouble.chassis.push_back({i, b.base});
            const double dies = banger::IgnitionDies(dice ^ 0x5bd1e995u, rival) * raceOptions.laps * data.extras.courseLength / 65536.0 / 1000;
            trouble.cars.push_back({i, wear::RoadTrouble(raced, parts, dice, wear::Dead(raced) ? -1 : dies)});
        }
        std::ranges::stable_partition(trouble.cars, [&](const Troubles::Of& t) { return t.car == localCar; });
    };
    const auto startTroubles = [&] {
        trouble.own = config.pitCar();
        if (!trouble.own) return;
        static const uint32_t clock = uint32_t(std::chrono::system_clock::now().time_since_epoch().count() / 1000);
        static uint32_t race_ = 0;
        const char *fixed = std::getenv("GT2_FAULT_SEED"), *at = std::getenv("GT2_FAULT_KM"), *odds = std::getenv("GT2_FAULT_RIVALS"); // for tests
        const uint32_t seed = (fixed ? uint32_t(std::atoi(fixed)) : clock) + ++race_ * 0x9E3779B9u;
        trouble.raced = trouble.own->wear;
        if (const char* worn = std::getenv("GT2_FAULT_CHASSIS")) { const double w = std::atof(worn); trouble.own->chassis = {w, w, w, w}; trouble.own->chassis.more.fill(w); }
        if (const char* part = std::getenv("GT2_FAULT_PART")) trouble.own->chassis = {}, trouble.own->chassis.more[size_t(std::clamp(std::atoi(part), 0, chassis::kMore - 1))] = .97, trouble.own->kit.has |= 1u << std::atoi(part);
        tyreNotes = chassis::NotesOf(trouble.own->chassis, trouble.own->kit.diesel);
        if (config.testDrive && !std::getenv("GT2_FAULT_CHASSIS")) tyreNotes.clear();
        else for (const auto& [title, text] : trouble.own->loose) tyreNotes.insert(tyreNotes.begin(), {0, title, text, ""});
        if (tyreNotes.size() > 4) { // a wreck: the rest by name, as many at a time as the board is wide
            std::vector<std::string> rest(1);
            for (size_t i = 3; i < tyreNotes.size(); i++) {
                std::string name = tyreNotes[i].kind >= chassis::kFirstMore ? chassis::MoreName(tyreNotes[i].kind - chassis::kFirstMore, trouble.own->kit.diesel) : tyreNotes[i].title;
                if (!rest.back().empty() && rest.back().size() + name.size() > 40) rest.emplace_back();
                rest.back() += (rest.back().empty() ? "" : ", ") + name;
            }
            tyreNotes.resize(3);
            for (const auto& names : rest) tyreNotes.push_back({0, "Also worn", names, ""});
        }
        trouble.chassis.push_back({localCar, chassisOf(trouble.own->chassis, trouble.own->kit)});
        if (config.bangers) return startBangers(seed);
        for (size_t i = 0; i < race.CarCount() && i < data.carIds.size(); i++) { // one rival in fifteen is on tyres or brakes he should have changed, or something else is worn
            uint32_t dice = (seed ^ uint32_t(i + 1) * 0x27D4EB2Fu) * 0x165667B1u;
            dice ^= dice >> 15;
            if (i == localCar || data.carIds[i].size() != 5 || dice % 100 >= uint32_t(odds ? std::atoi(odds) : 7)) continue;
            const uint8_t bad = uint8_t(dice >> 9 & 7);
            if (const int what = int(dice >> 12 & 7); what > 3) {
                sim::RaceSim::Chassis worn;
                if (what == 4) worn.more.dampers = 60 + 3 * bad;
                else if (what == 5) worn.more.grind = 40, worn.more.drag = 3;
                else if (what == 6) worn.more.pump = 20 + 3 * bad;
                else worn.more.plugs = 8 + bad, worn.more.drag = 4;
                trouble.chassis.push_back({i, worn});
            } else if (dice >> 8 & 1) trouble.chassis.push_back({i, {uint8_t(6 + bad), uint8_t(6 + bad), 0, 0, 0}});
            else trouble.chassis.push_back({i, {0, 0, uint8_t(50 + bad), 0, 70}});
        }
        trouble.cars.push_back({localCar, wear::RoadTrouble(trouble.raced, trouble.own->parts, seed, at ? std::atof(at) : -1)});
        for (size_t i = 0; i < race.CarCount() && i < data.carIds.size(); i++) { // one rival in thirty has a part that will not see many more races
            uint32_t dice = (seed ^ uint32_t(i + 1) * 0x85EBCA6Bu) * 0xC2B2AE35u;
            dice ^= dice >> 15;
            if (i == localCar || i >= data.params.size() || data.carIds[i].size() != 5 || dice % 100 >= uint32_t(odds ? std::atoi(odds) : 3)) continue;
            const uint32_t id = PackCarId(data.carIds[i]);
            dyno::Parts parts;
            parts.computer = dyno::FuelComputer(id), parts.carburettor = !parts.computer, parts.diesel = dyno::Diesel(id);
            const double worn = .75 + dice / 100 % 20 / 100.0, length = std::max(.5, raceOptions.laps * data.extras.courseLength / 65536.0 / 1000);
            parts.turboStage = data.params[i].turboBoostCap10 > 0; // Turbo() is all that counts here
            const uint32_t which = (dice >> 17) % 3; // the coil, an injector or the turbo
            wear::Wear his;
            if (which == 2 && parts.Turbo()) his.turbo = worn;
            else if (which == 1 || parts.diesel) his.injectors = worn;
            else his.coils = worn;
            trouble.cars.push_back({i, wear::RoadTrouble(his, parts, dice, dice >> 8 & 1 ? length * (dice >> 9 & 255) / 255 : -1)}); // half of them die in this race
        }
    };
    const auto refuels = [&] { return bool(config.pitCar) && eventTyreWear.wearLimit != 0 && data.course.grid.count != 0; }; // pit stops as the crew knows them
    auto resetRace = [&] {
        keepFuel();
        fuel = {};
        resultsStarted.reset();
        vrBrakeReverse.Reset(); vrControlsHeld = 0;
        previous.valid = false;
        ride.Reset();
        tvCamera.Reset();
        ghostToggle = 1;
        SetupRace(race, data, activeCars, activeOptions);
        holdAsDriven();
        if (!replaying) physics.assign(1, PhysicsChange{0, simulationMode});
        nextChange = 1;
        AttachNativeRace(race, disc, vol, data, replaying ? playback.at(0).mode : simulationMode);
        nativeRaceUsed = race.HasExternalDynamics();
        data.street = race.StreetPhysics();
        if (config.duel) config.duel->Reset(), race.Shell().State().hold = 100; // the lights begin when the player is ready, no flight around the car
        startInput();
        raceCamera.SetReplay(replaying || data.constants.flag800A951C != 0);
        raceCamera.SetPosition(ObjectPositionOfView(selectedView, config.oldCamera));
        raceCamera.Start(race), followFirst();
        shellLog.Attach(race);
        raceMusic = initRaceMusic(&race.Shell().State());
        smoke.Reset();
        raceLine.Reset(), tyreMarks.Reset(), cloud.Reset(), exhaustSmoke.Reset(), manifold.Reset(), engine.known = false, engine.heat = {}, engine.noted = 0, engine.eased = false;
        debris.Reset();
        exhaustFlame.Reset(), overrunFlame.Reset();
        standingsPrinted = false;
        steps = 0;
        nextSwitch = nextPit = nextCall = nextFault = 0, timeScale = 1, drivenSteps = 0;
        pit = {};
        aidLamps = {}, trims.now = {}, trims.next = 0, trims.shownUntil = trims.pressUntil = 0, signals = {}, trims.fresh = true, trims.restore = !replaying && !(trims.kept == dyno::Trim{});
        startLapDelta();
        trouble = {}, tyreNotes.clear(), bangers = {};
        watch = {}, driven = 0, filmLines.Reset();
        if (raceAudio) raceAudio->SetMisfire(false);
        if (!replaying && !online && config.pitCar && !raceOptions.license && !config.duel && !config.contest && !config.attractShell && localCar < data.carIds.size() && data.carIds[localCar].size() == 5) startTroubles();
        if (!replaying && !online && config.pitCar && data.constants.wear.wearLimit != 0)
            if (const auto car = config.pitCar()) pit.crew.emplace(*car), engine.wear = car->wear, engine.power = pit.crew->Power(), readFaults(car->parts);
        if (config.fuel && !replaying && !online) fuel.measured = true, fuel.car = config.fuel->car(), fuel.metered = localCar < data.carIds.size() && data.carIds[localCar].size() == 5 && dyno::FuelComputer(PackCarId(data.carIds[localCar]));
        if (fuelUse && fuel.measured && !testRun) {
            fuel.on = true;
            fuel.thirst = tank::Thirst(fuel.car, fuelKm(), refuels());
            std::printf("fuel: %.1f of %.0f l, the race takes up to %.1f l%s\n", fuel.car.litres, fuel.car.capacity, tank::Need(fuel.car, fuelKm()) * fuel.thirst, refuels() ? ", pit stops" : "");
        }
        fuel.shown.hard = tank::Need(fuel.car, 100) * fuel.thirst;
        if (raceAudio) raceAudio->SetStalled(-1);
        drive = {}, heatSteps = 0;
        driveToggle = !replaying && config.bspec && driverStarts;
        wheelShiftHint.Reset();
        wheelDrivingAids.Reset(), wheelGearbox.Reset(), wheelGrinds = false, reverseGrinds = 0, gearGuard.Reset(), moneyShift = {};
        pads.assign(race.CarCount(), sim::PadRecord{});
    };

    // The flow's state.
    camera::RaceCamera frozenCam{};
    bool frozen = false;
    struct { // the photo mode of the pause (photo_mode.h)
        bool on = false, shoot = false;
        bool wanted = false; // A was pressed: the picture is taken once its draws are gathered (PhotoShutter)
        int draw = -1, draws = 48; // of the shutter, the one being built and how many; -1 = nothing moves
        int motion = 0;      // of kPhotoMotions
        std::array<float, 8> view{}; // the camera and the motion these draws are for
        size_t car = 0;
        int notice = 0; // fields the last picture's line stays
        std::string title, detail;
        PhotoCamera camera;
        PhotoSaver saver;
    } photo{.saver = PhotoSaver([] { const auto pictures = gt2::os::PicturesDir(); return pictures.empty() ? pictures : pictures / "GT2"; }())};
    LookAround look; // the right stick turns the view round the car (look_around.h)
    std::chrono::steady_clock::time_point lookTime{};
    std::chrono::steady_clock::time_point popupTime{};
    Phase phase = flow ? Phase::kPreRace : Phase::kRacing;
    int pilotSteps = 0; // since the quarter mile's finish
    int menuSelected = 0; // the pre-race menu's selection (startItem below)
    bool racedOnce = false;
    gt2::raceui::PauseMenu pauseMenu; // 0x800A94C0 / 0x800A94C1
    PausePanelView pausePanel; // ours: that menu and the results as pictures
    // Ours: the gauges' page of the pause. It changes the gauges under it at once and keeps them for this car.
    const auto ownId = [&] { return localCar < data.carIds.size() ? data.carIds[localCar] : std::string(); };
    std::array<int, 2> gaugeHeld{};
    enum GaugeRow { kRowKind, kRowBody, kRowSize, kRowBack };
    const auto gaugeRows = [&] {
        std::vector<int> rows;
        const std::string id = ownId();
        const gt2view::HudVisibility& v = OverlayHudVisibility();
        if (v.periodGauges && (HasGaugeKind(id, kGaugesDecade) || HasGaugeKind(id, kGaugesModern) || HasGaugeKind(id, kGaugesOther) || HasGaugeKind(id, kGaugesThird) || HasGaugeKind(id, kGaugesFourth) || HasGaugeKind(id, kGaugesFifth) || HasGaugeKind(id, kGaugesSixth))) rows.push_back(kRowKind);
        if (v.periodGauges && gt2view::period::OfModel(GaugeStyleOf(id, OverlayCarGauges().kind))) rows.push_back(kRowBody);
        rows.push_back(kRowSize), rows.push_back(kRowBack);
        return rows;
    };
    const auto gaugePage = [&] {
        static constexpr const char* kKinds[] = {"Car", "Decade", "2000s", "Car, 2nd set", "Car, 3rd set", "Car, 4th set", "Car, 5th set", "Car, 6th set"};
        static constexpr const char* kBodies[] = {"dials only", "see-through", "full"};
        const auto tr = [](const char* text) { return std::string(gt2::lang::TrAs("hud:", text)); };
        const CarGauges g = OverlayCarGauges();
        pauseMenu.page.clear();
        for (int row : gaugeRows()) pauseMenu.page.push_back(row == kRowKind ? tr("Gauges") + ": " + tr(kKinds[g.kind]) : row == kRowBody ? tr("Body") + ": " + tr(kBodies[g.body]) :
                                                             row == kRowSize ? tr("Size") + ": " + std::to_string(g.size) + "%" : tr("Back"));
    };
    const auto turnGauges = [&](int row, int by) {
        CarGauges g = OverlayCarGauges();
        if (row == kRowKind) {
            static constexpr int kOrder[] = {kGaugesOwn, kGaugesOther, kGaugesThird, kGaugesFourth, kGaugesFifth, kGaugesSixth, kGaugesDecade, kGaugesModern}; // the car's first
            int at = int(std::find(std::begin(kOrder), std::end(kOrder), g.kind) - std::begin(kOrder)) % kGaugeKinds;
            do at = (at + (by < 0 ? kGaugeKinds - 1 : 1)) % kGaugeKinds, g.kind = kOrder[at]; while (!HasGaugeKind(ownId(), g.kind));
        }
        else if (row == kRowBody) g.body = (g.body + by + 3) % 3;
        else if (row == kRowSize) g.size = std::clamp(g.size + 5 * by, 70, 150);
        SetOverlayCarGauges(g);
        std::printf("gauges of %s: kind %d, body %d, size %d\n", ownId().c_str(), g.kind, g.body, g.size);
    };
    std::vector<std::string> resultLines;
    // The race overlay's menus (RaceFlow: licenceMenu / eventMenu with the panels): every row of the original's list.
    const bool overlayMenus = panels && flow && (flow->licenceMenu || flow->eventMenu || flow->machineTest);
    // The last race of this visit (M+0x240 "a replay exists"): its stream (ended), results record and whether it was a Test Run.
    std::vector<uint8_t> lastStream;
    std::vector<PhysicsChange> lastPhysics;
    bool lastNative = false;
    sim::PlayerResults lastResults{};
    bool lastTestRun = false;
    bool menuCar = false;       // M+0x241: the event menu draws the car
    // What follows the replay state (12 -> 13 -> 6): the menu, the licence result then the menu, or the end of the view.
    enum class AfterReplay { kNone, kMenu, kLicenceResult, kLeave };
    AfterReplay afterReplay = AfterReplay::kNone;
    std::optional<RaceViewResult> pendingLicence; // the licence run's result, applied after its replay (0x8004E104)
    // The race overlay's menus as the original's views (gt2view/race_menu_views.h: their objects' open / close animations) in its
    // view manager (screens::SessionViewStack: the menu, the leave views 0x8005B428 / 0x8005B44C / 0x8005AE30 of 20 fields, the
    // slide transitions); SAVE REPLAY borrows the menu for its own transitions (RaceFlow::lentMenu).
    std::unique_ptr<gt2::screens::LicenceMenuView> licenceView;
    std::unique_ptr<gt2::screens::EventMenuView> eventView;
    const auto rivalsChoice = [&] { return eventView && flow->eventCard && !OldRaceMenu() && data.cpuVariationEnabled && carCount > 1; };
    std::unique_ptr<gt2::screens::MachineTestMenuView> machineView; // the machine test's menu (RaceFlow::machineTest)
    gt2::screens::PostRaceView* menuView = nullptr;
    // The licence BONUS (0x8005B4B8) pushed over the licence menu after a licence / its all-gold car was won.
    gt2::screens::LicenceBonusView* licenceBonusView = nullptr;
    gt2::screens::SessionViewStack menuStack;
    std::optional<LicenceCard> licenceShown; // ours: the page of the licence test's menu that is in the texture
    std::optional<EventCard> eventShown; // ours, the same for a career race's menu
    double licenceLight = 0;
    int pendingCode = 0; // the menu's code (M + 0x7C) while its leave view runs
    MenuPadReader menuPad;
    // The licence menu's selector starts on the race's test at every setup (0x8004ED00: block + 0x4B8 = race block + 0xC).
    const int raceTest = flow && flow->licenceMenu ? flow->licenceMenu->test : 0;
    bool lastManual = raceOptions.manual; // the transmission of the last race (its replay and Save Replay)
    auto menuAssets = [&]() -> const gt2::RaceMenuAssets& { return panels->MenuAssets(flow->licenceMenu ? Panels::Screen::kLicence : Panels::Screen::kSettings); };
    // 0x8004ED00 / 0x80057EAC(again): the menu's setup; a first one (again false) also starts the view manager's task anew.
    auto setupMenu = [&](bool again) {
        if (!overlayMenus) return;
        const bool replay = !lastStream.empty(); // M + 0x240
        if (flow->licenceMenu) {
            if (!licenceView) licenceView = std::make_unique<gt2::screens::LicenceMenuView>(menuAssets());
            if (flow->licenceMenuOfTest) flow->licenceMenu = flow->licenceMenuOfTest(raceTest); // 0x8004CCF8 of race block + 0xC
            licenceView->lastTransmission = flow->transmission ? *flow->transmission : 0;
            licenceView->rowEnabled[gt2::screens::kLicenceRecords] = bool(flow->records);
            licenceView->rowEnabled[gt2::screens::kLicenceDemo] = flow->demonstration;
            licenceView->Setup(*flow->licenceMenu, replay, again);
            licenceShown.reset(); // another page may have used the texture since
            menuView = licenceView.get();
        } else if (flow->machineTest) { // 0x800587BC(again)
            if (!machineView) machineView = std::make_unique<gt2::screens::MachineTestMenuView>(menuAssets());
            machineView->lastTransmission = flow->transmission ? *flow->transmission : 0;
            machineView->noTransmission = true;
            machineView->Setup(flow->machineTest, replay, menuCar && flow->menuCarId != 0, again);
            machineView->rowEnabled[gt2::screens::kMtSettings] = flow->settings != nullptr;
            machineView->rowEnabled[gt2::screens::kMtRecords] = bool(flow->recordsView);
            menuView = machineView.get();
        } else {
            if (!eventView) eventView = std::make_unique<gt2::screens::EventMenuView>(menuAssets());
            eventView->lastTransmission = flow->transmission ? *flow->transmission : 0;
            eventView->noTransmission = true;
            eventView->Setup(*flow->eventMenu, replay, menuCar && flow->menuCarId != 0, again);
            eventView->rowEnabled[gt2::screens::kEventSettings] = flow->settings != nullptr;
            eventShown.reset();
            if (flow->eventCard && !OldRaceMenu() && !again) eventView->list.selection = gt2::screens::kEventStartRace; // the disc's opens on Replay, which is dark
            menuView = eventView.get();
        }
        menuStack.Start(std::make_unique<gt2::screens::BorrowedView>(*menuView), false);
    };
    setupMenu(false);
    auto preRaceItems = [&]() { // in the order of the original's menu rows (Settings ... above Start Race)
        std::vector<std::string> items; // (our panel; the race overlay's menus are views)
        if (flow && flow->settings) items.push_back("Machine Settings");
        items.push_back(racedOnce && flow && flow->licence ? "Retry" : "Start");
        if (flow && flow->records) items.push_back("Records"); // the licence menu's row below Start
        items.push_back("Exit");
        return items;
    };
    auto itemIndex = [&](const std::string& name) {
        const std::vector<std::string> items = preRaceItems();
        for (size_t i = 0; i < items.size(); i++)
            if (items[i] == name) return int(i);
        return 0;
    };
    auto startItem = [&] { return itemIndex("Start"); }; // our panel opens on Start
    menuSelected = flow ? startItem() : 0;
    // Litres per km: as measured once a lap is driven, else the estimate; and what is still ahead.
    const auto kmRaced = [&] {
        const sim::CarBody& b = race.CarAt(localCar).body;
        return b.lap < 1 ? 0 : std::max(0.0, (std::max(0, int(b.lap) - 1) * (data.extras.courseLength / 65536.0) + b.courseDistance / 65536.0) / 1000);
    };
    const auto fuelPerKm = [&] {
        const double guess = tank::Need(fuel.car, 1) * fuel.thirst;
        return race.CarAt(localCar).body.lap > 1 ? std::max(guess * .3, fuel.burnt / std::max(.1, kmRaced())) : guess;
    };
    const auto kmToGo = [&] { return std::max(0.0, raceKm() - kmRaced()); };
    const auto stepFuel = [&] { // after the step
        const sim::CarBody& b = race.CarAt(localCar).body;
        fuel.needleWas = fuel.needle;
        if (!fuel.measured || fuel.dry || b.finishFlag != 0 || race.HoldFrames() > 0) return;
        double afr = fuel.car.afr;
        if (engine.tune) afr = dyno::Read(engine.tune->first, dyno::Trimmed(engine.tune->second, engine.tune->first, trims.now), b.engineRpm, dyno::RaceHeat(engine.tune->second)).afr;
        const bool mapped = engine.mapped && engine.tune && !race.HasExternalDynamics();
        if (mapped) afr = readDriven(b, dyno::Trimmed(engine.tune->second, engine.tune->first, trims.now)).afr;
        if (engine.tune && b.throttle > 0x800) afr = std::max(9.0, afr + wear::MixtureOff(engine.wear, engine.tune->first)) / dyno::Thirst(dyno::Trimmed(engine.tune->second, engine.tune->first, trims.now));
        const double litres = tank::Burnt(b, race.UsesExternalDynamics(localCar), afr, fuel.car.diesel, 1 / 30.0, engine.tune ? dyno::Overrun(dyno::WithPops(engine.tune->second, trims.now.pops, trims.now.overrun)) : 0, mapped) * fuel.thirst;
        const double km = uint16_t(b.speedReadout) * .01609344 / 3600 / 30, fade = 1 - 1 / 15.0;
        fuel.tripLitres += litres, fuel.tripKm += km, fuel.nowLitres = fuel.nowLitres * fade + litres, fuel.nowKm = fuel.nowKm * fade + km;
        const double reach = uint16_t(b.speedReadout) > 500 ? std::min(fuel.nowKm / std::max(fuel.nowLitres, 1e-9), 22.0) : 0; // 22: past the end of every scale
        fuel.needle += (reach - fuel.needle) / 6;
        if (steps % 6 == 0) { // five times a second, or nobody could read it
            fuel.shown.now = uint16_t(b.speedReadout) > 500 ? fuel.nowLitres / fuel.nowKm * 100 : -1; // standing still it would be endless
            fuel.shown.average = fuel.tripKm > .2 ? fuel.tripLitres / fuel.tripKm * 100 : -1;
        }
        if (!fuel.on) return;
        fuel.burnt += litres, fuel.car.litres = std::max(0.0, fuel.car.litres - litres);
        const double lap = data.extras.courseLength / 65536.0 / 1000, ahead = kmToGo(), left = fuel.car.litres / fuelPerKm();
        fuel.low = b.lap > 0 && left < ahead && left < lap * 1.5;
        if (!fuel.low) fuel.warned = -1;
        else if (fuel.warned < 0) fuel.warned = steps;
        if (fuel.car.litres > 0) return;
        fuel.dry = true, drive.dry = steps, fuel.shown.now = -1;
        race.CutFuel(localCar);
        if (raceAudio) raceAudio->SetStalled(int(localCar));
        std::printf("fuel: empty at step %d, %.1f km\n", steps, kmRaced());
    };
    const auto stopSeconds = [&](const wear::PitChoice& choice) { return std::max(choice.seconds, tank::PumpSeconds(fuel.order)); };
    // The race just ended (the finish's X wait, or the pause's Exit): its stream is the replay (M+0x240 = 1, 0x80017964).
    const auto orderPit = [&] {
        const wear::PitChoice& choice = pit.choices[size_t(pit.chosen)];
        const auto gain = pit.crew->Gains(choice.parts);
        sim::RaceSim::PitWork work{(stopSeconds(choice) - wear::kTyreSeconds) * 30, int32_t(std::lround(gain.clutch * 4096)), gain.spoolRpm};
        work.limpEnds = gain.limpEnds;
        if (pit.crew->Turbo()) work.boost = int32_t(std::lround(gain.boost * 4096));
        const auto& rpms = race.CarAt(localCar).body.engineTorqueXs; // rev/s << 12
        for (size_t i = 0; i < work.torque.size(); i++) work.torque[i] = int32_t(std::lround(pit.crew->PowerGain(choice.parts, rpms[i] * 60 / 4096.0) * 4096));
        race.SetPitWork(localCar, work);
        drive.pits.push_back({steps, work});
    };
    const auto racedKm = [&] {
        const sim::CarBody& b = race.CarAt(localCar).body;
        return b.lap < 1 ? 0 : std::max(0.0, (std::max(0, int(b.lap) - 1) * double(data.extras.courseLength) + b.courseDistance) / 65536.0 / 1000);
    };
    // Faults on the road.
    const auto notice = [&](std::string title, std::string detail) { trouble.title = std::move(title), trouble.detail = std::move(detail), trouble.until = steps + 180; };
    const auto playFault = [&](const DriveLog::Fault& f) {
        if (f.misfire >= 0) race.Misfire(f.car, f.misfire > 0);
        if (f.misfire >= 0 && f.car == localCar && raceAudio) raceAudio->SetMisfire(trouble.misfire = f.misfire > 0);
        if (f.surge >= 0) race.Surge(f.car, f.surge);
        if (f.work) race.ChangeEngine(f.car, *f.work);
        if (f.pits) race.CallToPits(f.car);
        if (f.chassis) race.SetChassis(f.car, *f.chassis);
        if (f.grind) race.GrindGear(f.car);
        if (f.stops) {
            race.CutFuel(f.car);
            if (raceAudio) raceAudio->SetStalled(int(f.car));
        }
    };
    const auto fault = [&](DriveLog::Fault f) { f.step = steps, drive.faults.push_back(f), playFault(f); };
    const auto ownWear = [&] { // after a change: the dash, the crew, the scanner
        const auto& road = trouble.cars[0].road;
        engine.wear = road.On(engine.wear);
        if (pit.crew) pit.crew->Change(trouble.raced);
        wear::PitCar now = *trouble.own;
        now.wear = trouble.raced, engine.power = wear::PitCrew(now).Power(), readFaults(now.parts);
        if ((trims.setup.has[kTrimScanner] = road.Limp())) trims.item = kTrimScanner;
        drive.road = road.End();
    };
    const auto changeOwn = [&] { // his engine as the fault and the code leave it
        const wear::Wear was = pit.crew ? pit.crew->Raced() : trouble.raced, now = trouble.cars[0].road.On(was);
        const auto gain = wear::PitCrew::Changed(*trouble.own, was, now);
        sim::RaceSim::PitWork work;
        work.limpEnds = gain.limpEnds;
        if (wear::LimpMode(now, trouble.own->parts)) work.limpRevs = wear::LimpRevs(data.params[localCar].revLimitRpm100, trouble.own->parts.diesel) * 100;
        if (trouble.own->parts.Turbo()) work.boost = int32_t(std::lround(gain.boost * 4096));
        const auto& rpms = race.CarAt(localCar).body.engineTorqueXs; // rev/s << 12
        for (size_t i = 0; i < work.torque.size(); i++) {
            const double rpm = rpms[i] * 60 / 4096.0;
            work.torque[i] = int32_t(std::lround(wear::PowerLeft(now, trouble.own->parts, trouble.own->map, rpm) / wear::PowerLeft(was, trouble.own->parts, trouble.own->map, rpm) * 4096));
        }
        fault({.step = 0, .car = localCar, .misfire = 0, .work = work}), trouble.cars[0].cut = false;
        trouble.raced = now, ownWear();
    };
    const auto changeRival = [&](Troubles::Of& t, bool wasDead, bool wasLimp) { // his car is not known so well: a cylinder less, and few revs with a code
        const auto left = [](bool dead, bool limp) { return (dead ? .75 : 1) * (limp ? .7 : 1); };
        sim::RaceSim::PitWork work;
        work.torque.fill(int32_t(std::lround(left(t.road.Dead(), t.road.Limp()) / left(wasDead, wasLimp) * 4096)));
        work.limpEnds = wasLimp && !t.road.Limp();
        if (t.road.Limp()) work.limpRevs = wear::LimpRevs(data.params[t.car].revLimitRpm100, dyno::Diesel(PackCarId(data.carIds[t.car]))) * 100;
        fault({.step = 0, .car = t.car, .misfire = 0, .work = work}), t.cut = false, t.limped = 0;
    };
    const auto putChassis = [&] { for (const auto& [car, worn] : trouble.chassis) if (!(worn == sim::RaceSim::Chassis{})) fault({.step = 0, .car = car, .chassis = worn}); };
    const auto stepFeats = [&] { // after the step, what the achievements count
        namespace feats = career::feats;
        if (replaying || online || !flow || config.attractShell || race.HoldFrames() > 0) return;
        const sim::CarBody& b = race.CarAt(localCar).body;
        const bool own = !race.Driven(localCar);
        if (b.blowOffState < 0 && watch.valve > 0 && own && steps - watch.blown >= 30) feats::Add(feats::kStuTuTu), watch.blown = steps; // a flutter is one
        watch.valve = b.blowOffState;
        if (own && b.finishFlag == 0 && !config.duel && !config.contest && !data.course.dirtCourse && watch.locks.Step(b)) feats::Unlock(feats::kNoAbs);
        if (!config.pitCar || raceOptions.license || config.duel || config.contest) return;
        auto& w = watch.race;
        const bool dead = !trouble.cars.empty() && trouble.cars[0].road.Dead(), limp = !trouble.cars.empty() && trouble.cars[0].road.Limp();
        if (!std::exchange(watch.started, true)) {
            w = {}, w.seen = true, w.cars = int(race.CarCount()), watch.won = -1, watch.wasBad = dead || limp;
            for (size_t i = 0; i < race.CarCount(); i++) if (size_t(race.RaceOrder()[i]) == localCar) w.startPlace = int(i) + 1;
        }
        if (b.finishFlag == 0) {
            w.topKmh = std::max(w.topKmh, uint16_t(b.speedReadout) * .01609344), w.km = kmRaced();
            w.broke |= !watch.wasBad && (dead || limp), w.limp = limp, w.lamp = engine.lamp > 0;
            if (fuel.dry && own && kmToGo() < data.extras.courseLength / 65536.0 / 1000) feats::Unlock(feats::kNoFuel);
        } else {
            int home = 0;
            for (size_t i = 0; i < race.CarCount(); i++) home += race.CarAt(i).body.finishFlag != 0;
            if (watch.won < 0 && home == 1) watch.won = steps;
            else if (watch.won >= 0 && home == 2 && !w.close) w.close = steps - watch.won < 3; // 30 steps a second
            if (home >= 2) watch.won = -2;
        }
    };
    const auto stepLines = [&] { // the moments for a line from a film
        if (!career::lines::on || replaying || online || !flow || flow->mapDemo || testRun || config.attractShell || config.testDrive || raceOptions.license || config.contest || config.licenceLap || race.HoldFrames() > 0) return;
        const sim::CarBody& b = race.CarAt(localCar).body;
        RaceLines::Now n;
        n.car = localCar < data.carIds.size() ? data.carIds[localCar] : std::string();
        n.strip = config.duel != nullptr, n.own = config.duel ? config.duel->Driver() == quarter::Who::kYou : !race.Driven(localCar), n.dirt = race.DirtCourse();
        n.red = config.duel && n.own && config.duel->Red();
        n.kmh = uint16_t(b.speedReadout) * .01609344, n.rpm = b.engineRpm, n.limitRpm = localCar < data.params.size() ? data.params[localCar].revLimitRpm100 * 100. : 0;
        n.throttle = b.throttle / 4096., n.gear = b.gear, n.manual = b.transmissionMode == 1;
        for (const auto& w : b.wheels) n.loose += w.surface >= 2;
        const auto metres = [&](const sim::CarBody& c) { return ((int(c.lap) - 1) * double(data.extras.courseLength) + c.courseDistance) / 65536.0; };
        n.done = metres(b), n.lap = data.extras.courseLength / 65536.0, n.all = raceKm() * 1000, n.cars = int(race.CarCount());
        for (size_t i = 0; i < race.CarCount(); i++) {
            n.home += race.CarAt(i).body.finishFlag != 0;
            if (size_t(race.RaceOrder()[i]) != localCar) continue;
            n.place = int(i) + 1;
            if (i + 1 < race.CarCount()) n.behind = std::max(0.0, n.done - metres(race.CarAt(size_t(race.RaceOrder()[i + 1])).body)) / std::max(5.0, n.kmh / 3.6);
        }
        n.dead = (!trouble.cars.empty() && trouble.cars[0].car == localCar && (trouble.cars[0].road.Dead() || trouble.cars[0].road.Limp())) || (localCar < bangers.cars.size() && bangers.cars[localCar].stopped);
        double dents = 0;
        if (localCar < damage.size()) for (const auto& d : damage[localCar].Dents()) dents += d.depth;
        n.hurt = n.dead || dents > .7 || (trouble.own && trouble.own->chassis.more[chassis::kGearbox] >= .8);
        n.finished = b.finishFlag != 0;
        filmLines.Step(n);
        watch.race.gap = filmLines.Gap();
    };
    // A money shift: before the step the pad asks for it, after the step the gear is in and half the gearbox gone.
    bool shiftForced = false, reverseForced = false;
    const auto guardGears = [&](LogicalPad& asked) {
        shiftForced = reverseForced = false;
        // Licence tests, time trials and the quarter mile are left alone, and so is a car whose gearbox nobody keeps.
        if (online || raceOptions.license || config.duel || config.licenceLap || config.contest || data.constants.gameMode == 3 || data.constants.gameMode == 6) return;
        if (race.HasExternalDynamics() || race.Driven(localCar) || race.HoldFrames() > 0 || localCar >= data.params.size()) return;
        const bool known = trouble.own && trouble.own->kit.Has(chassis::kGearbox);
        const GearGuard::Car car{data.params[localCar].revLimitRpm100 * 100, GearGuard::kMargin, localCar < data.carIds.size() && data.carIds[localCar].size() == 5 && ((SemiAutomatic(PackCarId(data.carIds[localCar])) && !(manual::Automatic(PackCarId(data.carIds[localCar])) && ByHand(data, localCar))) || (localCar < data.configs.size() && lockout::Fitted(data.configs[localCar]))),
                                 known, known && !config.testDrive};
        const auto what = gearGuard.Step(asked, race.CarAt(localCar).body, car);
        using What = GearGuard::What;
        if (what == What::kWarned) moneyShift = {steps + 110, false, false, gearGuard.Saved()}, std::printf("money shift prevented: step %d, %d this race\n", steps, gearGuard.Saved());
        if (what == What::kReverseWarned) moneyShift = {steps + 75, false, true}, reverseGrinds = steps + 14, std::printf("reverse at speed: step %d\n", steps);
        shiftForced = what == What::kForced, reverseForced = what == What::kReverseBroke;
    };
    const auto bangerLog = [&](const char* what, const char* effect, bool bad = true) {
        if (config.bangers) bangers.events.push_back({std::clamp(int(race.CarAt(localCar).body.lap), 1, int(raceOptions.laps)), what, effect, bad});
    };
    const auto breakGearbox = [&] {
        const bool reverse = std::exchange(reverseForced, false), shift = std::exchange(shiftForced, false);
        if (!trouble.own || (!reverse && (!shift || race.CarAt(localCar).body.gear != gearGuard.Gear()))) return;
        double& worn = trouble.own->chassis.more[chassis::kGearbox];
        const double cost = reverse ? chassis::kReverse : chassis::kMoneyShift;
        worn = std::min(1.0, worn + cost), (reverse ? drive.reverses : drive.moneyShifts)++;
        for (auto& [car, now] : trouble.chassis)
            if (car == localCar) now.more = chassis::SymptomsOf(trouble.own->chassis, trouble.own->kit), fault({.step = 0, .car = car, .chassis = now, .grind = true});
        if (config.bangers && localCar < bangers.cars.size()) {
            auto& own = bangers.cars[localCar];
            own.base.more = chassis::SymptomsOf(trouble.own->chassis, trouble.own->kit), own.car.Hurt(banger::kGearbox, cost), bangerLog(reverse ? "Reverse at speed" : "Money shift", reverse ? "Half the gearbox is gone." : "The gearbox is wrecked.");
        }
        trouble.felt |= 1u << chassis::kGearbox, moneyShift = {steps + (reverse ? 105 : 190), true, reverse};
        career::feats::Unlock(reverse ? career::feats::kRacingR : career::feats::kDearShift);
        std::printf("%s: step %d, gearbox %.0f%% used\n", reverse ? "reverse at speed" : "money shift", steps, worn * 100);
    };
    const auto stepBangers = [&] {
        struct Said { const char *title, *text, *what, *effect; };
        static constexpr Said kSaid[banger::kParts][2] = {
            {{"ENGINE RUNS HOT     It is losing power", "Lift before the red line, or it will not see the flag", "Engine runs hot", "It is losing power."},
             {"ENGINE BLOWN     The race is over", "It rolls to a stop", "Engine blown", "It went no further."}},
            {{"GEARBOX WORN     It grinds into gear", "Change gear before the red line, and less often", "Gearbox worn", "It grinds, and the shifts take longer."},
             {"GEARBOX NEARLY GONE     Some gears do not go in", "Change gear as little as you can", "Gearbox nearly gone", "Some gears did not go in."}},
            {{"BRAKES WORN     Longer stops", "Brake sooner and not so hard", "Brakes worn", "Longer stops, and they fade sooner."},
             {"BRAKE PADS GONE     It hardly stops", "Brake much sooner, use the gears", "Brake pads gone", "Iron on iron: it hardly stopped."}},
            {{"TYRES NEARLY BALD     They slide early", "Every slide takes more of them", "Tyres nearly bald", "It slid early."},
             {"TYRES BALD     Hardly any grip", "Take the corners slowly", "Tyres bald", "Hardly any grip was left."}},
            {{"THE EXHAUST IS HANGING     Some power is gone", "That is rust, drive on", "Exhaust hanging", "It blew at the joints."},
             {"THE EXHAUST FELL OFF     Some power is gone", "Well, it is lighter now", "Exhaust fell off", "Louder, lighter, slower."}},
        };
        for (size_t i = 0; i < bangers.cars.size(); i++) {
            auto& b = bangers.cars[i];
            const bool own = i == localCar;
            const auto news = banger::Step(b, race.CarAt(i).body, data.extras.courseLength, raceOptions.laps);
            const int part = news.part;
            if (news.died) {
                fault({.step = 0, .car = i, .misfire = 0, .stops = true});
                std::erase_if(trouble.cars, [&](const Troubles::Of& t) { return t.car == i && !own; });
            }
            if (news.changed) {
                for (auto& [car, kept] : trouble.chassis) if (car == i) kept = b.now;
                fault({.step = 0, .car = i, .chassis = b.now});
            }
            if (part < 0) continue;
            const int stage = b.car.Broken(part) ? 1 : 0;
            std::printf("banger: step %d, car %d, %.0f%% of the race, %s\n", steps, int(i), b.share * 100, kSaid[part][stage].what);
            if (own) {
                if (part == banger::kGearbox) trouble.felt |= 1u << chassis::kGearbox; // it has just been said
                notice(kSaid[part][stage].title, kSaid[part][stage].text), bangerLog(kSaid[part][stage].what, kSaid[part][stage].effect);
            } else if (b.stopped) notice((flow && i < flow->carNames.size() ? flow->carNames[i] : std::string("A rival")) + " stops", "Engine blown");
        }
        if (bangers.cars[localCar].stopped && race.CarAt(localCar).body.finishFlag == 0) {
            bangers.since++, bangers.still = std::abs(race.CarAt(localCar).body.forwardSpeed) < 4096 ? bangers.still + 1 : 0;
            if (!replaying && (bangers.still > 75 || bangers.since > 30 * 20)) bangers.over = true;
        }
    };
    const auto keepBangers = [&] { // into the result, however the race ended
        if (!config.bangers || bangers.cars.empty()) return;
        auto& out = result.bangers.emplace();
        const auto& own = bangers.cars[localCar];
        out.events = bangers.events, out.car = own.car, out.dead = own.stopped, out.km = racedKm();
        out.laps = race.CarAt(localCar).body.finishFlag != 0 ? int(raceOptions.laps) : std::clamp(int(race.CarAt(localCar).body.lap) - 1, 0, int(raceOptions.laps) - 1);
        if (out.laps == int(raceOptions.laps)) out.km = raceKm();
        for (const auto& b : bangers.cars) out.out.push_back(b.stopped);
        result.feats = watch.race, result.drive = drive, result.drivenSteps = drivenSteps, result.repairs = pit.repairs, result.steps = steps;
    };
    const auto stepTroubles = [&] { // after the step
        if (trouble.cars.empty()) return;
        if (std::exchange(trouble.fresh, false)) engine.wear = trouble.raced, ownWear(), putChassis(); // a restarted race: as it left the garage
        if (race.HasExternalDynamics() || race.HoldFrames() > 0) return;
        if (!bangers.cars.empty()) stepBangers();
        // On the test drive of an advert only what is felt, not the part.
        const auto feel = [&](int part, bool now, const char* title, const char* text, const char* symptom) {
            if (now && !(trouble.felt >> part & 1) && steps >= trouble.until) trouble.felt |= 1u << part, config.testDrive ? notice(symptom, feel::kAsk) : notice(title, text);
        };
        const bool dieselCar = trouble.own->kit.diesel;
        feel(chassis::kGearbox, race.Grinds(localCar), "GEARBOX WORN     It grinds into gear", "Every bad shift takes longer. The Workshop rebuilds it", "IT GRINDS     Changing gear takes longer");
        if (const bool missed = race.MissedGear(localCar); missed != std::exchange(trouble.missed, missed) && missed)
            trouble.felt |= 1u << chassis::kGearbox, notice("NO GEAR     It did not go in", config.testDrive ? feel::kAsk : race.CarAt(localCar).body.transmissionMode == 1 ? "Shift again. The Workshop rebuilds the gearbox" : "The gearbox tries again. The Workshop rebuilds it");
        // The engine makes more than the clutch holds: it runs ahead of the wheels and hangs in the revs, often short of the limiter.
        trouble.slipping = race.CarAt(localCar).body.ecuFlags & sim::kClutchSlips ? trouble.slipping + 1 : 0;
        feel(chassis::kMore, trouble.slipping >= 15, "CLUTCH SLIPS     Too much torque for it", wear::ClutchHold(trouble.raced) < .9 ? "It is worn. The Workshop changes it" : "The revs hang. Fit a stronger one in the tune shop", "CLUTCH SLIPS     The revs rise, the speed does not");
        if (const auto& kit = trouble.own->kit; kit.odd.shake > 0 && chassis::SymptomsOf(trouble.own->chassis, kit).shake <= kit.odd.shake) // not the driveshaft
            feel(chassis::kShaft, race.Shakes(localCar), "VIBRATION     A backyard job", "Something is loose. Put it right in Backyard Mods", "VIBRATION     It shakes above 120 km/h");
        else feel(chassis::kShaft, race.Shakes(localCar), "VIBRATION     Worn driveshaft", "It shakes above 120 km/h. The Workshop mends it", "VIBRATION     It shakes above 120 km/h");
        feel(chassis::kPump, race.Starves(localCar), "CHECK ENGINE     Weak fuel pump", "It runs out of fuel at high revs. Shift earlier", "NO POWER AT HIGH REVS     It gasps for fuel");
        feel(chassis::kPlugs, !dieselCar && race.CutsOut(localCar), "CHECK ENGINE     Misfire, worn spark plugs", "The Workshop fits new ones, they are cheap", "CHECK ENGINE     It misfires");
        { // the other parts, the heat of the engine
            const sim::CarBody& b = race.CarAt(localCar).body;
            feel::Now now{std::abs(b.forwardSpeed) / 4096.0, b.throttle / 4096.0, b.brake / 4096.0, double(b.engineRpm) / std::max<int>(1, b.revLimitRpm)};
            for (size_t i = 0; i < 4; i++) {
                const auto& wheel = b.wheels[i];
                now.slip[i] = wheel.slipRatio / 4096.0, now.load[i] = wheel.load;
                const double aside = std::abs(wheel.slipAngle) * 90. / 0x400;
                now.skids[i] = wheel.load > 0 && std::min(aside, std::abs(180 - aside)) > 6;
            }
            now.hotCoolant = engine.heat.coolant > EngineHeat::kHotCoolant, now.hotManifold = engine.heat.manifold > EngineHeat::kHotManifold;
            now.longKnock = engine.heat.knocking > EngineHeat::kLongKnock, now.longPush = engine.heat.pushed >= EngineHeat::kPushWarning;
            now.lowOil = trouble.raced.engine > wear::kLowOilPressure, now.boost = trouble.own->parts.Turbo();
            const bool board = steps < trouble.until || steps < std::max(trims.shownUntil, trims.pressUntil) || manifold.Shown() || pit.open || steps < (engine.faults.empty() ? 0 : 300) + 150 * int(tyreNotes.size());
            chassis::Wear worn = trouble.own->chassis;
            if (drive.freshTyresKm >= 0) worn.front = worn.rear = 0, worn.old = false; // the crew has changed them
            if (b.finishFlag == 0 && b.raceState == 0 && !fuel.dry && !(config.bangers && bangers.cars[localCar].stopped))
                if (const auto said = trouble.road.Step(now, worn, trouble.own->kit, board, config.testDrive)) notice(said->title, said->text), std::printf("felt: step %d, %s\n", steps, said->title);
        }
        for (auto& [car, worn] : trouble.chassis) { // new tyres in the pits
            if ((!worn.front && !worn.rear) || !race.InPitBox(car) || !refuels()) continue;
            worn.front = worn.rear = 0, fault({.step = 0, .car = car, .chassis = worn});
        }
        if (refuels() && race.InPitBox(localCar)) drive.freshTyresKm = racedKm();
        if (const int fade = race.BrakeFade(localCar); fade >= 12 && !std::exchange(trouble.faded, true)) bangerLog("Brakes fading", "Longer stops until they cool down."), notice("BRAKES FADING     The pads are too hot", trouble.own->chassis.pads >= chassis::kThinPads ? "Worn pads fade early. Brake sooner, let them cool" : "Brake sooner and let them cool");
        else if (!fade) trouble.faded = false;
        for (auto& t : trouble.cars) {
            const sim::CarBody& b = race.CarAt(t.car).body;
            const bool own = t.car == localCar, lane = b.raceState == 2 || b.raceState == 3;
            if (b.finishFlag != 0 || (own && (fuel.dry || (config.bangers && bangers.cars[localCar].stopped)))) { if (std::exchange(t.cut, false)) fault({0, t.car, 0}); continue; }
            const bool dead = t.road.Dead(), limp = t.road.Limp();
            if (lane) {
                if (std::exchange(t.cut, false)) fault({0, t.car, 0});
                if (!own && race.InPitBox(t.car) && !std::exchange(t.boxed, true)) t.road.Mended({}), changeRival(t, dead, limp);
                continue;
            }
            static constexpr const char* kGone[] = {"Engine trouble", "Ignition coil", "Injector", "Boost deviation"};
            static constexpr const char* kPart[] = {"part", "coil", "injector", "turbo"};
            t.boxed = false, t.limped = limp ? t.limped + 1 : 0;
            const double km = b.lap < 1 ? 0 : std::max(0.0, ((int(b.lap) - 1) * double(data.extras.courseLength) + b.courseDistance) / 65536.0 / 1000); // the grid is behind the line
            const auto now = t.road.Step(km, b.throttle > 0x400);
            if (now.cut != t.cut) t.cut = now.cut, fault({0, t.car, int(now.cut)});
            const bool scans = own ? std::exchange(trouble.scan, false) || (race.Driven(localCar) && t.limped > 360) : t.limped > 360; // a driver at work has his scanner out after twelve seconds
            const bool cleared = !now.changed && scans && t.road.Clear();
            if (const int surge = t.road.Surge(); surge != t.surge) t.surge = surge, fault({.step = 0, .car = t.car, .surge = surge});
            if (own) trims.setup.clearing = false;
            if (now.changed || cleared) {
                std::printf("fault: step %d, car %d, %.1f km, %s%s\n", steps, int(t.car), km, (std::string(kPart[t.road.Culprit()]) + (t.road.Dead() ? " dead" : " worn")).c_str(), t.road.Limp() ? ", limp mode" : cleared ? ", code cleared" : "");
                own ? changeOwn() : changeRival(t, dead, limp);
            }
            if (own) {
                const std::string wayOut = race.Driven(localCar) ? "Your driver has the scanner out" : "{D-pad} or the pause menu clears the code";
                const wear::RoadEnd end = t.road.End();
                const dyno::Parts& parts = trouble.own->parts;
                const bool dieselCar = parts.diesel;
                const std::string part = now.what == wear::RoadTrouble::kCoil ? "ignition coil" : now.what == wear::RoadTrouble::kTurbo ? "turbo" : parts.carburettor ? "carburettor jets" : "injector";
                if (now.changed && t.road.Dead() && !dead) {
                    const bool coil = now.what == wear::RoadTrouble::kCoil;
                    const std::string what = coil ? "Ignition coil dead" : parts.carburettor ? "Carburettor jets blocked" : end.drops ? "Injector cuts out" : dieselCar ? "Injector leaks, runs rich" : "Injector clogged, runs lean";
                    bangerLog(coil ? "Ignition coil dead" : parts.carburettor ? "Carburettor jets blocked" : "Injector dead", t.road.Limp() ? "Limp mode: less power, fewer revs." : "One cylinder less.");
                    const std::string how = coil || end.drops ? "One cylinder less. " : dieselCar ? "Too much fuel, hot exhaust. " : "Lean mixture, hot exhaust. ";
                    config.testDrive ? notice(coil || end.drops ? "CHECK ENGINE     It misfires" : "CHECK ENGINE     Down on power", t.road.Limp() ? "Limp mode. " + wayOut : feel::kAsk) : notice("CHECK ENGINE     " + what, t.road.Limp() ? "Limp mode. " + wayOut : how + "The Workshop mends it");
                } else if (now.changed && t.road.Limp()) {
                    if (config.testDrive) notice(dead ? "LIMP MODE IS BACK" : now.what == wear::RoadTrouble::kTurbo ? "CHECK ENGINE     The boost comes and goes" : "CHECK ENGINE     It misfires", "Limp mode. " + wayOut);
                    else notice(dead ? "LIMP MODE IS BACK     Dead " + part : now.what == wear::RoadTrouble::kTurbo ? "CHECK ENGINE     Boost deviation, worn turbo" : "CHECK ENGINE     Misfire, worn " + part, "Limp mode. " + wayOut);
                } else if (cleared) {
                    const auto culprit = t.road.Culprit();
                    trims.shownUntil = steps, notice("CODE CLEARED     Full power again", end.coil ? "The ignition coil is dead, the limp mode will be back" : end.injectors ? "The injector is finished, the limp mode will be back"
                        : culprit == wear::RoadTrouble::kTurbo ? "The turbo is worn, the next fall of the boost brings it back" : t.road.Misfires() ? "A worn part is left, the next bad misfire brings it back" : "The parts are good, it stays off");
                } else if (now.began && !dead && !(t.told >> now.what & 1)) {
                    t.told |= 1u << now.what;
                    bangerLog(now.what == wear::RoadTrouble::kTurbo ? "Boost drops" : now.what == wear::RoadTrouble::kCoil ? "Ignition coil misfires" : parts.carburettor ? "Carburettor jets dirty" : "Injector misfires",
                              now.what == wear::RoadTrouble::kTurbo ? "The turbo could not hold it." : "It stutters under full throttle.");
                    if (config.testDrive) notice(now.what == wear::RoadTrouble::kTurbo ? "BOOST DROPS     It comes and goes" : "MISFIRE     It stutters", feel::kAsk);
                    else notice(now.what == wear::RoadTrouble::kTurbo ? "BOOST DROPS     Worn turbo" : "MISFIRE     Worn " + part, now.what == wear::RoadTrouble::kTurbo ? "It cannot hold its boost. The Workshop rebuilds it" : "It will get worse. The Workshop fits a new one");
                }
            } else if (now.changed && !std::exchange(t.told, 1u) && size_t(t.car) < data.carIds.size()) {
                notice((flow && t.car < flow->carNames.size() ? flow->carNames[t.car] : std::string("A rival")) + " slows down", kGone[t.road.Culprit()] + std::string(t.road.Dead() ? "" : ", limp mode"));
                if (t.road.Dead() && refuels()) fault({.step = 0, .car = t.car, .pits = true});
            }
        }
    };
    const auto applyTables = [&] {
        if (!engine.own || !engine.tune) return;
        if (engine.own->sets) engine.mapped = dyno::Trimmed(engine.tune->second, engine.tune->first, trims.now).mode == dyno::kAdvanced; // the others have no tables
        if (online || race.HasExternalDynamics()) return;
        if (!engine.mapped) { race.SetPartThrottle(localCar, nullptr); return; }
        const auto& [parts, map] = *engine.tune;
        const dyno::Map running = dyno::Trimmed(map, parts, trims.now);
        race.SetPartThrottle(localCar, std::make_shared<const sim::PartThrottle>(dyno::PartThrottleOf(parts, ownTables(running.mode), running)));
    };
    // Another map or antilag at the wheel: the engine, the gauges and the wear go by the map with it.
    const auto applyTrim = [&](const dyno::Trim& trim) {
        if (online || race.HasExternalDynamics()) return;
        sim::EngineTrim work;
        work.torque.fill(0x1000);
        if (engine.tune) {
            const auto& [parts, map] = *engine.tune;
            const auto& rpms = race.CarAt(localCar).body.engineTorqueXs; // rev/s << 12
            for (size_t i = 0; i < work.torque.size(); i++) work.torque[i] = int32_t(std::lround(dyno::TrimPower(parts, map, trim, rpms[i] * 60 / 4096.0) * 4096));
            dyno::Map own = map;
            dyno::Clamp(own, parts);
            const int before = std::max(1, dyno::PeakBoost10(own)), after = std::max(1, dyno::PeakBoost10(dyno::Trimmed(own, parts, trim)));
            work.boost = after * 0x1000 / before, work.spoolRpm = (after - before) * 100;
        }
        if (engine.capped) for (int32_t& t : work.torque) t = std::min(t, 0x1000);
        work.antilag = trim.antilag, work.pops = trim.pops, work.absOff = trim.off & dyno::kAbsOff, work.espOff = trim.off & dyno::kEspOff;
        if (trim.tcs >= 0) work.tcsFalloff10 = trim.tcs == 0 || trims.setup.tcsGains.empty() ? 0 : trims.setup.tcsGains[std::min(size_t(trim.tcs), trims.setup.tcsGains.size()) - 1];
        race.TrimEngine(localCar, work);
        trims.now = trim;
        applyTables();
    };
    const auto noteTrim = [&] {
        drive.trims.push_back({steps, racedKm(), trims.now});
        if (pit.crew) pit.crew->Trim(trims.now, racedKm());
    };
    const auto turnTrim = [&](int choose, int by) { // by the player: another setting, or this one a step up or down
        const auto& has = trims.setup.has;
        const bool open = steps < trims.shownUntil;
        const auto next = [&](int way) { do trims.item = (trims.item + way + kTrimItems) % kTrimItems; while (!has[size_t(trims.item)]); };
        if (!has[size_t(trims.item)]) next(1);
        if (choose && open) next(choose); // the first press only shows them
        trims.shownUntil = steps + 105;
        if (trims.item == kTrimScanner) { if (by) trouble.scan = trims.setup.clearing = true; return; }
        if (by && trims.item == kTrimColour) { SetOverlayGaugeColour((OverlayGaugeColour() + by + kGaugeColours) % kGaugeColours); return; }
        if (by && trims.item == kTrimLights) { headlights = by > 0, SetOverlayHeadlights(headlights); return; }
        const dyno::Trim trim = TurnedTrim(trims.now, trims.setup, engine.tune ? &*engine.tune : nullptr, trims.item, by);
        if (trim == trims.now) return;
        applyTrim(trim);
        trims.kept.tcs = trim.tcs, trims.kept.pops = trim.pops, trims.kept.overrun = trim.overrun, trims.kept.valve = trim.valve, trims.kept.off = trim.off;
        AidsOff()[data.carIds[localCar]] = trim.off;
        noteTrim();
        engine.eased = false;
        std::printf("engine trim: step %d, map %d, boost %+d, ignition %+d, fuel %+d, antilag %d, tcs %d, pops %d (%d degrees), valve %d, aids off %d\n", steps, trim.mode, trim.boost, trim.ignition, trim.fuel, trim.antilag, trim.tcs, trim.pops, trim.overrun, trim.valve, trim.off);
    };
    // The panel of the pause has two more that are not turned at the wheel: which gauges, and how large.
    const auto gaugesAllowed = [&] { return hud && !replaying && OverlayHudVisibility().gauges && !OverlayHudVisibility().classicGauges; };
    const auto fitPanel = [&] {
        const bool gauges = gaugesAllowed();
        const std::vector<int> rows = gaugeRows();
        trims.setup.gaugeSet = gauges && std::ranges::count(rows, int(kRowKind)) ? OverlayCarGauges().kind : -1;
        trims.setup.gaugeSize = gauges ? OverlayCarGauges().size : 0;
        trims.setup.line = config.contest || config.duel ? -1 : racingLine;
        trims.setup.musicVolume = musicPlayer ? (musicVolume + 15) / kMusicSteps : -1;
        const auto song = musicPlayer ? musicPlayer->Playing() : audio::MusicPlayer::Song{};
        trims.setup.song = song.game ? "GT" + std::to_string(song.game) + "  " + std::to_string(song.number) + "/" + std::to_string(song.count) : std::string();
        trims.panel = NextOnPanel(trims.setup, trims.panel >= kTrimItems ? trims.panel : OnPanel(trims.setup, trims.item) ? trims.item : int(kTrimMap), 0); // from the first key when the last one is not there
    };
    const auto turnPanel = [&](int choose, int by) {
        trims.panel = NextOnPanel(trims.setup, trims.panel, choose);
        if (trims.panel < kTrimItems) trims.item = trims.panel, turnTrim(0, by);
        else if (trims.panel == kPanelLine) {
            if (const int to = std::clamp(racingLine + by, 0, 2); to != racingLine) SetOverlayRacingLine(to), std::printf("racing line: %d\n", to);
        } else if (trims.panel == kPanelSong) {
            if (by && musicPlayer && musicPlayer->Skip(by)) std::printf("radio: %s song\n", by > 0 ? "next" : "previous");
        } else if (trims.panel == kPanelVolume) {
            const int to = std::clamp(((musicVolume + 15) / 16 + by) * 16, 0, 255); // the steps of the OPTIONS page
            if (by && musicPlayer && to != musicVolume) {
                musicPlayer->SetVolume(musicVolume = uint8_t(to));
                if (config.keepMusicVolume) config.keepMusicVolume(musicVolume);
                std::printf("radio: volume %d\n", to);
            }
        }
        else if (by) turnGauges(trims.panel == kPanelGauges ? kRowKind : kRowSize, by), trims.gaugesTurned = true;
    };
    // In the pause too: the same settings, large, under the menu. Left or right hands the pad over to them.
    const auto pauseTrims = [&] {
        return (trims.setup.Count() > 1 || gaugesAllowed() || musicPlayer) && !replaying && !online && !race.HasExternalDynamics() && !race.Driven(localCar) && race.CarAt(localCar).body.finishFlag == 0 && !config.duel;
    };
    const auto stepPit = [&] { // after the step
        const sim::CarBody& b = race.CarAt(localCar).body;
        const bool lane = b.finishFlag == 0 && (b.raceState == 2 || b.raceState == 3), box = lane && race.InPitBox(localCar);
        const double lap = data.extras.courseLength / 65536.0 / 1000;
        const auto raced = [&] { return std::max(0, int(b.lap) - 1) * lap + b.courseDistance / 65536.0 / 1000; };
        if (!lane && b.raceState == 0 && b.lap > 0 && int(b.lap) != pit.judgedLap && race.Driven(localCar)) {
            pit.judgedLap = int(b.lap);
            // He turns in at the end of this lap: the tank has to last for it and the next one.
            const bool thirsty = fuel.on && fuel.car.litres < fuelPerKm() * std::min(kmToGo() * 1.03, lap * 2.2);
            if ((thirsty || pit.crew->WorthStop(raced(), std::max(0.0, raceOptions.laps * lap - raced()))) && race.CallToPits(localCar)) {
                drive.calls.push_back(steps);
                std::printf("b-spec: step %d, lap %d, in for %s\n", steps, int(b.lap), thirsty ? "fuel" : "a repair");
            }
        }
        if (lane && !pit.open) {
            pit.km = raced();
            pit.choices = pit.crew->Choices(pit.km), pit.open = true, pit.working = false;
            pit.chosen = pit.crew->Advised(pit.km, std::max(0.0, raceOptions.laps * lap - pit.km));
            fuel.order = fuel.on ? std::clamp(kmToGo() * fuelPerKm() * 1.1 + 2 - fuel.car.litres, 0.0, fuel.car.capacity - fuel.car.litres) : 0; // to the end, if the tank holds it
            orderPit();
        } else if (!lane) {
            pit.open = false;
        }
        if (box && !pit.working) {
            const wear::PitChoice& choice = pit.choices[size_t(pit.chosen)];
            pit.working = true;
            if (fuel.on && fuel.order > 0) {
                fuel.car.litres = std::min(fuel.car.capacity, fuel.car.litres + fuel.order);
                config.fuel->pay(fuel.order);
                watch.race.fuelled = true;
                std::printf("pit stop: %.1f l of fuel, now %.1f l\n", fuel.order, fuel.car.litres);
            }
            pit.boxFrames = b.penaltyFrames;
            pit.powerBefore = pit.crew->Power();
            const bool coils = !trouble.cars.empty();
            if (coils && !(choice.parts >> 4 & 1)) pit.crew->Change(trouble.cars[0].road.On(pit.crew->Raced())); // it wore on, but it is not dead before it dies
            if (choice.parts) pit.crew->Repair(choice.parts, pit.km), pit.repairs.push_back({pit.km, choice.parts}), engine.wear = pit.crew->At(pit.km), engine.power = pit.crew->Power(), readFaults(pit.crew->Fitted());
            if (coils && choice.parts) trouble.cars[0].road.Mended(pit.crew->Raced()), trouble.raced = pit.crew->Raced(), ownWear();
            std::printf("pit stop: step %d, %.1f km, %s, %d s, $%d\n", steps, pit.km, choice.name.c_str(), stopSeconds(choice), choice.cost);
        }
    };
    auto keepRace = [&] {
        ReplayStream recorded = replayDriver.stream;
        recorded.End(false); // 0x800167D0: the last run flushed
        writeReplay();
        lastStream = recorded.Bytes();
        lastPhysics = physics;
        lastNative = nativeRaceUsed;
        lastDrive = drive;
        keepLog();
        lastResults = race.Shell().State().results[0];
        lastTestRun = testRun;
        lastManual = activeOptions.manual;
    };
    auto playLast = [&](AfterReplay after) { // state 11 -> 12: the last race again from its stream
        selectRace(lastTestRun);
        activeOptions.manual = lastManual; // race slot 0 + 0x8F of that race
        if (!data.transmissions.empty() && manualChoice) data.transmissions[0] = uint8_t(lastManual ? 1 : 0);
        replayStream = lastStream;
        playback = lastPhysics;
        playbackDrive = lastDrive;
        replaying = true;
        replayEndLogged = false;
        afterReplay = after;
        resetRace();
        phase = Phase::kRacing;
        std::printf("replay: %d frames\n", ReplayStream::FromBytes(lastStream).Frames());
    };
    // 0x80017A28 -> the menu again (0x80057EAC / the licence menu's setup): the replay rows by M+0x240, the car by M+0x241
    auto backToPreRaceMenu = [&] {
        phase = Phase::kPreRace;
        menuSelected = startItem();
        menuCar = flow->eventMenu.has_value() || flow->machineTest != 0;
        setupMenu(false);
        if (flow->licenceBonus && flow->licenceMenu && licenceView) { // 0x8004E104 -> the BONUS view 0x8005B4B8 over the menu
            auto v = std::make_unique<gt2::screens::LicenceBonusView>(menuAssets());
            gt2::screens::LicenceBonusInput in;
            in.licence = flow->licenceBonus->licence;
            in.licenceWon = flow->licenceBonus->licenceWon;
            in.carWon = flow->licenceBonus->carWon;
            v->Setup(in);
            const uint32_t modelCar = v->modelCar;
            licenceBonusView = v.get();
            menuStack.Push(std::move(v));
            std::printf("licence %d: BONUS (%s%s), car %08X\n", in.licence, in.licenceWon ? "licence acquired" : "",
                        in.carWon ? (in.licenceWon ? ", new car acquired" : "new car acquired") : "", modelCar);
            flow->licenceBonus.reset();
        }
        std::printf("race f%d: back to the %s menu\n", window.Field(), flow->licenceMenu ? "licence" : flow->machineTest ? "machine test" : "event");
    };
    // State 12 ended (the stream ran out: 0x800A8D68, or the replay pause's Exit) -> 13 -> 6; true = the view ends.
    auto endReplay = [&]() -> bool {
        replaying = false;
        const AfterReplay after = afterReplay;
        afterReplay = AfterReplay::kNone;
        if (after == AfterReplay::kNone) { // our P key: back to the result panel
            phase = Phase::kResult;
            return false;
        }
        if (after == AfterReplay::kLeave) { // an event race: the post-race views follow (0x8001728C, the caller)
            result.exit = RaceExit::kFinished;
            return true;
        }
        if (after == AfterReplay::kLicenceResult && pendingLicence) { // 0x8001736C -> view 0x8005B404: 0x8004E104 (record, NEW RECORD)
            // The machine test's views run here and start their own CD track (0x800481C8(8)): fade the replay's out first.
            if (flow->machineTest && musicPlayer) musicPlayer->Stop();
            resultLines = flow->finished ? flow->finished(*pendingLicence) : std::vector<std::string>{};
            pendingLicence.reset();
        }
        backToPreRaceMenu();
        return false;
    };
    uint32_t enterPressedForShell = 0; // X for the shell's results wait (0x8002A700), latched until the next step
    uint32_t onlineShiftHeld = 0;
    bool onlineMenu = false, confirmDisconnect = false;
    int onlineMenuSelected = 0;
    std::vector<std::pair<uint8_t,std::string>> onlineKickTargets;
    bool emoteWheel=false,emoteHeldPrevious=false;int emoteSelected=0;
    struct ClearEmoteContext { GameWindow& w;~ClearEmoteContext(){w.SetOnlineEmotes(false);} } clearEmoteContext{window};
    Phase loggedPhase = Phase(-1);
    bool finishLogged = false;
    bool postRaceLeaves = false; // The caller owns the next post-race screen.
    Phase autoPhase = phase;
    int phaseFrames = 0;

    using Clock = std::chrono::steady_clock;
    const double stepSeconds = data.constants.step.frameTime / 65536.0; // 1/30 s
    auto lastTime = Clock::now();
    auto nextPresent = lastTime; // the display frame rate's next present (cap cadence)
    // The display frame rate's time base: the steps run on the even fields of the window's paced 60 Hz clock, so the last
    // step's state belongs to its field's scheduled time (`stepAnchor`) and the next step comes exactly one step later; a
    // frame presented at time t shows alpha = (t - stepAnchor) / step (never beyond 1 before the next step exists).
    auto stepAnchor = lastTime;
    // Ours: who drives this race, asked before every start. False = back.
    const auto fuelled = [&] { // the tank is asked about when it may not last; a full one never is
        if (!fuelUse || !config.fuel || online || replaying || config.autoAdvance) return true;
        const tank::Car car = config.fuel->car();
        FuelQuestion q{config.fuel->name, car.litres, car.capacity, tank::Need(car, fuelKm()) * tank::Thirst(car, fuelKm(), refuels()), config.fuelLaps ? config.fuelLaps : raceOptions.laps, tank::Price(car.capacity - car.litres), refuels(), config.fuelLaps != 0};
        if (car.litres >= q.need || car.litres > car.capacity * .97) return true;
        const std::optional<bool> fill = AskFuel(window, q);
        lastTime = nextPresent = stepAnchor = Clock::now();
        window.ResetPacing();
        if (fill.value_or(false)) config.fuel->pay(car.capacity - car.litres), config.fuel->keep(car.capacity);
        return fill.has_value();
    };
    auto chooseDriver = [&](bool test = false) {
        driverStarts = driftShow = false;
        if (!test && !fuelled()) return false;
        if (config.bspec && !online && std::getenv("GT2_TEST_DRIFT")) return driverStarts = driftShow = true; // a test of the drift show
        if (!config.bspec || online || race.HasExternalDynamics() || config.autoAdvance) return true;
        const std::optional<RaceDriver> choice = AskDriver(window, vol, config.bspec->about, race.CarAt(localCar).body.driveType == kFrontDriven);
        lastTime = nextPresent = stepAnchor = Clock::now();
        window.ResetPacing();
        driverStarts = choice.value_or(RaceDriver::kYou) != RaceDriver::kYou, driftShow = choice == RaceDriver::kDrift;
        if (driftShow && race.CarAt(localCar).body.driveType > kFrontDriven) gt2::career::lines::Comment(FourWheelWords());
        return choice.has_value();
    };
    double buildEstimate = 0.003; // seconds one in-between frame takes to build (tracked; the present is predicted with it)
    bool presentModeLogged = false;
    std::string windowTitle; // the last SetWindowText
    double accumulator = 0;
    LoadingMark("the course");
    window.ResetPacing();
    std::vector<DrawItem> shownItems; // the last presented frame (the exit fade of the title's replays, config.exitFade)
    size_t shownScene = 0;
    bool exitFade = false;

    // VR (docs/research/vr_port_plan.md): the race scene as a stereo projection layer. The draw list is built
    // ONCE per compositor frame, in the reference space "world - refEye" (DrawItem::space says what each item is),
    // and the renderer applies each eye's view-projection. The CPU work - the scenery LOD and render list, the smoke
    // billboards, the car's reflection axes, the backdrop - runs once from the rig's mid eye. HUD and panels remain
    // flat; the cockpit mirror samples one rear-view pass on a depth-tested surface shared by both eyes.
    const bool vrStereo = window.StereoAvailable() && !config.oldCamera;
    const bool photoAllowed = !vrStereo && !config.oldCamera && hud;
    gt2::vr::View rigView;
    bool stereoActive = false;
    // The original camera of a frame as the rig needs it: its world frame and its clip matrix at the eye's aspect.
    std::array<sim::WheelVisual, 4> fittedWheels{};
    auto wheelState = [&](size_t i) {
        return i == localCar && ride.Active() ? fittedWheels : race.Wheels(i);
    };
    auto rawWheelModels = [&](size_t i,int slot,double alpha,const std::array<sim::WheelVisual,4>& now) {
        const bool interp=alpha>=0 && previous.valid && previous.poses.size()==race.CarCount();
        const float at=float(std::clamp(alpha,0.0,1.0));
            std::array<std::array<float, 16>, 4> out{};
            const sim::CarBody& body = race.CarAt(i).body;
            const bool blend = interp && i < previous.wheels.size() && !PoseJump(previous.poses[i], race.Pose(i));
            for (size_t w = 0; w < 4; w++) {
                sim::WheelVisual v = now[w];
                if (blend) {
                    const sim::WheelVisual& p = previous.wheels[i][w];
                    v.steerAngle = int16_t(LerpInt(p.steerAngle, now[w].steerAngle, at));
                    v.verticalOffset = int16_t(LerpInt(p.verticalOffset, now[w].verticalOffset, at));
                    const int32_t turn = int32_t(int16_t(uint16_t((now[w].rotation - p.rotation) << 4))) >> 4; // wrapped to -2048..2047
                    v.rotation = uint16_t(int32_t(p.rotation) + LerpInt(0, turn, at));
                }
                const int16_t halfTrack = body.halfTrack[w >> 1];
                const float centre[3] = {float((w & 1) ? halfTrack : -halfTrack) / 4096.0f, float(v.verticalOffset) / 4096.0f,
                                         i < smokeWheelZ.size() ? float(smokeWheelZ[i][w]) / 4096.0f : assets.SlotWheelCentres(slot)[w][2]};
                WheelModelMatrix(int(w), centre, v.steerAngle, body.camber[w >> 1], v.rotation, out[w].data());


            }
            return out;
        };
    auto wheelTurning = [&](size_t i, size_t w) { // rad/s, as the step turns it (ground.cpp)
        const sim::CarBody& body = race.CarAt(i).body;
        return float(double(body.wheels[w].rimSpeed) / 4096 * double(body.inverseWheelRadius[w >> 1]) / 4096);
    };
    // How far car `i` is from its place in the draw of the photo's shutter that is being built, and with -1 the course:
    // the camera keeps up with the photographed car, so that one stands still and the rest runs past.
    auto photoWay = [&](int i, float seconds) {
        std::array<float, 3> way{};
        const auto add = [&](size_t car, float by) {
            const auto& v = race.CarAt(car).body.velocity; // 1/4096 m/s: x, y, height
            way[0] += float(v[0]) / 4096 * by, way[1] += float(v[2]) / 4096 * by, way[2] -= float(v[1]) / 4096 * by;
        };
        if (i != int(photo.car)) { if (i >= 0) add(size_t(i), seconds); add(photo.car, -seconds); }
        return way;
    };
    auto carRenderPose = [&](size_t i,int slot,double alpha,float* model) {
        const bool interp=alpha>=0 && previous.valid && previous.poses.size()==race.CarCount();
        const float at=float(std::clamp(alpha,0.0,1.0));
        const auto pose = displayedPose(i);
        if (interp && !PoseJump(previous.poses[i], pose)) InterpolatedModelMatrix(previous.poses[i], pose, at, model);
        else ModelMatrix(pose, model);
        auto wheels=rawWheelModels(i,slot,alpha,wheelState(i));
        if (i != localCar || !ride.Active())
            FitRaceCarRoadContact(assets,slot,race.Course(),uint16_t(race.CarAt(i).body.chunkIndex),model,wheels,&race.CarAt(i).body);
        if (photo.on && photo.draw >= 0) // after the fit: the car itself must stand still
            for (size_t w = 0; w < 4; ++w) PhotoShutter::Apply(wheels[w], PhotoShutter::Sweep(wheelTurning(i, w), kPhotoMotions[photo.motion].wheels) * PhotoShutter::At(photo.draw, photo.draws));
        return wheels;
    };
    // The hood (camera position 3, PC extension) is car-attached like the driver camera; its eye is placed on the
    // fitted shell (PlaceHoodEye) so it rides the body the renderer draws. Gated like CockpitShown: the intro's
    // fly-around (hold >= 60) and the replays' cameras are not car-attached.
    bool previousFlyover=false;
    auto cameraHold = [&]() { return (vrStereo || config.duel) && race.HoldFrames()<120 ? 0u : race.HoldFrames(); };
    auto shownView = [&] { return ShownRaceView(selectedView, assets.HasNativeGt4Interior(carSlot)); };
    auto hoodRides = [&](const camera::RaceCamera& c) {
        return c.position == 3 && c.target == uint8_t(localCar) && !c.hideTarget && !c.external &&
            !replaying && data.constants.flag800A951C == 0 && cameraHold() < 60;
    };
    auto rigCameraAt = [&](double alpha) {
        gt2::vr::Camera rc;
        const bool interp = alpha >= 0 && previous.valid && previous.poses.size() == race.CarCount();
        const float at = float(std::clamp(alpha, 0.0, 1.0));
        const camera::RaceCamera& cam = ride.View(raceCamera.Camera());
        const bool cameraInterp = interp && !(vrStereo && previousFlyover!=(cameraHold()>=120)) && !CameraCut(previous.camera, cam);
        camera::CameraProjection p = cameraInterp ? InterpolatedProjection(previous.camera, cam, at) : camera::ProjectionOf(cam);
        const auto& fit = assets.SlotCockpitFit(carSlot);
        const bool inCockpit = fit.valid && CockpitShown(cam, shownView() == 0, replaying || data.constants.flag800A951C != 0, config.oldCamera, cameraHold(), uint8_t(localCar));
        if (inCockpit) {
            float model[16];
            carRenderPose(localCar,carSlot,alpha,model);
            PlaceCockpitEye(p, model, fit, OverlayCockpitSettings(data.modCar ? data.mod.modelId : carId, assets.UsesGt4(carSlot)));
        } else if (hoodRides(cam)) {
            float model[16];
            carRenderPose(localCar,carSlot,alpha,model);
            PlaceHoodEye(p, model);
        }
        for (int k = 0; k < 3; k++) {
            rc.eye[k] = p.eye[k];
            rc.right[k] = p.right[k];
            rc.up[k] = p.up[k];
            rc.forward[k] = p.forward[k];
        }
        if (!replaying && !inCockpit && cameraHold() != 0) {
            const auto pose = race.Pose(size_t(cam.target));
            gt2::vr::LowerIntroCamera(rc,float(double(pose.worldPosition[1])/65536.0),OverlayIntroLowering());
        }
        ClipMatrixOf(p, window.StereoAspect(), inCockpit ? 0.03f : 0.1f, rc.clip);
        return rc;
    };
    // The 3D scene is not drawn at all while the race overlay's own menus are up (buildFrame clears the list).
    auto sceneShown = [&] { return !(phase == Phase::kPreRace && overlayMenus); };
    auto beginStereo = [&](double alpha) {
        stereoActive = false;
        if (!vrStereo || !sceneShown()) return false;
        stereoActive = window.BeginStereoScene(rigCameraAt(alpha), rigView);
#ifdef __ANDROID__
        if(stereoActive) {
            const auto& cam=raceCamera.Camera();
            renderer.warpFrame.camera=replaying ? 7+cam.target*32+cam.replayMode*10+cam.onboardView : cameraHold()>=120 ? 6 : cam.lookBack ? 5 : shownView();
        }
#endif
        return stereoActive;
    };
    SetRacePhysicsContext([&] {
        const char* player=race.UsesExternalDynamics(localCar)?"GT4":"GT2";
        if (simulationMode == sim::SimulationMode::Street) return std::string("Physics: Danger to Manifold");
        if (simulationMode == sim::SimulationMode::Gt2) return std::string("Physics: GT2");
        const char* tag = simulationMode == sim::SimulationMode::Gt2 ? "" : " (experimental)";
        const bool fallback = race.HostDriverFallback();
        const char* label = !fallback ? "Physics & AI: " : "Physics: ";
        return std::string(label) + sim::SimulationModeLabel(simulationMode) + tag +
            (fallback ? " / AI: GT2" : "") + " / player: " + player;
    }, [&](int direction) -> std::string {
        if(online || replaying || config.ghostReplay)
            return "Physics switching is available in offline driving only.";
        if(config.bangers)return "The Banger Cup keeps the physics it started with.";
        if(config.contest)return "The drift contest always uses the Danger to Manifold physics.";
        if(config.licenceLap && config.licenceLap->Street())return "The drift lap always uses the Danger to Manifold physics.";
        auto next=sim::StepSimulationMode(simulationMode, direction);
        if(next==sim::SimulationMode::Street && !streetAllowed)
            return "Licence tests, time trials and the quarter mile always use the GT2 physics.";
        try {
            AttachNativeRace(race,disc,vol,data,next,true);
            physics.push_back({steps, next});
            simulationMode=next;
            gt2::pc::streetPhysics = next==sim::SimulationMode::Street;
            nativeRaceUsed = true;
            previous.valid=false;
            ride.Reset();
            std::printf("physics: live switch to %s; player %s\n",sim::SimulationModeLabel(next),race.UsesExternalDynamics(localCar)?"GT4":"GT2");
            if(next==sim::SimulationMode::Street)
                return "Saved. One physics for grip and drift, for your car only. Turn TCS and ASM off to slide.";
            if(next==sim::SimulationMode::Hybrid && !race.UsesExternalDynamics(localCar))
                return "Player remains GT2 in Hybrid: select GT4 mode or use an active GT4 car replacement.";
            return "Applied to this race. Position and speed retained.";
        } catch(const std::exception& e) {
            return std::string("Physics unchanged: ")+e.what();
        }
    });
    struct ClearRacePhysics { ~ClearRacePhysics(){SetRacePhysicsContext({},{});} } clearRacePhysics;
    SetOverlayCockpitCar(data.modCar ? data.mod.modelId : carId, vol.IsImportedGt4Car(data.modCar ? data.mod.modelId : carId));
    struct ClearCockpitCar { ~ClearCockpitCar(){SetOverlayCockpitCar({});} } clearCockpitCar;
    for (int frame = 1;; frame++) {
        input::InputCallTimer frameTimer("race frame (input/simulation/render/present)", 250);
        const int fieldBeforeOverlay = window.Field();
        const uint64_t clockBeforePump = window.ClockRevision();
        const bool seatedCountdown=assets.SlotCockpitFit(carSlot).valid &&
            CockpitShown(raceCamera.Camera(),shownView() == 0,
                         replaying || data.constants.flag800A951C!=0,config.oldCamera,cameraHold(),uint8_t(localCar));
        window.SetOnlineEmotes(online && online->Active());
        window.SetDrivingActive(phase == Phase::kRacing && !replaying && (!online || online->Active()) && (race.HoldFrames()==0 || seatedCountdown));
        if (!window.BeginFrame()) {
            result.exit = RaceExit::kClosed;
            break;
        }
        if (online) {
            const auto before = online->Status().nextTick;
            const unsigned restores = online->Restores();
            online->Poll();
            if (online->Status().phase == net::RoomPhase::Failed || online->Status().phase == net::RoomPhase::Closed) { result.exit = RaceExit::kQuit; break; }
            if (!online->Active()) window.Input().StopFeedback();
            if (online->Status().nextTick != before) {
                previous.valid = false;
                ride.Reset();
                raceCamera.Update(race, {});
            }
            // A restored (or freshly joined) authority starts pristine: the cleared lists are pushed once
            // by damagePushed at the end of the frame. Events confirmed after the restore still land below.
            if (visualDamageEnabled && online->Restores() != restores)
                for (auto& list : damage) list.Clear();
            int smokePuffs = 0; // presentation budget: a pile-up must not drain the tyre smoke's pool
            for (const auto& event : online->TakeEvents()) {
                if (event.kind == net::EventKind::Sound && uint32_t(event.a) == 0x800189C4u) {
                    if (raceAudio) raceAudio->StartLight(event.b);
                    if (event.b) { raceMusic.request = raceMusic.raceTrack; raceMusic.loop = 1; }
                    continue;
                }
                if (!visualDamageEnabled || size_t(event.car) >= damage.size()) continue;
                if (event.kind == net::EventKind::Impact) {
                    if (event.e <= 0) continue; // quantized below the dent threshold: no visible effect
                    // Packed by RaceSession::Step: millimetres and thousandths; the normal is int8 x 127.
                    gt2::Dent dent;
                    dent.point = {event.a * 0.001f, event.b * 0.001f, event.c * 0.001f};
                    std::array<float, 3> normal{
                        int8_t(uint8_t(uint32_t(event.d) >> 16)) / 127.0f,
                        int8_t(uint8_t(uint32_t(event.d) >> 8)) / 127.0f,
                        int8_t(uint8_t(event.d)) / 127.0f};
                    const float length = std::sqrt(normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);
                    if (length > 0) for (float& component : normal) component /= length;
                    dent.normal = normal;
                    dent.depth = event.e * 0.001f * gt2::VisualDamage::kDentDepthCap;
                    damage[size_t(event.car)].Add(dent);
                    if (visualDamageEnabled && smokePuffs < 6 && event.e >= int32_t(gt2::kImpactSmokeStrength * 1000.0f)) {
                        const float point[3] = {event.a * 0.001f, event.b * 0.001f, event.c * 0.001f};
                        const SmokePool::CarInput pose = SmokePose(race, size_t(event.car));
                        if (particles) smoke.SpawnAt(pose, point, kTyreSmokeKind, gt2::ImpactSmokeIntensity(event.e * 0.001f));
                        float world[3];
                        SmokePool::WorldPoint(pose, point, world);
                        if (particles) cloud.Impact({world[0], world[1], world[2]}, event.e * 0.001f);
                        debris.Spawn(world, event.e * 0.001f);
                        smokePuffs++;
                    }
                } else if (event.kind == net::EventKind::Repair) {
                    damage[size_t(event.car)].Clear();
                }
            }
        }
        if (window.Field() != fieldBeforeOverlay || window.ClockRevision() != clockBeforePump) {
            lastTime = nextPresent = stepAnchor = Clock::now(); accumulator = 0;
        }
        if (!(graphics == CurrentGraphics())) {
            graphics = CurrentGraphics(); renderer.SetOptions(RenderOptionsOf(graphics));
            highRate = (warpPacing() || graphics.frameRate == shell::GraphicsSettings::kFrameRateDisplay) && !deterministicRun && window.Pacing();
            interpolating = highRate || config.interpAlpha >= 0;
        }
        { // 0x8007FC30 for port 1: the field's controller into the pad object, the motors of this poll
            const input::Ps1PadFrame& f = replaying ? window.Pad() : window.RacePad();
            const auto xrAct = window.SeparateVrInput() ? input::ActuatorsOf(padObject.data(),2) : input::Actuators{};
            const input::Actuators act = input::PollPad(padObject.data(), f, padTables, padBlock.data() + input::pad_block::kCalibration,
                                                        window.PadHasMotors() ? 2 : 0);
            window.SetPadActuators(phase == Phase::kRacing && (!online || online->Active()) ? (window.SeparateVrInput() ? xrAct : act) : input::Actuators{});
            if (f.type != padTypeLogged) {
                padTypeLogged = f.type;
                if (f.type != input::kTypeNone)
                    std::printf("pad: %s, type %u (key table %d%s)\n", window.Input().Port1Name().c_str(), unsigned(f.type), input::TableOfType(f.type),
                                config.triggerPedals && f.pressure ? ", triggers as pedals" : "");
            }
        }
        if (!config.recordAudio.empty() && config.recordSeconds > 0 && steps * stepSeconds >= config.recordSeconds) {
            result.exit = RaceExit::kRecorded;
            break;
        }
        // --auto-race (dev aid for automated runs of the menus' races): Enter on the panels after 20 frames (Start,
        // then Exit once raced; Continue / Next race), X for the shell's results wait once the player finished.
        phaseFrames = phase == autoPhase ? phaseFrames + 1 : 0;
        autoPhase = phase;
        const bool autoEnter = flow && config.autoAdvance && phaseFrames > 0 && phaseFrames % 20 == 0 &&
                               (phase != Phase::kRacing || race.CarAt(localCar).body.finishFlag != 0);
        if (autoEnter && phase == Phase::kPreRace && !overlayMenus) menuSelected = racedOnce ? int(preRaceItems().size()) - 1 : itemIndex("Start");
        const auto& kb = OverlayKeyboardBindings();
        bool enter = window.Pressed(keys::kReturn) || autoEnter;
        const bool emoteHeld=window.PhysicalPadHeld(input::ps1::kL3)||window.KeyHeld('G');
        if(online && online->Active() && !onlineMenu) {
            if(emoteHeld && !emoteHeldPrevious) {
                if(emoteWheel) {
                    if(emoteSelected>0)online->SendEmote(uint8_t(emoteSelected));
                    emoteWheel=false;
                } else {emoteWheel=true;emoteSelected=0;}
            }
            if(emoteWheel && (enter || window.PadPressed(input::ps1::kCross))) {
                if(emoteSelected>0)online->SendEmote(uint8_t(emoteSelected));
                emoteWheel=false;enter=false;
            }
            if(emoteWheel) {
                const auto& raw=window.Pad();
                const int axis=2; // PS1 pad layout: LX, LY.
                const float x=float(raw.analog[axis])-128.f,y=float(raw.analog[axis+1])-128.f;
                if(x*x+y*y>1600.f) {
                    float angle=std::atan2(x,-y);if(angle<0)angle+=6.2831853f;
                    emoteSelected=int(std::floor(angle/.8975979f+.5f))%7;
                }
                for(int choice=1;choice<=6;++choice)if(window.KeyHeld('0'+choice))emoteSelected=choice;
            }
        } else emoteWheel=false;
        emoteHeldPrevious=emoteHeld;
        if (online) {
            onlineKickTargets=online->KickTargets();
            const bool back = window.PausePressed() || window.Pressed(keys::kEscape) ||
                (onlineMenu && (window.Pressed(keys::kBack) || window.Pressed(keys::kSpace)));
            if (back) { emoteWheel=false;onlineMenu = !onlineMenu; confirmDisconnect = false; onlineMenuSelected = 0; enter = false; }
            if (onlineMenu) {
                const int menuCount=confirmDisconnect?2:3+int(onlineKickTargets.size());
                onlineMenuSelected=std::clamp(onlineMenuSelected,0,menuCount-1);
                if(window.Pressed(keys::kUp))onlineMenuSelected=(onlineMenuSelected+menuCount-1)%menuCount;
                if(window.Pressed(keys::kDown))onlineMenuSelected=(onlineMenuSelected+1)%menuCount;
                if (enter) {
                    if (!onlineMenuSelected) { onlineMenu = false; confirmDisconnect = false; }
                    else if (!confirmDisconnect && onlineMenuSelected==1) {result.exit=RaceExit::kNetworkNext;break;}
                    else if (!confirmDisconnect && onlineMenuSelected>=3) {online->Kick(onlineKickTargets[size_t(onlineMenuSelected-3)].first);onlineMenuSelected=0;}
                    else if (!confirmDisconnect) { confirmDisconnect = true; onlineMenuSelected = 0; }
                    else { result.exit = RaceExit::kQuit; break; }
                }
                enter = false;
            }
        }
        // ---- panels' input
        bool leave = false;
        // The race of the licence menu's Start when the selector named another test (the caller built it): no menu (0x8004E320).
        // The map's Demo item: the event's full race starts at once.
        if (phase == Phase::kPreRace && flow && flow->startAtOnce && !racedOnce && steps == 0 && frame == 1) {
            chooseDriver();
            if (overlayMenus || flow->mapDemo) selectRace(false); // a map Demo is a full race, not the event menu's Test Run
            if (flow->raceStarted) flow->raceStarted();
            resetRace();
            phase = Phase::kRacing;
            std::printf("race: start (%s, %s)\n", flow->title.c_str(),
                        flow->mapDemo ? "the map's Demo race" : overlayMenus ? "from the licence menu's selector" : "without a pre-race menu");
        }
        if (phase == Phase::kPreRace && overlayMenus) { // the view manager's update (0x800474F4) with the pad block
            gt2::MenuListPad pad = menuPad.Read(window);
            if (autoEnter) { // the dev aid: Start (Start Race) first, Exit once raced; the bars' choices as they stand ("Exit?": Yes)
                pad.pressed |= gt2::menu_list_pad::kCross;
                if (licenceView && licenceView->dialog == 0)
                    gt2::screens::MenuListSelect(licenceView->list, racedOnce ? gt2::screens::kLicenceExit : gt2::screens::kLicenceStart);
                if (eventView && eventView->dialog == 0) gt2::screens::MenuListSelect(eventView->list, racedOnce ? 5 : gt2::screens::kEventStartRace);
                if (eventView && eventView->dialog == 1) eventView->exitBar.cursor = 0;
                if (machineView && machineView->dialog == 0) gt2::screens::MenuListSelect(machineView->list, racedOnce ? gt2::screens::kMtExit : gt2::screens::kMtStart);
            }
            if (rivalsChoice() && eventView->dialog == 0 && dynamic_cast<gt2::screens::BorrowedView*>(menuStack.Top())) {
                using namespace gt2::menu_list_pad;
                const int by = int((pad.pressed & kRight) != 0) - int((pad.pressed & kLeft) != 0);
                if (by) SetCpuLevel(std::clamp(cpuLevel + by, 0, 2)), pad.pressed &= ~(kLeft | kRight);
            }
            const int r = menuStack.Update(&pad);
            if (menuStack.Top()) panels->Sounds(menuStack.Top()->sounds);
            if (licenceView && licenceView->testChanged && flow->licenceMenuOfTest) { // 0x8004CCF8: the selector's test
                licenceView->info = flow->licenceMenuOfTest(licenceView->info.test);
                flow->licenceMenu = licenceView->info;
            }
            const bool menuOnTop = dynamic_cast<gt2::screens::BorrowedView*>(menuStack.Top()) != nullptr;
            if (r == 2 && machineView && !menuOnTop) { // the machine test's RECORD view left (0x8005918C returns 2): back to the menu, its setup(1)
                machineView->Setup(flow->machineTest, !lastStream.empty(), menuCar && flow->menuCarId != 0, true);
                menuStack.Pop();
            }
            if (r == 1 && licenceBonusView) { // the licence BONUS left (0x8004E978): Save -> the card manager, then the menu
                if (licenceBonusView->SaveChosen() && flow->saveGame) flow->saveGame();
                menuStack.Pop();
                licenceBonusView = nullptr;
                menuSelected = startItem();
            } else if (r == 1 && menuOnTop) {
                const int code = licenceView ? licenceView->Action() : machineView ? machineView->Action() : eventView->Action();
                if (code == -2 && !lastNative) { // SAVE REPLAY (view 0x8005B51C) with this race's replay; it slides the menu out and back in
                    const size_t cars = lastTestRun ? size_t(1) : carCount;
                    RaceOptions o = raceOptions;
                    o.manual = lastManual; // race slot 0 + 0x8F of that race
                    if (lastTestRun) {
                        o.laps = 100;
                        o.countdown = false;
                    }
                    const uint8_t mode = data.constants.gameMode;
                    data.constants.gameMode = lastTestRun ? uint8_t(1) : eventGameMode; // race block + 0xA of that race
                    ReplayFile file = BuildReplayFile(vol, data, cars, o, ReplayStream::FromBytes(lastStream));
                    file.drive = PackDriveRecord(lastDrive);
                    data.constants.gameMode = mode;
                    flow->lentMenu = menuView;
                    flow->resetupMenu = [&] {
                        if (licenceView) licenceView->Setup(flow->licenceMenuOfTest ? flow->licenceMenuOfTest(raceTest) : *flow->licenceMenu, !lastStream.empty(), true);
                        else if (machineView) machineView->Setup(flow->machineTest, !lastStream.empty(), menuCar && flow->menuCarId != 0, true);
                        else eventView->Setup(*flow->eventMenu, !lastStream.empty(), menuCar && flow->menuCarId != 0, true);
                    };
                    flow->saveReplay(file, lastResults);
                    flow->lentMenu = nullptr;
                    flow->resetupMenu = nullptr;
                    menuStack.Start(std::make_unique<gt2::screens::BorrowedView>(*menuView), false); // the menu goes on (its setup(1) ran)
                } else if (code == -4 && machineView && flow->recordsView) { // the machine test's RECORD (0x8005D3B4) pushed (0x800483A4)
                    menuStack.Push(flow->recordsView());
                } else if (code == -4 && flow->records) { // RECORD (view 0x8005B4DC), then the menu's setup(1)
                    flow->records();
                    setupMenu(true);
                } else if (code == -3 && flow->settings) { // Settings ... (0x801C90F4 = 1; view 0x8005D1C0), then the menu's setup(1)
                    flow->settings->Open();
                    phase = Phase::kSettings;
                } else { // the leave view (20 fields), then the code
                    pendingCode = code;
                    const uint32_t leaveView = eventView || machineView ? 0x8005AE30u : code == -5 ? 0x8005B44Cu : 0x8005B428u; // 0x80049D28 / 0x8004E464 / 0x8004E320
                    menuStack.Push(std::make_unique<gt2::screens::WaitView>(menuAssets(), leaveView, 20));
                }
            } else if (r == 1 && !menuOnTop) { // the leave view ran out: the code (M + 0x7C) of the loop
                const int code = pendingCode;
                if (code == -5) { // 0x8004E494: the selector's test's demonstration (the caller plays it)
                    result.exit = RaceExit::kDemonstration;
                    result.licenceTest = licenceView ? licenceView->info.test : raceTest;
                    leave = true;
                } else if (code == 0) {
                    playLast(AfterReplay::kMenu); // state 11
                } else if (code == 2) {
                    result.exit = RaceExit::kExited;
                    leave = true;
                } else if (licenceView && licenceView->info.test != raceTest) { // 0x8004E320 -> 0x8004C7A0: the selector's test is another race
                    result.exit = RaceExit::kChangeTest;
                    result.licenceTest = licenceView->info.test;
                    leave = true;
                } else if (!chooseDriver(eventView && code == 1)) {
                    backToPreRaceMenu();
                } else { // licence 1 Start; event 1 Test Run (0x80017098) / 4 Start Race (0x8001710C)
                    if (flow->raceStarted) flow->raceStarted(); // 0x80017500: sub-modes 1 / 10, one race session each
                    selectRace(eventView && code == 1);
                    resetRace();
                    phase = Phase::kRacing;
                    std::printf("race: start (%s%s)\n", flow->title.c_str(), eventView && code == 1 ? ", Test Run" : "");
                    finishLogged = false;
                }
            }
        } else if (phase == Phase::kPreRace) { // our panel (a flow without the race overlay's menus)
            const std::vector<std::string> items = preRaceItems();
            if (window.Pressed(keys::kUp)) menuSelected = (menuSelected + int(items.size()) - 1) % int(items.size());
            if (window.Pressed(keys::kDown)) menuSelected = (menuSelected + 1) % int(items.size());
            if (window.Pressed(keys::kEscape) || window.Pressed(keys::kBack)) menuSelected = int(items.size()) - 1;
            if (enter) {
                const std::string& item = items[size_t(menuSelected)];
                if (item == "Records") {
                    flow->records(); // the RECORD view, back to this menu
                } else if ((item == "Start" || item == "Retry") && !chooseDriver()) {
                    result.exit = RaceExit::kExited;
                    leave = true;
                } else if (item == "Start" || item == "Retry") {
                    if (flow && flow->raceStarted) flow->raceStarted(); // 0x80017500 (our panel instead of the event menu)
                    resetRace();
                    phase = Phase::kRacing;
                    std::printf("race: start (%s)\n", flow ? flow->title.c_str() : "");
                    finishLogged = false;
                } else if (item == "Machine Settings") {
                    flow->settings->Open();
                    phase = Phase::kSettings;
                } else {
                    result.exit = RaceExit::kExited;
                    leave = true;
                }
            }
        } else if (phase == Phase::kSettings) {
            const bool open = flow->settings->Update(window);
            if (panels) panels->Sounds(flow->settings->sounds); // 0x800574C0's effects of the page
            if (!open) {
                if (flow->settings->Changed() && flow->settingsChanged) {
                    flow->settingsChanged(); // slot 0's record rebuilt from the committed configuration
                    mixture = {}, readEngine();
                    resetRace();
                }
                phase = Phase::kPreRace;
                setupMenu(true); // back from the settings view: the menu's setup(1) (0x80057EAC)
            }
        } else if (phase == Phase::kPaused && photo.on) {
            PhotoCamera::Move move = PhotoCamera::Read(window.RacePad());
            const auto held = [&](int key) { return window.KeyHeld(key) ? 1.f : 0.f; };
            move.turn += held(keys::kRight) - held(keys::kLeft), move.tilt += held(keys::kUp) - held(keys::kDown);
            move.side += held('D') - held('A'), move.lift += held('W') - held('S'), move.zoom += held(keys::kPageUp) - held(keys::kPageDown);
            if (!photo.wanted) { // it holds still for the picture
                photo.camera.Update(move, 1.f / 60);
                const int by = int(window.PadPressed(input::ps1::kRight) || window.KeyPressed(keys::kEnd)) - int(window.PadPressed(input::ps1::kLeft) || window.KeyPressed(keys::kHome));
                if (const int to = std::clamp(photo.motion + by, 0, kPhotoMotionCount - 1); to != photo.motion) photo.motion = to, photo.notice = 0, RememberPhotoMotion(to);
            }
            if (photo.notice > 0) photo.notice--;
            if (std::string name, error; photo.saver.Done(name, error)) {
                photo.title = error.empty() ? "Saved in Pictures, folder GT2" : "The picture was not saved", photo.detail = error.empty() ? name : error, photo.notice = 180;
                std::printf("photo: %s\n", error.empty() ? name.c_str() : error.c_str());
            }
            photo.wanted |= !photo.saver.Busy() && (window.PadPressed(input::ps1::kCross) || window.KeyPressed(keys::kReturn) || window.KeyPressed(keys::kSpace));
            photo.shoot = photo.wanted && (photo.draw < 0 || renderer.AccumulatedScenes() >= photo.draws);
            if (photo.shoot) photo.wanted = false;
            if (window.PausePressed() || LeavePressed(window)) photo.on = photo.shoot = photo.wanted = false, pauseMenu.Open(), pauseMenu.selection = 1;
        } else if (phase == Phase::kPaused) {
            pauseMenu.photo = photoAllowed, pauseMenu.menu = window.NativeMenuEnabled(), pauseMenu.gauges = gaugesAllowed();
            // 0x80029D6C: up / down move (the selection flashes again), X / Enter chooses; Esc = Continue (ours).
            // Ours: left / right takes the pad to the car's settings, there it works as at the wheel; X or Circle goes back to the menu.
            bool turning = trims.paused = trims.paused && pauseTrims(), onward = trims.direct && !trims.paused;
            if (!pauseMenu.page.empty()) { // the gauges' page has the pad
                const std::vector<int> rows = gaugeRows();
                const int row = rows[std::min(size_t(pauseMenu.selection), rows.size() - 1)];
                const auto pressed = [&](size_t i, uint16_t button, int arrow) { // again while held
                    gaugeHeld[i] = window.KeyHeld(arrow) || (window.Pad().buttons & button) ? gaugeHeld[i] + 1 : 0;
                    return int(gaugeHeld[i] == 1 || (row == kRowSize && gaugeHeld[i] > 20 && gaugeHeld[i] % 5 == 0));
                };
                const int by = pressed(0, input::ps1::kRight, keys::kRight) - pressed(1, input::ps1::kLeft, keys::kLeft);
                const bool back = window.PausePressed() || LeavePressed(window) || enter; // X: done, only left and right change a value
                if (back) {
                    KeepCarGauges();
                    pauseMenu.page.clear(), pauseMenu.Open(), pauseMenu.selection = int8_t(pauseMenu.RowOf(gt2::raceui::PauseMenu::kGauges));
                } else {
                    pauseMenu.Update(window.Pressed(keys::kUp), window.Pressed(keys::kDown), false);
                    if (by) {
                        turnGauges(row, by), gaugePage();
                        const std::vector<int> now = gaugeRows(); // the row stays chosen when one above it comes or goes
                        pauseMenu.selection = int8_t(std::find(now.begin(), now.end(), row) - now.begin());
                    }
                }
                turning = true;
            } else if (pauseTrims() && !window.PausePressed()) {
                const auto pressed = [&](size_t i, uint16_t button, int key, int arrow) { // again while held
                    const bool down = window.KeyHeld(key) || window.KeyHeld(arrow) || (window.Pad().buttons & button);
                    trims.held[i] = down ? trims.held[i] + 1 : 0;
                    return int(trims.held[i] == 1 || (i < 2 && trims.panel != kPanelGauges && trims.panel != kPanelSong && trims.panel != kPanelLine && trims.held[i] > 24 && trims.held[i] % 8 == 0));
                };
                const int by = pressed(0, input::ps1::kUp, keys::kPageUp, keys::kUp) - pressed(1, input::ps1::kDown, keys::kPageDown, keys::kDown);
                const int choose = pressed(2, input::ps1::kRight, keys::kEnd, keys::kRight) - pressed(3, input::ps1::kLeft, keys::kHome, keys::kLeft);
                if (!trims.paused) {
                    if (choose) turning = trims.paused = true, fitPanel(), turnPanel(0, 0); // the first press only shows them
                } else if (enter || window.Pressed(keys::kSpace)) trims.paused = false, onward = trims.direct;
                else if (by || choose) fitPanel(), turnPanel(choose, by); // along the panel
                if (trims.gaugesTurned && trims.held[0] <= 0 && trims.held[1] <= 0) KeepCarGauges(), trims.gaugesTurned = false; // once let go
            }
            const int chosen = window.PausePressed() || onward ? 0 : turning ? -1 : pauseMenu.Update(window.Pressed(keys::kUp), window.Pressed(keys::kDown), enter);
            if (chosen >= 0) {
                pauseMenu = gt2::raceui::PauseMenu{}, trims.paused = trims.direct = false;
                if (!trims.setup.clearing) trims.shownUntil = 0; // the dashboard has shown it
                if (trims.gaugesTurned) KeepCarGauges(), trims.gaugesTurned = false;
                if (chosen == gt2::raceui::PauseMenu::kPhoto) {
                    photo.on = true, photo.motion = photoMotion, photo.wanted = false, photo.draw = -1, photo.view = {}, photo.notice = 0;
                    photo.car = replaying ? std::min<size_t>(raceCamera.Camera().target, race.CarCount() - 1) : localCar;
                    float m[16];
                    ModelMatrix(race.Pose(photo.car), m);
                    photo.camera.Open({-m[8], -m[9], -m[10]});
                    std::printf("photo: opened at step %d, car %zu\n", steps, photo.car);
                } else if (chosen == gt2::raceui::PauseMenu::kMenu) { // the pause stands behind it
                    window.OpenNativeMenu();
                    pauseMenu.photo = photoAllowed, pauseMenu.gauges = gaugesAllowed();
                    pauseMenu.Open(), pauseMenu.selection = int8_t(pauseMenu.RowOf(gt2::raceui::PauseMenu::kMenu));
                } else if (chosen == gt2::raceui::PauseMenu::kGauges) {
                    pauseMenu.Open(), gaugePage(), gaugeHeld = {1, 1};
                } else if (chosen == 0) {
                    phase = Phase::kRacing;
                    lastTime = Clock::now();
                    pauseHeld = kAfterPause, resumed = lightsHeld = true;
                    for (int& held : trims.held) if (held) held = -(1 << 30); // back to 0 once let go
                } else if (replaying) { // Exit of the replay's pause: the replay ends (0x80015DCC returns; the caller goes on)
                    std::printf("replay: exit from the pause menu after %d steps\n", steps);
                    result.steps = steps;
                    if (config.ghostReplay || !flow) { // the arcade loop's views / the theater
                        result.exit = config.ghostReplay ? RaceExit::kExited : config.replayEndLeaves ? RaceExit::kFinished : RaceExit::kQuit;
                        leave = true;
                    } else { // the replay of the race just driven: on as after its end (state 13)
                        leave = endReplay();
                    }
                } else if (flow && flow->pauseExitEnds) { // game mode 6: the race ends here (0x800153B8), the post-race views follow
                    race.EndGhostRace();
                    const sim::RaceShellState& s = race.Shell().State();
                    result.steps = steps;
                    result.finishTime = s.results[0].finishTime;
                    result.bestLap = s.results[0].count > 0 ? s.results[0].best.time : -1;
                    result.lapTimes.clear();
                    for (int i = 0; i < s.results[0].count && i < 10; i++) result.lapTimes.push_back(uint32_t(s.results[0].laps[i].time));
                    result.lapNumber = s.results[0].lapNumber;
                    result.playerResults = s.results[0];
                    result.newRecord = s.newRecord;
                    result.exit = RaceExit::kExited;
                    keepBangers();
                    std::printf("race: exit from the pause menu (the race ends: %d lap(s) kept, new record %u)\n", int(s.results[0].count), unsigned(s.newRecord));
                    leave = true;
                } else if (flow && (flow->mapDemo || config.duel)) { // the map's Demo: the demonstration race is left (no replay, no result)
                    std::printf("race: exit from the pause menu (the demo race ends: back to the GT-mode menus)\n");
                    result.exit = RaceExit::kExited;
                    result.steps = steps;
                    leave = true;
                } else if (overlayMenus && flow->eventMenu && !testRun) { // 0x80017964: sub-mode 2 -> state 7, the overlay is left
                    std::printf("race: exit from the pause menu (the event race is abandoned: back to the GT-mode menus)\n");
                    if (flow->raceEnded) { // 0x80017964 runs before it returns 7: the player's dirt
                        RaceViewResult ended;
                        ended.playerDirt = uint16_t(int32_t(race.CarAt(localCar).body.dirtiness << 12) / 600000);
                        flow->raceEnded(ended);
                    }
                    result.exit = RaceExit::kExited;
                    result.steps = steps;
                    leave = true;
                    if (!config.testDrive && steps > 300 && race.CarAt(localCar).body.finishFlag == 0) career::lines::Say(career::lines::kBack);
                } else if (overlayMenus) { // 0x80017964: a licence test / a Test Run - M+0x240 = 1, the replay (state 11)
                    racedOnce = true;
                    keepRace();
                    if (flow->raceEnded) { // 0x80017964 (the race's end: the player's dirt), no result
                        RaceViewResult ended;
                        ended.playerDirt = uint16_t(int32_t(race.CarAt(localCar).body.dirtiness << 12) / 600000);
                        flow->raceEnded(ended);
                    }
                    if (gt2::pc::skipRaceReplays || lastStream.empty()) { // ours: the menu without the replay (the state of its end)
                        std::printf("race: exit from the pause menu (no result): the menu\n");
                        selectRace(lastTestRun);
                        resetRace();
                        backToPreRaceMenu();
                    } else {
                        std::printf("race: exit from the pause menu (no result): the replay\n");
                        playLast(AfterReplay::kMenu);
                    }
                } else { // the original's pause "Exit": back to the race overlay's menu, the race abandoned
                    std::printf("race: exit from the pause menu (the race is abandoned, no result)\n");
                    phase = Phase::kPreRace;
                    menuSelected = startItem();
                    resetRace();
                }
            }
        } else if (phase == Phase::kResult) {
            if (!online && window.Pressed('P') && replayDriver.stream.Frames() > 0) { // the race's replay, back to this panel afterwards
                ReplayStream recorded = replayDriver.stream;
                recorded.End(false);
                writeReplay();
                playback = physics;
                replayStream = recorded.Bytes();
                replaying = true;
                replayEndLogged = false;
                resetRace();
                phase = Phase::kRacing;
                std::printf("replay: %d frames\n", recorded.Frames());
            } else if (enter || window.Pressed(keys::kEscape)) {
                if (flow && flow->licence) {
                    phase = Phase::kPreRace;
                    menuSelected = startItem();
                    resetRace();
                } else {
                    result.exit = RaceExit::kFinished;
                    leave = true;
                }
            }
        } else { // racing (keyboard keys alone: the pad drives through the logical pad below; Start = the pause)
            // Ours: over the line Start goes on like X, as 0x8002A700 reads both. The pause's Exit would throw the finished
            // race away: no place, no prize, no mark on the event list.
            const bool raceDone = flow && !online && !replaying && !flow->mapDemo && !config.duel && !config.contest && !config.licenceLap &&
                                  race.CarAt(localCar).body.finishFlag != 0;
            if (raceDone && window.PausePressed()) {
                enterPressedForShell = 0x200;
            } else if (!online && window.PausePressed() && replaying && panels) {
                // Start in a replay: the race overlay's pause menu 0x80029D6C / 0x80029E80 over the replay (Continue / Exit; the
                // same function as in the race, arcade_disc.md 17.7); its Exit leaves the replay (below, Phase::kPaused).
                phase = Phase::kPaused;
                pauseMenu.Open(), pauseMenu.photo = photoAllowed, pauseMenu.menu = window.NativeMenuEnabled(), pauseMenu.gauges = gaugesAllowed();
            } else if (!online && window.PausePressed()) {
                if (config.ghostReplay) { // the mode 6 replay's pause Exit: on to the post-race views
                    result.exit = RaceExit::kExited;
                    result.steps = steps;
                    leave = true;
                    exitFade = config.exitFade;
                } else if (!flow) {
                    result.exit = RaceExit::kQuit;
                    leave = true;
                    exitFade = config.exitFade;
                } else if (replaying) { // leaving the replay: back to the result panel (or on as after the replay's end)
                    leave = endReplay();
                } else {
                    phase = Phase::kPaused;
                    pauseMenu.Open(), pauseMenu.photo = photoAllowed, pauseMenu.menu = window.NativeMenuEnabled(), pauseMenu.gauges = gaugesAllowed();
                }
            }
            const int lightKey = kb[input::KeyboardAction::kHeadlights];
            const bool desktopLight = (!VrMode() || window.SeparateVrInput()) &&
                gt2::vr::DesktopControlValue(window.RacePad(), OverlayDesktopBindings().source[gt2::vr::kHeadlights]) > 30;
            const bool touchLight = window.XrPaced() && gt2::vr::ControlValue(
                window.SeparateVrInput() ? window.VrPad() : window.Pad(), OverlayControlBindings().source[gt2::vr::kHeadlights]) > 30;
            const bool lightButton = !replaying && (desktopLight || touchLight);
            if ((lightKey && window.KeyPressed(lightKey)) || (lightButton && !lightsHeld) ||
                (!replaying && window.Input().Wheel().Pressed(input::wheel::Headlights)))
                headlights = !headlights, SetOverlayHeadlights(headlights);
            lightsHeld = lightButton;
            if (window.KeyPressed(kb[input::KeyboardAction::kCamera]) || (!replaying && window.Input().Wheel().Pressed(input::wheel::Camera))) {
                cameraMode = (cameraMode + 1) % 3;
                cameraPressed = true;
            }
            if (config.bspec && !online && !replaying && phase == Phase::kRacing) { // ours: View / B, then up and down for the time
                const bool on = race.Driven(localCar), over = race.CarAt(localCar).body.finishFlag != 0;
                if (!over && ((window.PadPressed(input::ps1::kSelect) && !race.HasGhost()) || window.KeyPressed('B'))) driveToggle = !driveToggle;
                const int faster = int(window.PadPressed(input::ps1::kUp) || window.KeyPressed('N')) - int(window.PadPressed(input::ps1::kDown));
                if (!on || over || race.HoldFrames() > 0) timeScale = 1;
                else if (faster > 0) timeScale = window.KeyPressed('N') && timeScale >= 8 ? 1 : std::min(8, timeScale * 2);
                else if (faster < 0) timeScale = std::max(1, timeScale / 2);
            } else timeScale = 1;
            // Ours: left and right choose what to set (boost, ignition, mixture...), up and down turn it; a button the player has given a job keeps it.
            if (!race.HasExternalDynamics() && !replaying && !online && phase == Phase::kRacing && !race.Driven(localCar) && race.CarAt(localCar).body.finishFlag == 0) {
                const bool pitMenu = pit.open && !pit.working;
                const auto& bound = OverlayDesktopBindings().source;
                const auto taken = [&](int source) { return OverlayDesktopCustomBindings() && std::ranges::find(bound, source) != bound.end(); }; // desktopControlSources
                const auto pressed = [&](size_t i, uint16_t button, int source, int key, bool allowed) { // again while held
                    const bool down = allowed && (window.KeyHeld(key) || (OverlayDpadTunes() && (window.RacePad().buttons & button) && !taken(source)));
                    trims.held[i] = down ? trims.held[i] + 1 : 0;
                    return int(trims.held[i] == 1 || (i < 2 && trims.held[i] > 24 && trims.held[i] % 8 == 0));
                };
                // Ours: up is the lights, left and right stop the race and bring the dashboard up. Without a stick those two steer.
                const auto& pad = window.RacePad();
                const bool stick = pad.type == input::kTypeAnalog || pad.type == input::kTypeAnalogJoystick;
                pressed(0, input::ps1::kUp, 11, keys::kPageUp, true);
                pressed(1, input::ps1::kDown, 12, keys::kPageDown, true);
                const auto show = [&](std::string title, std::string detail) { trims.press = {}, trims.press.items = {{std::move(title), true}}, trims.press.detail = std::move(detail), trims.pressUntil = steps + 60; };
                if (trims.held[0] == 1) headlights = !headlights, SetOverlayHeadlights(headlights), show(headlights ? "LIGHTS ON" : "LIGHTS OFF", "Headlights");
                if (trims.held[1] == 1) signals.hazards = !signals.hazards, show(signals.hazards ? "HAZARDS ON" : "HAZARDS OFF", "All four indicators");
                // A click of a stick: left = three flashes of the high beams, right = the next song.
                const uint16_t clicks = window.XrPaced() ? 0 : uint16_t(pad.buttons & ((taken(7) ? 0 : input::ps1::kL3) | (taken(8) ? 0 : input::ps1::kR3))), fresh = uint16_t(clicks & ~stickClicks);
                stickClicks = clicks;
                if (fresh & input::ps1::kL3) signals.pressed = steps, signals.from = steps + (!headlights && assets.HasPopups(carSlot) ? 18 : 0);
                if ((fresh & input::ps1::kR3) && musicPlayer) {
                    if (!musicVolume) show("MUSIC OFF", "Turn it up on the dashboard");
                    else if (musicPlayer->Skip(1)) {
                        const auto song = musicPlayer->Playing();
                        show("NEXT SONG", song.game ? "GT" + std::to_string(song.game) + "  " + std::to_string(song.number) + "/" + std::to_string(song.count) : std::string());
                        std::printf("radio: next song\n");
                    }
                }
                const bool across = pressed(2, stick ? input::ps1::kRight : 0, 14, keys::kEnd, !pitMenu) + pressed(3, stick ? input::ps1::kLeft : 0, 13, keys::kHome, !pitMenu) > 0;
                if (across && flow && pauseTrims()) {
                    phase = Phase::kPaused, pauseMenu = gt2::raceui::PauseMenu{};
                    trims.paused = trims.direct = true;
                    if (trims.setup.has[kTrimScanner]) trims.panel = trims.item = kTrimScanner; // a code to clear comes first
                    fitPanel(), turnPanel(0, 0);
                    for (int& held : trims.held) if (held) held = -(1 << 30); // this press only shows it
                }
            }
            if (pit.open && !pit.working && !replaying && phase == Phase::kRacing) {
                const int by = int(window.PadPressed(input::ps1::kRight) || window.KeyPressed(keys::kRight)) - int(window.PadPressed(input::ps1::kLeft) || window.KeyPressed(keys::kLeft));
                const int to = std::clamp(pit.chosen + by, 0, int(pit.choices.size()) - 1);
                if (to != pit.chosen) pit.chosen = to, orderPit();
            }
            if (race.HasGhost() && ((!window.XrPaced() && window.PadPressed(input::ps1::kSelect)) || window.KeyPressed('G'))) // 0x80015B64: generic 0x20000
                ghostToggle = sim::GhostDisplayToggle(ghostToggle, 0x20000u);
            if (replaying || data.constants.flag800A951C != 0) { // the replay controls (camera + 0x6C; replays and the map's Demo): O = onboard view 0x400, I = Replay Info 0x200
                if(replaying && VrMode()) {
                    // Latch Touch edges at field rate, including short taps between physics ticks.
                    if(window.PadPressed(input::ps1::kR1)) replayButtons |= 0x800;
                    else if(window.PadPressed(input::ps1::kSquare))
                        replayButtons |= 0x400;
                }
                if (window.Pressed('O')) replayButtons |= 0x400;
                if (window.Pressed('I')) replayButtons |= 0x200;
                // 0x800109FC's other buttons as keys: Up / Down = the followed car (generic 1 / 2), T = triangle (game mode 0:
                // the split), Page Up / Page Down = L1 / R1 (game mode 6: the previous / next lap of the ring, car + 0x21).
                if (window.Pressed(keys::kUp)) replayButtons |= 0x1;
                if (window.Pressed(keys::kDown)) replayButtons |= 0x2;
                if (window.Pressed('T')) replayButtons |= 0x100;
                if (window.Pressed(keys::kPageUp)) replayButtons |= 0x10;
                if (window.Pressed(keys::kPageDown)) replayButtons |= 0x1000;
            }
            // P after the finish: the replay of the race just driven (the recorded stream from the race's start).
            // Not with a flow: the flow applies the result and starts its own replay (playLast); P here would skip
            // flow->finished and leave an empty RaceViewResult (the post-race views then report a Retire).
            if (!flow && window.Pressed('P') && !replaying && !config.replay && race.CarAt(localCar).body.finishFlag != 0 && replayDriver.stream.Frames() > 0) {
                ReplayStream recorded = replayDriver.stream;
                recorded.End(false); // 0x800167D0: the last run flushed
                writeReplay();
                playback = physics;
                replayStream = recorded.Bytes();
                replaying = true;
                replayEndLogged = false;
                resetRace();
                std::printf("replay: %d frames\n", recorded.Frames());
            }
            if (window.KeyPressed(keys::kBack) && !flow && !online) resetRace();
            if (window.KeyPressed(kb[input::KeyboardAction::kShiftUp])) shiftRequest = 1;
            if (window.KeyPressed(kb[input::KeyboardAction::kShiftDown])) shiftRequest = -1;
            if (enter) enterPressedForShell = 0x200; // X: the shell's results wait (0x8002A700)
        }
        if (leave) break;
        if (online && enter) {
            if (online->Complete()) { result.exit = RaceExit::kNetworkNext; break; }
            online->ToggleReady();
        }
        if (online && window.KeyPressed(keys::kF8)) online->Reconnect();

        sim::PadRecord pad{}; // the keyboard: a digital record like the original's from the buttons
        pad.throttle = (window.KeyHeld(kb[input::KeyboardAction::kAccelerate]) || (config.drive && !config.shotPath.empty())) ? 1 : 0;
        pad.brake = window.KeyHeld(kb[input::KeyboardAction::kBrake]) ? 1 : 0;
        pad.steer = int16_t((window.KeyHeld(kb[input::KeyboardAction::kLeft]) ? 2 : 0) - (window.KeyHeld(kb[input::KeyboardAction::kRight]) ? 2 : 0));
        pad.handbrake = window.KeyHeld(kb[input::KeyboardAction::kHandbrake]) ? 1 : 0;
        pad.reverse = window.KeyHeld(kb[input::KeyboardAction::kReverse]) ? 1 : 0;
        pad.shift = int8_t(shiftRequest);

        // Simulation at the original's 30 Hz, decoupled from the render rate. Screenshot and scripted runs lock two
        // render frames per step so that they are reproducible.
        const auto now = Clock::now();
        const auto fieldTime = window.NextField(); // this field's scheduled start (the display frame rate's time base)
        const bool deterministic = config.deterministic || !config.shotPath.empty();
        if (replaying && replayOver()) { // the stream ran out (0x800A8D68): the replay is over
            if (!replayEndLogged) std::printf("replay: end of the stream after %d steps\n", steps);
            replayEndLogged = true;
            if (config.replayEndLeaves && (config.replay || config.ghostReplay || config.sessionReplay)) { // the title's replay theater: back to the theater
                result.exit = RaceExit::kFinished;
                result.steps = steps;
                exitFade = config.exitFade; // the same exit fade as after Start (title_attract.h)
                break;
            }
            if (flow && endReplay()) {
                result.steps = std::max(result.steps, steps);
                break;
            }
        }
        // The logical pad of player 1 (the recorder's input, 0x80013C90): the keyboard's driving map.
        LogicalPad keyboardPad = input::KeyboardDrivingPad(kb, [&](int key) { return window.KeyHeld(key); });
        if (pad.throttle) keyboardPad.buttons |= kPadThrottle;
        replayDriver.pad = keyboardPad;
        if (raceAudio) {
            const bool radio = phase == Phase::kPaused && trims.paused; // it plays while the switches are out
            raceAudio->SetPaused((phase != Phase::kRacing && !radio) || (replaying && replayOver()));
            raceAudio->SetDriving(phase == Phase::kRacing && !(replaying && replayOver()) && (!online || online->Active()));
        }
        if (online) {
            accumulator = online->CanPredict() ? stepSeconds * 4 : 0;
            if (!online->Active()) window.Input().Wheel().Stop();
        } else if (phase != Phase::kRacing || (replaying && replayOver())) {
            window.Input().Wheel().Stop();
            accumulator = 0;
        } else if (highRate) { // one step on every second field of the paced clock (the display frame rate's time base)
            if (frame % 2 == 0) accumulator = stepSeconds * timeScale;
        } else if (!deterministic) {
            accumulator += std::chrono::duration<double>(now - lastTime).count() * timeScale;
            if (accumulator > stepSeconds * 4 * timeScale) accumulator = stepSeconds * 4 * timeScale;
        } else if (!window.Pacing()) { // --fast scripted runs: four steps per presented frame (still reproducible)
            accumulator = stepSeconds * 4;
        } else if (frame % 2 == 0) {
            accumulator = stepSeconds;
        }
        lastTime = now;
        // Outside the race (panels, pause) what the pad did is not kept for the next race frame.
        if (phase != Phase::kRacing) input::SnapshotTracker(padObject.data() + padobj::kTracker, padScratch.data());
        if (resumed) std::fill_n(padObject.data() + padobj::kTracker + input::tracker::kPressed, 4, uint8_t(0)); // the press that chose Continue
        resumed = false;
        uint32_t padLogicalHeld = 0; // the pad's logical held buttons of the last race frame (camera look-back)
        const int stepsAtField = steps;
        while (accumulator >= stepSeconds && (!online || online->CanPredict())) {
            accumulator -= stepSeconds;
            // 0x80014BB4: player 1's logical pad of this race frame (the key table of the controller's type), merged with the
            // keyboard's (ours): buttons or-ed; a function the keyboard drives digitally in this frame drops the pad's axis.
            {
                const std::array<uint8_t, 4 * input::pad_block::kTableSize> tables = keyTablesFor(replaying ? window.Pad() : window.RacePad());
                input::BuildRaceLogical(padObject.data(), tables.data());
                auto u16 = [&](uint32_t o) { return uint16_t(padObject[o] | padObject[o + 1] << 8); };
                auto u32 = [&](uint32_t o) { return uint32_t(u16(o) | uint32_t(u16(o + 2)) << 16); };
                padLogicalHeld = u32(padobj::kLogical);
                uint32_t logicalPressed = u32(padobj::kLogical + 4), genericPressed = u32(padobj::kSnapshot + 4);
                const bool waiting = config.duel && config.duel->SinceGreen() < 45 && config.duel->Driver() == quarter::Who::kYou; // the brake holds the car at the line, no reverse
                LogicalPad merged;
                merged.buttons = keyboardPad.buttons | (padLogicalHeld & 0x43Fu); // driving functions 0..5 and the stick curve (0x400)
                merged.analog = uint16_t(u16(padobj::kAnalogFlags) & 0xD);
                if (keyboardPad.buttons & (kPadLeft | kPadRight)) merged.analog &= 0xFFFEu;
                if (keyboardPad.buttons & kPadThrottle) merged.analog &= 0xFFFBu;
                if (keyboardPad.buttons & kPadBrake) merged.analog &= 0xFFF7u;
                merged.steerAxis = u16(padobj::kValues + 0);
                merged.throttle = u16(padobj::kValues + 4);
                merged.brake = u16(padobj::kValues + 6);
                if (!replaying && window.XrPaced() && !window.SeparateVrInput()) {
                    const auto& bindings = OverlayControlBindings();
                    gt2::vr::ApplyControlBindings(merged,padLogicalHeld,window.Pad(),bindings);
                    logicalPressed = padLogicalHeld & ~vrControlsHeld;
                    vrControlsHeld = padLogicalHeld;
                    if (OverlayRightStickPedals()) gt2::vr::ApplyRightStickPedals(merged, window.Pad());
                    vrBrakeReverse.Apply(merged,race.CarAt(localCar).body.forwardSpeed / 4096.f,!activeOptions.manual && !waiting && bindings.brakeReverse);
                }
                if (!replaying && (!VrMode() || window.SeparateVrInput())) {
                    const auto& bindings = OverlayDesktopBindings();
                    if (OverlayDesktopCustomBindings() && window.RacePad().type != input::kTypeNone) {
                        gt2::vr::ApplyDesktopControlBindings(merged,padLogicalHeld,window.RacePad(),bindings);
                        if (!window.SeparateVrInput()) {
                            logicalPressed = padLogicalHeld & ~vrControlsHeld;
                            vrControlsHeld = padLogicalHeld;
                        }
                        merged.buttons |= keyboardPad.buttons;
                        if (keyboardPad.buttons & (kPadLeft|kPadRight)) merged.analog &= ~1u;
                        if (keyboardPad.buttons & kPadThrottle) merged.analog &= ~4u;
                        if (keyboardPad.buttons & kPadBrake) merged.analog &= ~8u;
                    }
                    if (OverlayRightStickPedals()) gt2::vr::ApplyRightStickPedals(merged, window.RacePad());
                    if (window.SeparateVrInput()) {
                        const auto& raw=window.VrPad();
                        LogicalPad touch;
                        uint32_t touchHeld=0;
                        if (raw.type != input::kTypeNone) {
                            touch.analog=1;
                            touch.steerAxis=input::DualShockAxis(raw.analog[2]);
                            touch.buttons=kPadStickCurve;
                            gt2::vr::ApplyControlBindings(touch,touchHeld,raw,OverlayControlBindings());
                        }
                        gt2::vr::MergeDrivingInput(merged,padLogicalHeld,touch,touchHeld);
                        logicalPressed=padLogicalHeld & ~vrControlsHeld;
                        vrControlsHeld=padLogicalHeld;
                    }
                    const bool reverseEnabled=bindings.brakeReverse || (window.SeparateVrInput() && OverlayControlBindings().brakeReverse);
                    vrBrakeReverse.Apply(merged,race.CarAt(localCar).body.forwardSpeed / 4096.f,!activeOptions.manual && !waiting && reverseEnabled);
                }
                float physicalSteer = 0;
                if (!replaying && window.PhysicalSteering(physicalSteer)) {
                    merged.analog |= 1;
                    merged.buttons &= ~(kPadLeft | kPadRight | kPadStickCurve);
                    merged.fineSteering = true;
                    const float steer = std::clamp(physicalSteer,-1.f,1.f);
                    merged.steerAxis = uint16_t(std::lround(2048 + steer*(steer < 0 ? 2048 : 2047)));
                }
                if (!OverlayDesktopCustomBindings()) {
                    const auto& raw = window.RacePad();
                    // With the dashboard on it the D-pad does not steer, as long as the stick does.
                    if (flow && pauseTrims() && OverlayDpadTunes() && (merged.analog & 1) && (raw.type == input::kTypeAnalog || raw.type == input::kTypeAnalogJoystick)) {
                        if (raw.buttons & (input::ps1::kLeft | input::ps1::kRight)) merged.buttons &= ~(kPadLeft | kPadRight) | keyboardPad.buttons;
                    } else gt2::vr::ApplyDpadSteering(merged, raw);
                }
                if (steps == stepsAtField) pauseHeld &= padLogicalHeld; // the tracker is empty in a field's further steps
                padLogicalHeld &= ~pauseHeld, logicalPressed &= ~pauseHeld;
                merged.buttons &= ~pauseHeld | keyboardPad.buttons;
                PreferDigitalSteering(merged); // the D-pad overrides an analogue stick that still has its axis flag
                replayDriver.pad = merged;
                if (!replaying && (logicalPressed & camera::kButtonView)) cameraPressed = true; // the view button (R1 by default; not read in replays)
                // the replay controls read the generic pad (0x800109FC with pad + 0x6C): Circle / Square / Cross, Up / Down, Triangle,
                // L1 / R1
                if (replaying) {
                    if(VrMode()) genericPressed &= ~(input::generic::kSquare | input::generic::kR1);
                    replayButtons |= genericPressed & (0xE00u | 0x100u | 0x1010u | 0x3u);
                }
                if (!replaying) pad = PadOfFrame(FrameOfPad(merged), replayDriver.pedalTable);
            }
            pads[localCar] = pad;
            replayDriver.pad.buttons &= ~(kPadShiftUp | kPadShiftDown);
            replayDriver.pad.buttons |= padLogicalHeld & (kPadShiftUp | kPadShiftDown); // the pad's shift buttons (held, as the original records them)
            if (shiftRequest > 0) replayDriver.pad.buttons |= kPadShiftUp;
            if (shiftRequest < 0) replayDriver.pad.buttons |= kPadShiftDown;
            if (!replaying) {
                input::wheel::Apply(input::wheel::Config(), window.Input().Wheel().Current(), replayDriver.pad);
                input::wheel::ApplyRaceTransmission(replayDriver.pad, race.CarAt(localCar).body.transmissionMode == 1, race.CarAt(localCar).body.gear);
                wheelGrinds = wheelGearbox.Apply(replayDriver.pad, race.CarAt(localCar).body, input::wheel::Config());
                guardGears(replayDriver.pad);
                wheelDrivingAids.Apply(replayDriver.pad, race.CarAt(localCar).body, input::wheel::Config());
                if (replayDriver.pad.wheel) pads[localCar] = PadOfFrame(FrameOfPad(replayDriver.pad), replayDriver.pedalTable);
            }
            if (!replaying && race.DriftShow(localCar)) { // the driver's hands on the player's pad, so a replay has them too
                replayDriver.pad = drifter.Pad(race, replayDriver.pedalTable);
                pads[localCar] = PadOfFrame(FrameOfPad(replayDriver.pad), replayDriver.pedalTable);
            }
            if (online) {
                pads[localCar] = PadOfFrame(FrameOfPad(replayDriver.pad), replayDriver.pedalTable);
                const uint32_t held = replayDriver.pad.buttons & (kPadShiftUp | kPadShiftDown);
                const uint32_t edge = held & ~onlineShiftHeld;
                onlineShiftHeld = held;
                pads[localCar].shift = int8_t(int(bool(edge & kPadShiftUp)) - int(bool(edge & kPadShiftDown)));
                if (shiftRequest) pads[localCar].shift = int8_t(shiftRequest);
                if (!window.Focused() && !window.Scripted()) pads[localCar] = sim::PadRecord{.flags = 7, .brake = 4096};
            }
            if (config.duel) {
                if (const char* const test = std::getenv("GT2_TEST_DUEL"); test && config.duel->Driver() == quarter::Who::kYou) { // a test drives: lets go so many steps after the green light, below 0 at the first light
                    static quarter::Pilot driver{quarter::Plan{}};
                    if (steps == 0) driver = quarter::Pilot(quarter::Plan{});
                    const bool go = std::atoi(test) < 0 ? config.duel->Lights() >= quarter::Duel::Light::kAmber2 : config.duel->SinceGreen() >= std::atoi(test);
                    driver.Hold(!go);
                    replayDriver.pad = driver.Pad(race);
                    if (!go) replayDriver.pad.buttons |= kPadBrake;
                }
                const sim::PadRecord rival = config.duel->Before(race, replayDriver.pad); // the player's goes through the replay driver
                if (!config.duel->Alone()) pads[1] = rival;
                if (config.duel->Finished() && ++pilotSteps >= (config.duel->Settled() ? 100 : 300) && pilotSteps % 10 == 0) enterPressedForShell = 0x200;
            }
            if (interpolating) { // what the renderer reads of the state before this step (copies; frame_interp.h)
                previous.valid = true;
                previous.poses.resize(race.CarCount());
                for (size_t i = 0; i < race.CarCount(); i++) previous.poses[i] = displayedPose(i);
                previous.groundPoses.resize(race.CarCount());
                for (size_t i = 0; i < race.CarCount(); i++) previous.groundPoses[i] = displayedGround(i);
                previous.camera = ride.View(raceCamera.Camera());
                previousFlyover = cameraHold()>=120;
                previous.smoke = smoke;
                const sim::CarBody& b = race.CarAt(localCar).body;
                previous.rpm = b.engineRpm;
                previous.speedReadout = b.speedReadout;
                previous.steerAngle = b.steerAngle;
                previous.boost = b.intakeLoad;
                previous.throttle = b.throttle;
                previous.brake = b.brake;
                previous.steerInput = b.steerInput;
                previous.clock = race.RaceClock();
                previous.wheels.resize(race.CarCount());
                for (size_t i = 0; i < race.CarCount(); i++) previous.wheels[i] = wheelState(i);
            }
            if (particles) { smoke.Update(); cloud.Step(); debris.Update(); } // 0x80016978 from BeginFrame, before the physics of the frame
            const uint32_t buttons[2] = {enterPressedForShell, enterPressedForShell};
            if (online) {
                if(std::getenv("GT2_EMOTE_INPUT_AUDIT")) {
                    const auto& p=pads[localCar];
                    std::printf("emote-input: field %d wheel %d steer %d throttle %u brake %u shift %d handbrake %u\n",window.Field(),int(emoteWheel),p.steer,p.throttle,p.brake,int(p.shift),unsigned(p.handbrake));
                    const auto& raw=window.RacePad();const auto& binding=OverlayDesktopBindings();
                    std::printf("emote-raw: field %d buttons %u axes %u %u %u %u triggers %u %u steering %d custom %d\n",window.Field(),unsigned(raw.buttons),unsigned(raw.analog[0]),unsigned(raw.analog[1]),unsigned(raw.analog[2]),unsigned(raw.analog[3]),unsigned(raw.pressureR2),unsigned(raw.pressureL2),binding.steeringStick,int(OverlayDesktopCustomBindings()));
                }
                online->Predict(pads[localCar]);
            }
            else {
                while (replaying && nextChange < playback.size() && playback[nextChange].step == steps) {
                    AttachNativeRace(race, disc, vol, data, playback[nextChange++].mode, true);
                    nativeRaceUsed = true;
                }
                if (replaying) {
                    for (; nextSwitch < playbackDrive.switches.size() && playbackDrive.switches[nextSwitch].step <= steps; nextSwitch++)
                        race.SetDriven(localCar, playbackDrive.switches[nextSwitch].driven, playbackDrive.persona, playbackDrive.switches[nextSwitch].looseRear);
                } else if (config.bspec) {
                    const bool on = race.Driven(localCar);
                    const uint8_t loose = driftShow && !on ? drift::LooseRear(race.CarAt(localCar).body) : uint8_t(0);
                    if (driveToggle && race.SetDriven(localCar, !on, config.bspec->persona, loose)) {
                        if (loose != 0) drifter.Start(race, localCar);
                        drive.persona = config.bspec->persona;
                        drive.switches.push_back({steps, !on, loose});
                        std::printf("b-spec: step %d, %s\n", steps, on ? "the player drives" : loose != 0 ? "the driver drifts" : "the driver drives");
                    }
                    driveToggle = false;
                    drivenSteps += race.Driven(localCar) && !race.DriftShow(localCar);
                }
                if (std::exchange(trims.fresh, false)) applyTables();
                if (std::exchange(trims.restore, false) && !replaying) applyTrim(trims.kept), noteTrim();
                if (replaying)
                    for (; trims.next < playbackDrive.trims.size() && playbackDrive.trims[trims.next].step <= steps; trims.next++) applyTrim(playbackDrive.trims[trims.next].trim);
                if (replaying)
                    for (; nextPit < playbackDrive.pits.size() && playbackDrive.pits[nextPit].step <= steps; nextPit++) race.SetPitWork(localCar, playbackDrive.pits[nextPit].work);
                if (fuel.dry) pads[localCar].throttle = 0; // for the GT4 physics, which have an engine of their own
                if (config.licenceLap) config.licenceLap->Before(race, pads[localCar]);
                race.Step(pads.data(), buttons);
                aidLamps.Step(race.CarAt(localCar).body);
                stepFuel();
                if (replaying && playbackDrive.dry >= 0 && playbackDrive.dry == steps) {
                    race.CutFuel(localCar);
                    if (raceAudio) raceAudio->SetStalled(int(localCar));
                }
                if (config.duel) config.duel->After(race);
                if (config.contest) config.contest->After(race);
                if (config.licenceLap) config.licenceLap->After(race);
                if (replaying) // called in after that step
                    for (; nextCall < playbackDrive.calls.size() && playbackDrive.calls[nextCall] <= steps; nextCall++) race.CallToPits(localCar);
                if (replaying)
                    for (; nextFault < playbackDrive.faults.size() && playbackDrive.faults[nextFault].step <= steps; nextFault++) playFault(playbackDrive.faults[nextFault]);
                if (pit.crew) stepPit();
                stepTroubles();
                breakGearbox();
                stepFeats(), stepLines();
                if (const auto& own = race.CarAt(localCar).body; own.finishFlag == 0 || lapDelta.Difference()) {
                    const auto& laps = race.Shell().State().results[localCar];
                    lapDelta.Step(own.lap, own.courseDistance / 65536.0, int32_t(race.RaceClock() / 3) - own.lastLineTime,
                                  laps.count > 0 ? int32_t(laps.laps[size_t(std::min(int(laps.count), 10) - 1)].time) : -1, !race.Driven(localCar));
                }
                // The step's impacts: one dent per event, its strength scaled to the depth cap (impact_events.h: car-local
                // axes), plus one white smoke puff and a handful of dark shards at the first strong event of each car.
                if (visualDamageEnabled)
                    for (size_t i = 0; i < damage.size(); i++) {
                        bool smoked = false;
                        SmokePool::CarInput pose;
                        for (const auto& e : sim::ImpactEventsOf(race.CarAt(i).body, race.Contact(), int(i))) {
                            damage[i].Add({e.point, e.normal, e.strength * gt2::VisualDamage::kDentDepthCap});
                            if (!visualDamageEnabled || smoked || e.strength < gt2::kImpactSmokeStrength) continue;
                            pose = SmokePose(race, i);
                            smoked = true;
                            if (particles) smoke.SpawnAt(pose, e.point.data(), kTyreSmokeKind, gt2::ImpactSmokeIntensity(e.strength));
                            float world[3];
                            SmokePool::WorldPoint(pose, e.point.data(), world);
                            if (particles) cloud.Impact({world[0], world[1], world[2]}, e.strength);
                            debris.Spawn(world, e.strength);
                        }
                    }
            }
            wheelShiftHint.Tick(race.WheelDirectionBlocked(localCar), race.CarAt(localCar).body.gear, !replaying && phase == Phase::kRacing);
            {
                const auto& b = race.CarAt(localCar).body;
                window.Input().Wheel().Feedback(WheelFeedbackOf(b, race.StreetPhysics()),
                    !replaying && phase == Phase::kRacing && b.raceState == 0, RoadFeelOf(b, race.Grinds(localCar) || wheelGrinds || steps < reverseGrinds));
            }
            if (!replaying) wheelTrace.Sample(window.Input().Wheel(), pads[localCar], race.CarAt(localCar).body, steps, race.WheelDirectionBlocked(localCar));
            enterPressedForShell = 0;
            { // the camera after the tick (0x80015B64: 0x8003EBF0, then 0x800100F4)
                camera::CameraPad cameraPad;
                if (cameraPressed) {
                    if (!replaying && data.constants.flag800A951C == 0 && !config.oldCamera) {
                        selectedView = NextRaceView(selectedView, assets.HasNativeGt4Interior(carSlot));
                        raceCamera.SetPosition(ObjectPositionOfView(selectedView, config.oldCamera));
                        RememberRaceView(selectedView);
                        previous.valid = false;
                        ride.Reset();
                        std::printf("camera: selected view %d\n", selectedView);
                    } else cameraPad.pressed |= camera::kButtonView;
                    cameraPad.replayPressed |= 0x800; // replays: the replay camera mode
                }
                cameraPad.replayPressed |= replayButtons;
                if (replaying && (cameraPad.replayPressed & input::generic::kSquare)) {
                    cameraPad.replayPressed &= ~input::generic::kSquare;
                    cameraPad.replayPressed |= camera::kCycleReplayView;
                }
                replayButtons = 0;
                if (config.lookBack || window.KeyHeld(kb[input::KeyboardAction::kLookBack]) || (padLogicalHeld & camera::kButtonLookBack) || (!replaying && window.Input().Wheel().Current().held[input::wheel::LookBack])) cameraPad.held |= camera::kButtonLookBack;
                raceCamera.Update(race, cameraPad);
                const auto& live = raceCamera.Camera();
                if (config.oldCamera || replaying || data.constants.flag800A951C || race.HoldFrames() ||
                    live.external || live.target != localCar)
                    ride.Reset();
                else {
                    const auto& body = race.CarAt(localCar).body;
                    fittedWheels = race.Wheels(localCar);
                    auto wheels = rawWheelModels(localCar, carSlot, -1, fittedWheels);
                    float model[16];
                    const auto rawPose = race.Pose(localCar);
                    ride.Step(rawPose, live, (body.contactFlags & 3) != 0, [&](sim::CarPose& fitted) {
                        ModelMatrix(fitted, model);
                        FitRaceCarRoadContact(assets, carSlot, race.Course(), uint16_t(body.chunkIndex), model, wheels, &body);
                        for (int k = 0; k < 3; ++k)
                            fitted.worldPosition[k] = int32_t(std::lround(model[12+k] * 65536.0));
                    });
                    // Keep tyre contacts fixed as the suspension rebounds above the stop.
                    const float dy = model[5] > .5f ? (model[13] - ride.Body(rawPose).worldPosition[1] / 65536.f) / model[5] : 0.f;
                    for (size_t w = 0; w < wheels.size(); ++w)
                        fittedWheels[w].verticalOffset = int16_t(std::clamp(std::lround((wheels[w][13] + dy) * 4096.f), -32768L, 32767L));
                }
                cameraPressed = false;
                // game mode 6 replays: the lap step the controls wrote (car + 0x21), read by 0x80013EF0 at the next tick
                if (const int8_t step = raceCamera.TakeLapStep(0); step != 0 && data.shell.ghost) data.shell.ghost->replayLapStep = step;
            }
            // The player's own drive only: not a replay, a demonstration, the computer at the wheel, a drift or a straight quarter mile.
            raceLine.Step(race, localCar, data.shell.pointToPoint,
                          replaying || data.constants.flag800A951C != 0 || race.Driven(localCar) || config.contest || config.duel ? 0 : racingLine);
            if (graphics.tyreMarks)
                for (size_t i = 0; i < race.CarCount() && i < smokeWheelZ.size(); i++) MarkRoad(tyreMarks, race, i, SmokeInput(race, i, smokeWheelZ[i]));
            if (particles) // 0x800133F0 per car after the physics (frame driver 0x8003EBF0)
                for (size_t i = 0; i < race.CarCount() && i < smokeWheelZ.size(); i++) {
                    const SmokePool::CarInput in = SmokeInput(race, i, smokeWheelZ[i]);
                    smoke.SpawnFromCar(in);
                    if (!cloudOn()) continue;
                    const sim::CarBody& body = race.CarAt(i).body;
                    for (size_t w = 0; w < 4; w++) { // where the tyre meets the road
                        const sim::Wheel& wheel = body.wheels[w];
                        const float point[3] = {in.wheels[w].x / 4096.f, (in.wheels[w].y - body.wheelRadius[w >> 1]) / 4096.f, in.wheels[w].z / 4096.f};
                        float at[3];
                        SmokePool::WorldPoint(in, point, at);
                        const bool loose = wheel.surface >= 2;
                        static const char* burning = std::getenv("GT2_TEST_SMOKE"); // every tyre of every car smokes, to measure the worst case
                        const float slide = loose || wheel.load <= 0 ? 0.f : burning ? 1.f : TyreSlide(wheel.slipRatio / 4096.f, wheel.slipAngle * 90.f / 0x400, std::abs(body.forwardSpeed) / 4096.f);
                        cloud.Tyre(i * 4 + w, {at[0], at[1], at[2]}, slide, loose ? std::max(wheel.dustLevel, wheel.skidLevel) / 255.f : 0.f);
                    }
                }
            if (!online && localCar < data.carIds.size() && race.HoldFrames() == 0 && race.CarAt(localCar).body.finishFlag == 0) { // what the engine takes, and what it does to it
                const sim::CarBody& body = race.CarAt(localCar).body;
                EngineHeat::Now now{std::clamp(body.throttle / 4096.0, 0.0, 1.0), std::clamp(double(body.engineRpm) / std::max<int>(1, body.revLimitRpm), 0.0, 1.0), std::abs(body.forwardSpeed) / 4096.0 * 3.6};
                std::optional<dyno::Map> map;
                if (engine.tune) {
                    const dyno::Parts& parts = engine.tune->first;
                    map = dyno::Trimmed(engine.tune->second, parts, trims.now);
                    const auto at = dyno::Read(parts, *map, body.engineRpm, dyno::RaceHeat(*map));
                    now.boost = at.boost * now.load, now.exhaust = at.exhaustTemp;
                    now.afr = now.load < .6 ? 14.7 : 14.7 + (at.afr - 14.7) * std::min(1.0, (now.load - .6) / .3);
                    now.knock = now.load > .8 && body.revLimiterActive == 0 && at.knock > dyno::kKnockShown;
                    if (engine.own && !race.HasExternalDynamics()) {
                        double kpa = 0;
                        const auto real = readDriven(body, *map, &kpa);
                        const bool pulls = now.load > .05 && body.revLimiterActive == 0 && body.shiftTimer == 0;
                        if (engine.mapped) {
                            now.mapped = true, now.afr = real.afr, now.knock = now.load > .15 && body.revLimiterActive == 0 && real.knock > dyno::kKnockShown;
                            now.exhaust = real.exhaustTemp;
                        }
                        if (pulls && !replaying) engine.log.mode = map->mode, engine.log.Add(dyno::ZoneAt(parts, body.engineRpm), kpa, now.load, {1, real.afr, real.knock > dyno::kKnockShown ? real.knock : 0, real.exhaustTemp, real.misfire > 1e-6 || real.injectorDuty > 1});
                    }
                }
                if (engine.tune && now.load > .5) now.afr += wear::MixtureOff(engine.wear, engine.tune->first), now.exhaust += now.exhaust > 0 ? wear::ExhaustHotter(engine.wear) : 0; // bad injectors
                engine.heat.Step(1 / 30.0, now, engine.tune ? &engine.tune->first : nullptr, map ? &*map : nullptr);
                if (!replaying && engine.heat.harm - engine.noted >= 5) {
                    drive.heats.push_back({racedKm(), engine.heat.harm - engine.noted}), engine.noted = engine.heat.harm;
                    if (pit.crew) pit.crew->Overheated(drive.heats.back().seconds, drive.heats.back().km), engine.wear = pit.crew->At(racedKm());
                }
                // The B-Spec driver knows what the warning means, and goes back up once the engine has cooled.
                if (!replaying && race.Driven(localCar) && trims.setup.Maps()) {
                    const int mode = map->mode;
                    const bool strong = mode == dyno::kAdvanced || mode == dyno::kAggressive;
                    if (strong ? engine.heat.Danger() : engine.eased && engine.heat.Rested()) {
                        dyno::Trim trim = trims.now;
                        if ((engine.eased = strong)) engine.easedFrom = mode;
                        trim.mode = engine.eased ? int(dyno::kNormal) : engine.easedFrom, trim.boost = trim.ignition = trim.fuel = 0;
                        applyTrim(trim), noteTrim();
                        std::printf("b-spec: step %d, coolant %.0f, map %s\n", steps, engine.heat.coolant, dyno::ModeName(dyno::Trimmed(engine.tune->second, engine.tune->first, trims.now)));
                    }
                }
            }
            const int leaking = race.BoostLeak(localCar);
            if (particles && localCar < data.carIds.size() && localCar < smokeWheelZ.size()) { // the player's exhaust, and the manifold
                const sim::CarBody& body = race.CarAt(localCar).body;
                const float load = std::clamp(body.throttle / 4096.f, 0.f, 1.f), revs = float(body.engineRpm) / float(std::max<int>(1, body.revLimitRpm));
                float afr = 0;
                if (engine.diesel && engine.tune) afr = float(dyno::Read(engine.tune->first, dyno::WithoutSmoke(dyno::Trimmed(engine.tune->second, engine.tune->first, trims.now)), body.engineRpm, dyno::RaceHeat(engine.tune->second)).afr);
                if (engine.diesel && engine.mapped && engine.tune && !online && !race.HasExternalDynamics()) afr = float(readDriven(body, dyno::Trimmed(engine.tune->second, engine.tune->first, trims.now)).afr);
                if (afr > 0) afr += float(wear::MixtureOff(engine.wear, engine.tune->first)); // injectors that pour: soot
                if (afr > 0 && load > .4f) afr -= float(leaking) * .12f; // the boost gets lost on the way, the diesel does not
                exhaustSmoke.Step(engine.wear, engine.turbo, engine.diesel, load, revs, afr, sim::EcuSmoke(body.ecuFlags), body.shiftTimer != 0);
                if (race.HoldFrames() == 0 && body.finishFlag == 0) manifold.Step(engine.wear, engine.turbo, load, revs, engine.heat.Danger());
                placeExhaust();
                float m[16];
                ModelMatrix(race.Pose(localCar), m);
                const auto tips = exhaustFlame.Tips();
                const float share = exhaustFlame.BothSides() ? .7f : 1.f; // two pipes, each with less of it
                for (size_t k = 0; k < tips.size(); k++) {
                    SmokeCloud::Vec at{}, speed{};
                    for (size_t a = 0; a < 3; a++) at[a] = m[a] * tips[k][0] + m[4 + a] * tips[k][1] + m[8 + a] * tips[k][2] + m[12 + a];
                    if (!engine.known) engine.last[k] = at;
                    for (size_t a = 0; a < 3; a++) speed[a] = (at[a] - engine.last[k][a]) * 30 * .97f + m[8 + a] * (tips[k][2] > 0 ? 1.f : -1.f) * (1 + 3 * revs * (.3f + load));
                    if (cloudOn() && (k == 0 || exhaustFlame.BothSides())) {
                        cloud.Exhaust(at, engine.last[k], speed, share * exhaustSmoke.oil * (.5f + .5f * std::min(1.f, std::abs(float(body.forwardSpeed)) / 4096 / 8)), {.40f, .54f, .95f}, 1.25f, m[13] - .115f, 1 + .5f * std::min(1.f, std::abs(float(body.forwardSpeed)) / 4096 / 12));
                        cloud.Exhaust(at, engine.last[k], speed, share * exhaustSmoke.soot, {.10f, .10f, .11f}, 1.f, m[13] - .115f);
                    }
                    engine.last[k] = at;
                }
                engine.known = true;
                if (engine.diesel && !replaying && !online && !race.Driven(localCar) && exhaustSmoke.soot > .5f && !tips.empty()) { // who is right behind sees nothing
                    const float back = tips[0][2] > 0 ? 1.f : -1.f;
                    bool blind = false;
                    for (size_t i = 0; i < race.CarCount() && !blind; i++) {
                        if (i == localCar) continue;
                        float r[16];
                        ModelMatrix(race.Pose(i), r);
                        const float d[3] = {r[12] - m[12], r[13] - m[13], r[14] - m[14]};
                        const float along = (d[0] * m[8] + d[1] * m[9] + d[2] * m[10]) * back, aside = std::abs(d[0] * m[0] + d[1] * m[1] + d[2] * m[2]);
                        blind = along > 2 && along < 14 && aside < 2.2f;
                    }
                    if (blind && ++watch.hidden >= 45) career::feats::Unlock(career::feats::kRollingCoal); // a second and a half of a race
                }
            }
            { // the tail of 0x800133F0 for the player's car: the motors of the next polls (vibration option: pad block + 0x2C)
                const sim::Car& car = race.CarAt(localCar);
                input::VibrationSource v;
                v.demo = data.constants.flag800A951C != 0 || replaying;
                v.padSlot = car.padSlot;
                v.vibrationOff = padBlock[input::pad_block::kVibrationOff];
                v.finishTime = car.finishTime;
                v.word760 = car.body.word760;
                v.loadLevel = uint8_t(std::max<int>(sim::PadRumble(car.body), chassis::ShakeMotor(car.body.shake)));
                v.impactFlag = car.body.impactSoundFlag;
                input::FeedVibration(padObject.data(), v);
            }
            shiftRequest = 0;
            pad.shift = 0;
            steps++;
            if (const auto& own = race.CarAt(localCar).body; own.tyreRubber && own.finishFlag == 0 && !race.HasExternalDynamics() && !race.Driven(localCar)) {
                double now = 0;
                for (uint32_t w = 0; w < 4; w++) now += sim::heat::WearFaster(own, w) / 4;
                heatSteps++, drive.tyreStress += (now - drive.tyreStress) / heatSteps;
            }
            stepsSinceListener++;
            if (raceAudio && (race.CutsOut(localCar) || race.Grinds(localCar))) raceAudio->SetMisfire(true);
            else if (raceAudio) raceAudio->SetMisfire(trouble.misfire);
            if (raceAudio) raceAudio->SetGrinding(race.Grinds(localCar) || ((wheelGrinds || steps < reverseGrinds) && !replaying));
            if (raceAudio) raceAudio->SetEngineMode(engineAudioMode), raceAudio->SetLevels({engineVolume, spoolVolume, blowOffVolume}), raceAudio->SetExhaustValve(localCar, trims.now.valve >= 0 ? trims.now.valve != 0 : trims.setup.valve);
            if (raceAudio && engine.tune) raceAudio->SetOverrun(localCar, dyno::Overrun(dyno::WithPops(engine.tune->second, trims.now.pops, trims.now.overrun)));
            if (raceAudio && listenerValid) {
                // The player's car volume gains: live races only, replays and the attract demo keep the original mix.
                raceAudio->SetPlayerGainEnabled(gt2::pc::carSoundGain && !replaying && !config.attractShell && data.constants.flag800A951C == 0);
                const size_t heard = listener.focusedCar >= 0 && size_t(listener.focusedCar) < race.CarCount() ? size_t(listener.focusedCar) : localCar;
                raceAudio->SetTunnel(tunnels.At(race.CarAt(heard).body.courseDistance / 65536.f) * TunnelEchoLevel());
                raceAudio->Step(race, listener, config.attractShell);
                exhaustFlame.Step();
                const int late = engine.tune && !engine.diesel ? dyno::Overrun(dyno::WithPops(engine.tune->second, trims.now.pops, trims.now.overrun)) : 0;
                const bool hot = late > dyno::kStrongOverrun; // it is still burning when it leaves the pipe
                {
                    const sim::CarBody& body = race.CarAt(localCar).body;
                    const bool closed = body.throttle < 200;
                    if (!closed) exhaustFlame.Cut();
                    if (const int steps = overrunFlame.Step(hot && race.HoldFrames() == 0, late, closed, float(body.engineRpm) / float(std::max<int>(1, body.revLimitRpm)), std::rand() % 100)) placeExhaust(), exhaustFlame.LightLong(steps);
                }
                // The flame has the E46's tailpipe unless placed. A diesel throws out a puff of soot instead.
                if (const audio::Pop pop = raceAudio->LastPop(localCar); pop.sample >= 0 && engine.diesel) exhaustSmoke.Puff((pop.kind == 0 ? .4f : pop.kind == 1 ? .7f : 1.f) * (engine.tune && dyno::Overrun(dyno::WithPops(engine.tune->second, trims.now.pops, trims.now.overrun)) > dyno::kStrongOverrun ? 1.4f : 1.f));
                else if (pop.sample >= 0 && localCar < data.carIds.size()) {
                    placeExhaust();
                    const bool antilag = sim::EcuAntilag(race.CarAt(localCar).body.ecuFlags) != 0;
                    // An antilag burns with every shot, the pops only with some of them, the big ones more often.
                    if (pop.fire && (antilag || std::rand() % 100 < (pop.kind == 0 ? 15 : pop.kind == 1 ? 30 : 45) * (hot ? 5 : 3) / 3))
                        exhaustFlame.Light(float(pop.volume) / 0x4000 * (pop.kind == 0 ? .45f : pop.kind == 1 ? .75f : 1.f), antilag, hot); // crackle, pop, bang
                }
            }
            stepMusic();
            if (steps % 30 == 0) PrintTelemetry(race, localCar, steps);
            if (steps % 30 == 0 && window.Pad().type != input::kTypeNone) { // the controller's share (0x80013C90's frame -> the pad record)
                const ReplayFrame& f = replayDriver.lastFrame;
                auto s16 = [&](uint32_t o) { return int16_t(uint16_t(padObject[o] | padObject[o + 1] << 8)); };
                std::printf("pad: frame flags %X buttons %02X steer axis %u throttle %u brake %u -> steer %d throttle %u brake %u; motors large %d small %d\n",
                            unsigned(f.flags), unsigned(f.buttons), unsigned(f.steer), unsigned(f.throttle), unsigned(f.brake), int(pad.steer),
                            unsigned(pad.throttle), unsigned(pad.brake), s16(padobj::kVibration + 2) >> 4, s16(padobj::kVibration + 4) >> 4);
            }
            if (particles && steps % 30 == 0 && smoke.ActiveCount() != 0 && !flow) std::printf("tyre smoke: %zu sprites\n", smoke.ActiveCount());
            // The race is over for the player once the shell flagged the finish (body + 0x6FC); the standings
            // are printed once, the cars keep driving their cool-down lap.
            if (!online && !standingsPrinted && race.CarAt(localCar).body.finishFlag != 0) {
                PrintStandings(race, shellLog, data.carIds);
                standingsPrinted = true;
            }
            // The flow: the shell ended the race task (0x8002A700 after the finish and the results wait).
            if (!replaying && replayDriver.mode == ReplayDriver::Mode::kRecord && replayDriver.stream.Ended()) writeReplay(); // recorded to its end (300 / 60 fields after the finish)
            if (flow && !replaying && race.RaceTaskOver() && race.CarAt(localCar).body.finishFlag != 0) {
                const sim::RaceShellState& s = race.Shell().State();
                result.finished = true;
                result.steps = steps;
                result.position = s.finishPosition;
                result.licenseResult = s.licenseResult;
                result.licenseTime = s.licenseTime;
                result.finishTime = s.results[0].finishTime;
                result.bestLap = s.results[0].count > 0 ? s.results[0].best.time : -1;
                result.lapTimes.clear();
                for (int i = 0; i < s.results[0].count && i < 10; i++) result.lapTimes.push_back(uint32_t(s.results[0].laps[i].time));
                result.lapNumber = s.results[0].lapNumber;
                result.playerResults = s.results[0];
                result.newRecord = s.newRecord;
                result.positionsAtPlayerFinish = shellLog.positionsAtPlayerFinish;
                result.orderPosition = 0;
                for (size_t i = 0; i < race.CarCount(); i++)
                    if (race.RaceOrder()[i] == 0) result.orderPosition = int32_t(i + 1);
                result.feats = watch.race;
                result.manual = activeOptions.manual;
                result.drive = drive, result.drivenSteps = drivenSteps, result.repairs = pit.repairs, keepBangers();
                PrintPlayerResults(race);
                racedOnce = true;
                accumulator = 0;
                if (flow && flow->mapDemo) { // the map's Demo: the race demonstration ended, back to the GT-mode map (nothing applied)
                    result.exit = RaceExit::kFinished;
                    break;
                }
                if (overlayMenus || flow->replayBeforeExit) { // 0x80017964: flag 0x800A8D68 < 2 -> M+0x240 / + 0x241 = 1, the replay at once (state 11 -> 12)
                    keepRace();
                    if (lastNative) result.sessionReplay = {lastStream, lastPhysics};
                    else result.recordedStream = lastStream;
                    result.playerDirt = uint16_t(int32_t(race.CarAt(localCar).body.dirtiness << 12) / 600000); // 0x800131AC -> 0x801DE8B8
                    if (flow->raceEnded) flow->raceEnded(result);                                        // 0x80017964
                    const bool skipReplay = gt2::pc::skipRaceReplays || lastStream.empty(); // ours: the menu / post-race views without the replay
                    if (flow->licenceMenu || flow->machineTest) { // the machine test: 0x80017200 after the replay (M + 0x5D1)
                        if (skipReplay) {
                            // 0x8001736C -> 0x8004E104 applied at once: the record / NEW RECORD, then the menu (as state 13 -> 6)
                            if (flow->machineTest && musicPlayer) musicPlayer->Stop();
                            resultLines = flow->finished ? flow->finished(result) : std::vector<std::string>{};
                            selectRace(lastTestRun);
                            resetRace(); // the menu's next Start builds from a fresh race (the replay did this)
                            backToPreRaceMenu();
                        } else {
                            pendingLicence = result; // applied after the replay (0x8001736C -> 0x8004E104)
                            playLast(AfterReplay::kLicenceResult);
                        }
                    } else {
                        resultLines = flow->finished ? flow->finished(result) : std::vector<std::string>{};
                        if (skipReplay) {
                            if (testRun) { // a Test Run goes back to the event menu (as state 13 -> 6)
                                selectRace(lastTestRun);
                                resetRace();
                                backToPreRaceMenu();
                            } else { // the event race: the post-race views follow (as the replay's end)
                                postRaceLeaves = true;
                                result.exit = RaceExit::kFinished;
                            }
                        } else {
                            playLast(testRun ? AfterReplay::kMenu : AfterReplay::kLeave);
                        }
                    }
                    break;
                }
                resultLines = flow->finished ? flow->finished(result) : std::vector<std::string>{};
                if(flow->callerHandlesResults) {
                    result.exit = RaceExit::kFinished;
                    postRaceLeaves = true;
                } else phase = Phase::kResult;
                break;
            }
        }
        if (bangers.over && phase == Phase::kRacing) { // the engine is dead and the car stands
            keepBangers(), postRaceLeaves = true, result.exit = RaceExit::kExited;
            std::printf("banger: out after %.1f km, %d laps\n", result.bangers->km, result.bangers->laps);
        }
        if (config.contest && config.contest->Over() && phase == Phase::kRacing) postRaceLeaves = true, result.exit = RaceExit::kFinished, result.steps = steps;
        if (config.licenceLap && config.licenceLap->Over() && phase == Phase::kRacing) postRaceLeaves = true, result.exit = RaceExit::kFinished, result.steps = steps;
        if (const auto& again = config.contest ? config.contestAgain : config.licenceLap ? config.licenceAgain : config.duelAgain; postRaceLeaves && again && result.exit == RaceExit::kFinished) { // ours: the slip, and the next run without loading again
            if (raceAudio) raceAudio->SetPaused(true);
            keepFuel(); // the tank is asked about anew
            if (again() && fuelled()) {
                postRaceLeaves = finishLogged = false;
                result = {};
                pilotSteps = 0;
                resetRace();
                windowTitle.clear();
                accumulator = 0;
                lastTime = nextPresent = stepAnchor = Clock::now();
                window.ResetPacing();
                continue;
            }
        }
        if (postRaceLeaves) break; // the event's post-race views follow (as after the replay)
        if (steps != stepsAtField) stepAnchor = fieldTime;

        // The frame's draw items (the lambda's body keeps the former loop's indentation). `alpha` = how far between the
        // state before the last step (`previous`) and the last step's the frame shows; -1 = the last step as it is (the
        // original's presentation and exactly the former code path). `fieldFrame` = the 60 Hz field's own frame (the
        // listener and the panels' sound tick are updated once per field, not by the in-between frames).
        std::vector<DrawItem> items;
        size_t sceneCount = 0; // items[0, sceneCount) = the 3D scene (the graphics options' scale / MSAA / textures)
        const bool saveLocation = !vrStereo && window.KeyPressed(keys::kF7);
        double lastBuildMs=0;
        auto buildFrame = [&](double alpha, bool fieldFrame) {
        struct BuildTiming { double& ms; Clock::time_point start=Clock::now(); ~BuildTiming(){ms=std::chrono::duration<double,std::milli>(Clock::now()-start).count();} } buildTiming{lastBuildMs};
        input::InputCallTimer buildTimer("race scene preparation", 50);
#ifndef __EMSCRIPTEN__
        renderer.BeginFrameUploads(); // prepare on CPU while the preceding GPU frame completes
#endif
        items.clear();
        if (!photo.on && renderer.Options().accumulate) {
            auto options = renderer.Options();
            options.accumulate = false, renderer.SetOptions(options);
        }
        const bool profilePhases=std::getenv("GT2_PROFILE_BUILD")!=nullptr;
        auto phaseTime=Clock::now();
        auto markPhase=[&](const char* name){if(profilePhases){const auto now=Clock::now();std::printf("build phase %s %.3f ms\n",name,std::chrono::duration<double,std::milli>(now-phaseTime).count());phaseTime=now;}};
        // Every car's slot carries its dents (the ghost's own "ghost:" slot follows in the car loop). A pristine car whose
        // list was never applied keeps its slot untouched, so GT2_DEBUG_DAMAGE's seeded dent shows until a real impact.
        if (visualDamageEnabled)
            for (size_t i = 0; i < damage.size() && i < data.carIds.size(); i++) {
                if (damage[i].Empty() && !damagePushed[i]) continue;
                const int slot = i == localCar ? carSlot : assets.UseCar(data.carIds[i], "race:"+std::to_string(i)+":"+data.carIds[i]);
                if (slot >= 0) {
                    assets.SetCarDamage(slot, damage[i]);
                    // The ghost look's alias slot is only updated while that look is drawn; a repair
                    // on a frame without it must clear the alias too, or damagePushed blocks later
                    // clears and the stale dents show when the ghost look returns.
                    if (damage[i].Empty() && ghostSlots[i] >= 0) assets.SetCarDamage(ghostSlots[i], damage[i]);
                }
            }
        // In VR the frame is built for the eye image, not for the desktop window (they are both 4:3 in the checks).
        const float aspect = stereoActive ? window.StereoAspect() : renderer.AspectRatio();
        const float hudAspect = stereoActive ? 4.0f / 3.0f : aspect;
        // kWorld / kSky items are tagged as they are appended; everything else keeps the default kSpaceScreen (its
        // matrix is the whole world -> clip transform, which is what the desktop path has always produced).
        auto tagSpace = [](std::vector<DrawItem>& list, size_t from, uint32_t space) {
            for (size_t k = from; k < list.size(); k++) list[k].space = space;
        };
        const bool interp = alpha >= 0 && previous.valid && previous.poses.size() == race.CarCount();
        const float at = float(std::clamp(alpha, 0.0, 1.0));
        // Reject distant opponents before fitting tyres and projecting shadows.
        // Only use the side planes. Keep both endpoints of interpolated motion,
        // with room for overhang, suspension travel and a lower shadow receiver.
        const bool testCars = race.Course().Surface().track->heightAwareContacts;
        auto outsideView = [&](size_t i, const float* matrix) {
            if (!testCars || i == localCar) return false;
            const auto pose = race.Pose(i);
            const auto ground = race.VisualPose(i);
            for (float sign : {-1.f, 1.f}) {
                const float x = matrix[3] + sign * matrix[0];
                const float y = matrix[7] + sign * matrix[4];
                const float z = matrix[11] + sign * matrix[8];
                const float edge = matrix[15] + sign * matrix[12] +
                                   10.f * (std::abs(x) + std::abs(z)) + 30.f * std::abs(y);
                auto outside = [&](const auto& p) {
                    const auto& v = p.worldPosition;
                    return x * v[0] + y * v[1] + z * v[2] + edge * 65536.f < -65536.f;
                };
                if (outside(pose) && outside(ground) &&
                    (!interp || (i < previous.groundPoses.size() &&
                                 outside(previous.poses[i]) && outside(previous.groundPoses[i])))) return true;
            }
            return false;
        };
        std::array<bool, sim::kMaxCars> culledCars{};
        double contactMs=0,shadowMs=0;
        using RenderPose=std::pair<std::array<float,16>,std::array<std::array<float,16>,4>>;
        std::map<int,RenderPose> renderPoses;
        const auto shiver = [&](double hz) { return std::sin((steps + (interp ? at : 1.0)) / 30 * hz * 6.283185307179586); }; // stands still in a pause
        auto renderPose = [&](size_t i,int slot)->const RenderPose& {
            auto [it,inserted]=renderPoses.try_emplace(slot);
            if(inserted){const auto before=Clock::now();it->second.second=carRenderPose(i,slot,alpha,it->second.first.data());contactMs+=std::chrono::duration<double,std::milli>(Clock::now()-before).count();
                if(i==localCar&&!stereoActive)if(const double level=chassis::ShakeLevel(race.CarAt(i).body.shake);level>=.09) { // a worn driveshaft, drawn only: the body shivers over its wheels
                    auto& [m,wheels]=it->second;
                    const float up=float(.016*level*shiver(17.3)),side=float(.007*level*shiver(12.1));
                    for(int k=0;k<3;k++)m[size_t(12+k)]+=m[size_t(4+k)]*up+m[size_t(k)]*side;
                    for(auto& wheel:wheels)wheel[13]-=up,wheel[12]-=side;
                }}
            return it->second;
        };
        auto carModel = [&](size_t i,float* m,int slot=-1) {
            if(slot<0)slot=i==localCar?carSlot:assets.UseCar(data.carIds[i],"race:"+std::to_string(i)+":"+data.carIds[i]);
            if(slot<0)throw std::runtime_error("race car render slot was not preloaded");
            const auto& pose=renderPose(i,slot);std::copy_n(pose.first.data(),16,m);
#ifdef __ANDROID__
            if(stereoActive && i<renderer.warpFrame.car.size()) {
                renderer.warpFrame.car[i]=gt2view::warp::fromFloat(m);
                if(i==localCar) renderer.warpFrame.local=int(i);
            }
#endif
        };
        auto shadowClip = [&](size_t i, int slot, const float* viewProjection) {
            float ground[16];
            const auto pose = displayedGround(i);
            if (interp && i < previous.groundPoses.size() && !PoseJump(previous.groundPoses[i], pose))
                InterpolatedModelMatrix(previous.groundPoses[i], pose, at, ground);
            else ModelMatrix(pose, ground);
            // Race shadows follow the road pose, not suspension/body pitch. The
            // mesh's menu-space height must be removed before applying this pose.
            GroundShadowMatrix(ground, assets.SlotShadowHeight(slot));
            const auto beforeShadow=Clock::now();
            FitRaceCarRoadShadow(assets,slot,race.Course(),uint16_t(race.CarAt(i).body.chunkIndex),ground);
            shadowMs+=std::chrono::duration<double,std::milli>(Clock::now()-beforeShadow).count();
            std::array<float,16> clip{};
            Multiply(viewProjection, ground, clip.data());
            return clip;
        };
        // The wheels' transforms (car space) as 0x800140A4 / 0x800670F0 build them: the record of 0x800133F0 (-/+ half track,
        // ride reference - travel, the .cdo wheel x) and the angles steer / camber / rolling angle (car_mesh.h WheelModelMatrix);
        // between two steps the angles and the travel are interpolated (the rolling angle the short way round).
        auto wheelModels = [&](size_t i,int slot) { return renderPose(i,slot).second; };
        // Camera: the original's race camera (game/camera), as updated after the last step; --old-camera: gt2game's
        // former chase / bonnet / high camera from the physics pose (debugging only).
        const sim::CarPose pose = race.Pose(localCar);
        const camera::RaceCamera& camLive = ride.View(raceCamera.Camera());
        // A stopped car still has a display-rate chase camera settling by subpixels, which makes one-texel painted
        // lines crawl. Hold the camera exactly while the car is stationary; head tracking and replay cameras are
        // unaffected.
        const bool stationary = !stereoActive && !replaying && race.HoldFrames() == 0 && race.CarAt(localCar).body.forwardSpeed == 0;
        if (stationary) {
            if (!frozen || CameraCut(frozenCam, camLive)) { frozenCam = camLive; frozen = true; }
        } else {
            frozen = false;
        }
        camera::RaceCamera cam = frozen ? frozenCam : camLive; // a copy: the television camera puts its own view in
        const bool television = !stereoActive && !photo.on && !config.oldCamera && OverlayTvReplays() && (replaying || data.constants.flag800A951C != 0) &&
            cam.replayMode != 1 && cam.split == 0 && cam.target < race.CarCount();
        // What 0x800140A4 reads for the ghost (car 1) in this frame, `c` = the pass's camera (race_shell.h CarDrawRule): the
        // Time Trial's lap ring (mode 6) or a dirt event's recorded opponent (mode 11).
        auto ghostDrawInputs = [&](const camera::RaceCamera& c, bool mirror) {
            sim::CarDrawInputs in;
            const sim::Car& ghostCar = race.CarAt(1);
            in.mirror = mirror;
            in.viewCar = c.target == 1;
            in.viewCarHidden = c.hideTarget != 0;
            if (race.HasGhost()) in.noLap = race.Ghost().ghostPresent ? 0 : race.Ghost().ghostStreamOwned; // car + 0x0F
            in.padSlot = ghostCar.padSlot;
            const sim::CarPose p = race.Pose(1); // car + 0x830: the blended display pose (0x8003F2F0)
            in.dx = int32_t(uint32_t(p.worldPosition[0]) - uint32_t(c.view.t[0]));
            in.dy = int32_t(uint32_t(p.worldPosition[1]) - uint32_t(c.view.t[1]));
            in.dz = int32_t(uint32_t(p.worldPosition[2]) - uint32_t(c.view.t[2]));
            in.gameMode = data.constants.gameMode;
            in.hold = race.Shell().State().hold;
            in.demo = data.constants.flag800A951C;
            in.ghostToggle = ghostToggle;
            in.ghostOption = config.ghostOption;
            for (size_t w = 0; w < 4; w++) in.wheelGround[w] = ghostCar.body.wheels[w].surfaceAttribute; // car + 0x4A1 + w * 0x68
            return in;
        };
        const bool cameraInterp = !frozen && interp && !(vrStereo && previousFlyover!=(cameraHold()>=120)) && !CameraCut(previous.camera, cam); // the camera's output between the two steps
        Vec3 eye{}, cf{}, cs{}, cu{}; // eye, forward, right, up (world, metres)
        float vp[16], model[16];
        float sceneNear = 0.1f; // the near plane vp projected with (the depth of field focus decodes the scene depth with it)
        double projectionDistance = kProjectionDistance; // the view's H on the 320 x 240 frame (scenery LOD, smoke size)
        int cameraChunk = -1;                              // the chunk whose render list is drawn (camera + 0xA0)
        int hiddenCar = -1;                                // camera + 0x108: the followed car is not drawn (driver view)
        assets.SetGt4Enabled(OverlayGt4ModelSet());
        const auto& cockpitFit = assets.SlotCockpitFit(carSlot);
        const bool inCockpit = !television && !photo.on && cockpitFit.valid && CockpitShown(cam, shownView() == 0, replaying || data.constants.flag800A951C != 0, config.oldCamera, cameraHold(), uint8_t(localCar));
        if (!config.oldCamera) {
            camera::CameraProjection p = cameraInterp ? InterpolatedProjection(previous.camera, cam, at) : camera::ProjectionOf(cam);
            bool tvShown = false;
            if (television) {
                tvCars.resize(race.CarCount());
                for (size_t i = 0; i < tvCars.size(); ++i) {
                    const auto now = race.Pose(i);
                    float m[16];
                    if (interp && !PoseJump(previous.poses[i], now)) InterpolatedModelMatrix(previous.poses[i], now, at, m);
                    else ModelMatrix(now, m);
                    tvCars[i] = {{m[12], m[13], m[14]}, {-m[8], -m[9], -m[10]}};
                }
                const auto& body = race.CarAt(cam.target).body;
                tvCamera.Update({(steps + (interp ? at - 1 : 0)) / 30.0, tvCars, cam.target, int(body.chunkIndex), body.courseDistance, body.lap}, {p.eye[0], p.eye[1], p.eye[2]});
                tvShown = tvCamera.Shown(), tvCut |= tvCamera.Cut();
                if (tvShown) {
                    tvCamera.Apply(p);
                    for (int k = 0; k < 3; ++k) {
                        cam.view.t[k] = int32_t(double(p.eye[k]) * 65536);
                        cam.view.m[k][0] = int16_t(p.right[k] * 4096), cam.view.m[k][1] = int16_t(p.up[k] * 4096), cam.view.m[k][2] = int16_t(-p.forward[k] * 4096);
                        cam.rightAxis[k] = cam.view.m[k][0], cam.backAxis[k] = cam.view.m[k][2];
                    }
                    cam.H = int16_t(p.H);
                    cam.hideTarget = cam.mirror = cam.inCarSound = 0, cam.external = 1;
                    if (!tvCamera.Trackside()) cam.chunk = tvCamera.Chunk() >= 0 ? tvCamera.Chunk() : int32_t(body.chunkIndex);
                }
            }
            if (photo.on) {
                float m[16];
                ModelMatrix(race.Pose(photo.car), m);
                const tv::Course& course = tvCamera.Course();
                photo.camera.Apply(p, {m[12], m[13], m[14]}, [&](const tv::Vec& from, const tv::Vec& to) { return course.Hit(from, to); }, [&](const tv::Vec& at, float& height) {
                    const bool seen = course.Ground(at, 20, height);
                    const int32_t point[3] = {int32_t(at[0] * 65536.f), int32_t(at[1] * 65536.f), int32_t(at[2] * 65536.f)};
                    sim::ContactQuery query{};
                    sim::QueryRoadSurface(race.Course().Surface(), uint32_t(race.CarAt(photo.car).body.chunkIndex), point, query);
                    if (query.surfaceHeight == sim::kNoSurfaceHeight) return seen;
                    const float road = float(query.surfaceHeight) / 65536.f;
                    height = seen ? std::max(height, road) : road;
                    return true;
                });
                // What moved when the race was paused is blurred: the same view drawn again and again, each time a little
                // further in the time the shutter is open (PhotoShutter). A moved camera starts anew.
                const PhotoMotion& motion = kPhotoMotions[photo.motion];
                std::array<float, 16> photoClip;
                ClipMatrixOf(p, aspect, 0.1f, photoClip.data());
                bool turning = false;
                float way = 0;
                for (int i = -1; i < int(race.CarCount()); ++i) {
                    const auto w = photoWay(i, motion.course);
                    if (i < 0 || !outsideView(size_t(i), photoClip.data())) way = std::max(way, std::hypot(w[0], w[1], w[2]));
                    for (size_t k = 0; i >= 0 && k < 4; ++k) turning |= PhotoShutter::Sweep(wheelTurning(size_t(i), k), motion.wheels) > PhotoShutter::kLeast;
                }
                turning |= way > PhotoShutter::kLeastWay;
                photo.draws = PhotoShutter::Draws(way);
                auto options = renderer.Options();
                options.accumulate = turning, renderer.SetOptions(options);
                photo.draw = -1;
                if (turning) {
                    const std::array<float, 8> view{p.eye[0], p.eye[1], p.eye[2], p.forward[0], p.forward[1], p.forward[2], p.H / 100.f, float(photo.motion + 1)};
                    bool moved = false;
                    for (size_t k = 0; k < view.size(); ++k) moved |= std::abs(view[k] - photo.view[k]) > 2e-4f;
                    if (moved) photo.view = view;
                    const int drawn = moved ? 0 : renderer.AccumulatedScenes();
                    photo.draw = drawn < photo.draws ? drawn : 0;
                    renderer.AccumulateScene(moved, photo.draws);
                }
                renderPoses.clear();
                for (int k = 0; k < 3; ++k) { // as the television camera
                    cam.view.t[k] = int32_t(double(p.eye[k]) * 65536);
                    cam.view.m[k][0] = int16_t(p.right[k] * 4096), cam.view.m[k][1] = int16_t(p.up[k] * 4096), cam.view.m[k][2] = int16_t(-p.forward[k] * 4096);
                    cam.rightAxis[k] = cam.view.m[k][0], cam.backAxis[k] = cam.view.m[k][2];
                }
                cam.H = int16_t(p.H), cam.target = uint8_t(photo.car), cam.chunk = int32_t(race.CarAt(photo.car).body.chunkIndex);
                cam.hideTarget = cam.mirror = cam.inCarSound = cam.lookBack = 0, cam.external = 1;
            }
            if (inCockpit) {
                float cockpitModel[16];
                carModel(localCar, cockpitModel);
                PlaceCockpitEye(p, cockpitModel, cockpitFit, OverlayCockpitSettings(data.modCar ? data.mod.modelId : carId, assets.UsesGt4(carSlot)), !stereoActive);
                if (!stereoActive) FrameDesktopCockpit(p);
            } else if (!tvShown && hoodRides(cam)) {
                float hoodModel[16];
                carModel(localCar, hoodModel);
                PlaceHoodEye(p, hoodModel);
            }
            if (!stereoActive && !tvShown && !photo.on && (inCockpit || hoodRides(cam))) // and the driver's head with it
                if (const double level = chassis::ShakeLevel(race.CarAt(localCar).body.shake); level >= .09) {
                    const float nod = float(.0032 * level * shiver(17.3));
                    for (int k = 0; k < 3; ++k) {
                        const float f = p.forward[k], u = p.up[k];
                        p.forward[k] = f + u * nod, p.up[k] = u - f * nod;
                    }
                }
            // The player's own camera only: not the start's fly-around, replays, the game's look back button or VR.
            const bool canLook = !stereoActive && !replaying && data.constants.flag800A951C == 0 && phase == Phase::kRacing &&
                race.HoldFrames() < 60 && !cam.external && !cam.lookBack && cam.target == uint8_t(localCar);
            if (canLook) {
                const auto time = std::chrono::steady_clock::now();
                const float seconds = !config.deterministic && config.shotPath.empty() ? std::chrono::duration<float>(time - lookTime).count() : fieldFrame ? 1.f / 60 : 0.f;
                lookTime = time;
                look.Update(rightStickLooks() ? LookAround::Target(window.RacePad()) : 0.f, seconds);
            } else look.Reset();
            if (look.Active()) {
                float carNow[16];
                carModel(localCar, carNow);
                if (cam.position == 1 || cam.position == 2)
                    look.Orbit(p, carNow, [&](float x, float y, float z, float& ground) {
                        const int32_t point[3] = {int32_t(x * 65536.f), int32_t(y * 65536.f), int32_t(z * 65536.f)};
                        sim::ContactQuery query{};
                        sim::QueryRoadSurface(race.Course().Surface(), uint32_t(race.CarAt(localCar).body.chunkIndex), point, query);
                        ground = float(query.surfaceHeight) / 65536.f;
                        return query.surfaceHeight != sim::kNoSurfaceHeight;
                    });
                else look.TurnHead(p, carNow);
            }
            eye = {p.eye[0], p.eye[1], p.eye[2]};
            cf = {p.forward[0], p.forward[1], p.forward[2]};
            cs = {p.right[0], p.right[1], p.right[2]};
            cu = {p.up[0], p.up[1], p.up[2]};
            if (inCockpit) { ClipMatrixOf(p, aspect, 0.03f, vp); sceneNear = 0.03f; }
            else if (photo.on || cameraInterp || tvShown || hoodRides(cam) || look.Active()) ClipMatrixOf(p, aspect, 0.1f, vp);
            else camera::ClipMatrix(cam, aspect, 0.1f, vp); // the original's vertical field of view, widened for the aspect
            projectionDistance = p.H;
            cameraChunk = cam.chunk;
            if (cam.hideTarget) hiddenCar = cam.target;
            // the listener for the next simulation steps: camera + 0xB8 / 0xD8 / 0xEC / 0xF4 / 0x10B / 0x10A / 0x10C
            if (fieldFrame && !photo.on) {
                const float heardFrom[3] = {listenerEye.x, listenerEye.y, listenerEye.z};
                for (int k = 0; k < 3; k++) {
                    listener.position[k] = p.eye[k];
                    listener.velocity[k] = float(cam.velocity[k] / 65536.0);
                    if (tvShown) listener.velocity[k] = tvCut || !listenerValid || stepsSinceListener == 0 ? 0 : (p.eye[k] - heardFrom[k]) / float(stepsSinceListener);
                    listener.axisSide[k] = float(cam.backAxis[k]) / 4096.0f;
                    listener.axisRight[k] = float(cam.rightAxis[k]) / 4096.0f;
                    if (look.Active()) listener.axisSide[k] = -p.forward[k], listener.axisRight[k] = p.right[k];
                }
                listener.inCarView = cam.external == 0;
                listener.inCarViewAlt = cam.inCarSound != 0;
                listener.focusedCar = cam.target;
                listenerEye = {p.eye[0], p.eye[1], p.eye[2]}, tvCut = false;
                listenerValid = true;
            }
            if (stereoActive) {
                // VR: the list is built around the rig's mid eye (world - refEye), and the renderer turns it into
                // each eye's clip space. The camera of the CPU work is that mid eye, not the original camera's.
                eye = {rigView.refEye[0], rigView.refEye[1], rigView.refEye[2]};
                if (fieldFrame) for (int k = 0; k < 3; ++k) listener.position[k] = rigView.refEye[k];
                cs = {rigView.right[0], rigView.right[1], rigView.right[2]};
                cu = {rigView.up[0], rigView.up[1], rigView.up[2]};
                cf = {rigView.forward[0], rigView.forward[1], rigView.forward[2]};
                std::fill(vp, vp + 16, 0.0f);
                vp[0] = vp[5] = vp[10] = vp[15] = 1.0f;
                vp[12] = -eye.x;
                vp[13] = -eye.y;
                vp[14] = -eye.z;
            }
        } else {
            const Vec3 position = Position(pose);
            const Vec3 f3 = Forward(pose);
            const Vec3 f = Normalize({f3.x, 0, f3.z});
            const Vec3 up = Normalize({pose.rotation[0][1] / 4096.0f, pose.rotation[1][1] / 4096.0f, pose.rotation[2][1] / 4096.0f});
            Vec3 target;
            if (cameraMode == 0) { eye = position - f * 6.5f + Vec3{0, 2.3f, 0}; target = position + f * 4.0f + Vec3{0, 0.9f, 0}; }
            else if (cameraMode == 1) { eye = position + f3 * 0.6f + up * 1.05f; target = eye + f3 * 10.0f; }
            else { eye = position - f * 18.0f + Vec3{0, 12.0f, 0}; target = position; }
            cf = Normalize(target - eye);
            cs = Normalize(Cross(cf, {0, 1, 0}));
            cu = Cross(cs, cf);
            ViewProjection(eye, target, aspect, vp);
            sceneNear = 0.2f;
            // the listener for the next simulation steps: this camera (velocity per 30 Hz step from the eye's motion)
            if (fieldFrame) {
            const Vec3 motion = listenerValid && stepsSinceListener > 0 ? (eye - listenerEye) * (1.0f / float(stepsSinceListener)) : Vec3{0, 0, 0};
            listener.position[0] = eye.x; listener.position[1] = eye.y; listener.position[2] = eye.z;
            listener.velocity[0] = motion.x; listener.velocity[1] = motion.y; listener.velocity[2] = motion.z;
            listener.axisRight[0] = cs.x; listener.axisRight[1] = cs.y; listener.axisRight[2] = cs.z;
            listener.axisSide[0] = cf.x; listener.axisSide[1] = cf.y; listener.axisSide[2] = cf.z;
            listener.inCarView = cameraMode == 1;
            listener.inCarViewAlt = false;
            listener.focusedCar = int(localCar);
            listenerEye = eye;
            listenerValid = true;
            }
        }
        if (fieldFrame) stepsSinceListener = 0;
        carModel(localCar, model);
        const std::array<std::array<float, 3>, 3> cameraAxes = stereoActive ?
            std::array<std::array<float,3>,3>{{{model[0],model[1],model[2]},{-model[4],-model[5],-model[6]},{-model[8],-model[9],-model[10]}}} :
            std::array<std::array<float,3>,3>{{{cs.x,cs.y,cs.z},{-cu.x,-cu.y,-cu.z},{cf.x,cf.y,cf.z}}}; // rows right, down, forward
        markPhase("camera");
        if(OverlayGt4ModelSet() || gt2::modernCarReflections)assets.UpdatePaintProbe({model[12],model[13]+.8f,model[14]},stereoActive);
        markPhase("paint-probe");
        // Backdrop around the camera (opaque dome + ground fill first, blended layers last), course, car.
        float backdropModel[16], backdropMvp[16];
        const float eyeArray[3] = {eye.x, eye.y, eye.z};
        SceneAssets::BackdropModel(eyeArray, backdropModel);
        Multiply(vp, backdropModel, backdropMvp);
        std::vector<DrawItem> blended;
        const size_t skyFirst = items.size();
        assets.AppendBackdropItems(items, blended, backdropMvp);
        tagSpace(items, skyFirst, kSpaceSky); // the backdrop sits at infinity: no parallax between the eyes
        tagSpace(blended, 0, kSpaceSky);
        const size_t worldFirst = items.size(), worldBlendedFirst = blended.size();
        // The photo's shutter: the course and the other cars a little before or after their place, seen by a camera that keeps up.
        const bool photoRuns = photo.on && photo.draw >= 0 && kPhotoMotions[photo.motion].course > 0;
        const float photoTime = photoRuns ? kPhotoMotions[photo.motion].course * PhotoShutter::At(photo.draw, photo.draws) : 0.f;
        const auto coursePast = photoRuns ? photoWay(-1, photoTime) : std::array<float, 3>{};
        const auto courseClip = PhotoShutter::Moved(vp, coursePast);
        const float* const courseVp = photoRuns ? courseClip.data() : vp;
        const auto carClipOf = [&](size_t i) { return PhotoShutter::Moved(vp, photoRuns ? photoWay(int(i), photoTime) : std::array<float, 3>{}); };
        const int workingLamps = breakLamps ? assets.WorkingLamps(carSlot) : 3;
        const bool highBeams = !replaying && signals.Flashing(steps), litLamps = headlights || highBeams;
        const bool lampsUp = headlights || (!replaying && (assets.HasPopups(carSlot) ? signals.Raised(steps) : highBeams));
        assets.SetPlayerLampMask(carSlot,pc::lampGlow && !lampsUp ? 0 : workingLamps,pc::lampGlow,lampsUp,!headlights);
        if (fieldFrame) { // ours: pop-up lamps rise and fall, also while the race is paused
            const auto time = std::chrono::steady_clock::now();
            const bool clock = !config.deterministic && config.shotPath.empty();
            assets.MovePopups(carSlot, clock ? std::min(.1f, std::chrono::duration<float>(time - popupTime).count()) : 1.f / 60);
            popupTime = time;
        }
        const auto fit = assets.PlayerLamps(carSlot);
        { // the course as the original selects it (render list of the camera chunk, scenery masks and LODs, billboards)
            SceneAssets::TrackView view;
            view.eye = {eye.x - coursePast[0], eye.y - coursePast[1], eye.z - coursePast[2]};
            view.positionalBillboards = stereoActive;
            view.stereo = stereoActive;
            view.stereoWorldVP = stereoActive ? rigView.worldVP : nullptr;
            view.right = {cs.x, cs.y, cs.z};
            view.forward = {cf.x, cf.y, cf.z};
            view.projectionDistance = projectionDistance;
            view.fullDetail = !config.raceDetail;
            view.maxDetail = config.maxDetail || graphics.maxDetail;
            view.cameraChunk = cameraChunk;
            view.extendedDistance = float(graphics.drawDistance); // 0 = the render list only (the original)
            if (saveLocation && fieldFrame) {
                try {
                    const auto dir = gt2::os::SavesDir() / "race-captures" /
                        ("capture-" + std::to_string(std::chrono::system_clock::now().time_since_epoch().count()));
                    std::filesystem::create_directories(dir.parent_path());
                    if (!std::filesystem::create_directory(dir)) throw std::runtime_error("capture name in use");
                    std::ofstream file;
                    file.exceptions(std::ios::failbit | std::ios::badbit);
                    file.open(dir / "camera.txt");
                    file << std::setprecision(std::numeric_limits<double>::max_digits10)
                         << "GT2-RACE-CAMERA 1\ntrack " << trackName << "\ncar " << carId
                         << "\nstep " << steps << "\naspect " << aspect << "\nchunk " << cameraChunk
                         << "\nprojectionDistance " << projectionDistance << "\nfullDetail " << view.fullDetail
                         << "\nmaxDetail " << view.maxDetail << "\nextendedDistance " << view.extendedDistance
                         << "\ngenerated " << gt2::generated::enabled << "\ncategories " << gt2::generated::categories
                         << "\nupscale " << gt2::hd::Enabled() << "\neye " << eye.x << ' ' << eye.y << ' ' << eye.z
                         << "\nforward " << cf.x << ' ' << cf.y << ' ' << cf.z
                         << "\nright " << cs.x << ' ' << cs.y << ' ' << cs.z
                         << "\ncarPosition " << model[12] << ' ' << model[13] << ' ' << model[14] << "\nworldVP";
                    for (float value : vp) file << ' ' << value;
                    file << '\n';
                    file.close();
                    std::printf("F7 camera saved: %s\n", dir.string().c_str());
                    if (!nativeRaceUsed && !replaying && replayDriver.stream.Frames() > 0) {
                        ReplayStream recorded = replayDriver.stream;
                        recorded.End(false);
                        const auto replay = BuildReplayFile(vol, data, race.CarCount(), activeOptions, recorded);
                        if (!WriteReplayOut((dir / "race.gmr").string(), replay, data.params.empty() ? nullptr : &data.params[0], disc))
                            throw std::runtime_error("could not write replay");
                    }
                } catch (const std::exception& e) { std::fprintf(stderr, "F7 capture: %s\n", e.what()); }
            }
            assets.SetCoursePreparation(graphics.staticCourseCache);
            assets.SetCourseBatching(graphics.staticCourseCache);
            const auto solidStart = items.size(), blendStart = blended.size();
            assets.AppendTrackItems(items, blended, courseVp, view);
            renderer.headlights = {};
            if (litLamps && workingLamps && !assets.PopupsBlind(carSlot)) {
                renderer.headlights.lamps = {fit.offset,fit.height,fit.nose,float(workingLamps | (highBeams ? kHighBeams : 0) | (localCar < data.configs.size() && !data.modCar ? gt2::styling::ValueOf(gt2::StylingBits(data.configs[localCar]), gt2::styling::Kind::kLampColour) << 2 : 0))};
                std::copy_n(model, 16, renderer.lightModel.begin());
                for (size_t k = 0; k < 3; ++k) renderer.lightModel[12 + k] -= coursePast[k]; // the light stays before the car
                for (size_t j=solidStart; j<items.size(); ++j) items[j].headlightReceiver=true;
                for (size_t j=blendStart; j<blended.size(); ++j) blended[j].headlightReceiver=true;
            }
            if (graphics.tyreMarks) AppendTyreMarks(tyreMarks, renderer, items, courseVp); // under the cars and their shadows
            if (!photo.on && racingLine) raceLine.Append(renderer, items, vp);
        }
        AppendCourseObjects(assets, items, courseVp, courseObjects); // a mod course's glTF objects (mod_scene.h)
        float carMvp[16];
        float carClip[2][16]{};
        if (stereoActive && testCars)
            for (int e=0;e<2;++e) Multiply(rigView.worldVP[e],vp,carClip[e]);
        const auto localClip = carClipOf(localCar);
        Multiply(localClip.data(), model, carMvp);
        std::array<float,16> controlsFrame{};
        std::array<float,16> controlsLocal{};
        if (inCockpit) {
            const auto& vr=VrOptionsInUse();
            controlsLocal=CockpitControlsLocal(cockpitFit,OverlayCockpitSettings(data.modCar ? data.mod.modelId : carId, assets.UsesGt4(carSlot)),vr.worldScale,vr.seat);
            Multiply(carMvp,controlsLocal.data(),controlsFrame.data());
        }
        window.SetCockpitWheelCenter(std::nullopt);
        const size_t cockpitFirst=items.size();
        if (inCockpit) {
            const auto& body = race.CarAt(localCar).body;
            const uint32_t paint = data.paints.empty() ? 0u : data.paints[localCar];
            assets.UpdateCockpitReflection(carSlot, model, cameraAxes);
            const auto seatedWheels=wheelModels(localCar,carSlot);
            const bool virtualWheel = vrStereo && OverlayDrivingSettings().mode == 1;
            const bool decorativeWheel=OverlayCockpitSettings(data.modCar ? data.mod.modelId : carId, assets.UsesGt4(carSlot)).steeringWheel;
            assets.AppendCockpitBodyItems(items, carSlot, carMvp, paint, &seatedWheels,virtualWheel || decorativeWheel,body.brake > 0 ? 1u : 0u,
                OverlayCockpitSettings(data.modCar ? data.mod.modelId : carId, assets.UsesGt4(carSlot)).clearGlass);
            const bool blendInstruments = interp && !PoseJump(previous.poses[localCar], race.Pose(localCar));
            const float steer = float(blendInstruments ? LerpInt(previous.steerAngle, body.steerAngle, at) : body.steerAngle);
            const float turn = body.steerLock ? std::clamp(steer / float(body.steerLock), -1.f, 1.f) : 0.f;
            const float degrees = window.Input().Wheel().Current().ready ? float(input::wheel::Config().LockDegrees()) : 360.f;
            const float rpm = float(blendInstruments ? LerpInt(previous.rpm, body.engineRpm, at) : body.engineRpm);
            const float speed = float(blendInstruments ? LerpInt(previous.speedReadout, body.speedReadout, at) : body.speedReadout) * .01609344f;
            float authoredWheelAngle=turn * degrees * .00872664626f;
            if(virtualWheel && assets.HasAuthoredCar(carSlot))window.PhysicalWheelAngle(authoredWheelAngle);
            assets.AppendAuthoredControls(items,carSlot,carMvp,authoredWheelAngle,speed,rpm,decorativeWheel || virtualWheel);
            cockpit.Append(items, cockpitFit, carMvp, turn * degrees * .00872664626f, speed, rpm, race.WheelInNeutral(localCar) ? -1 : int(body.gear),
                           OverlayCockpitSettings(data.modCar ? data.mod.modelId : carId, assets.UsesGt4(carSlot)).steeringWheel && !virtualWheel,
                           CockpitSeatHeight(cockpitFit,OverlayCockpitSettings(data.modCar ? data.mod.modelId : carId, assets.UsesGt4(carSlot))),
                           CockpitSeatBack(OverlayCockpitSettings(data.modCar ? data.mod.modelId : carId, assets.UsesGt4(carSlot)), false),nullptr,
                           !assets.HasNativeGt4Interior(carSlot));
            if (vrStereo) window.SetCockpitWheelCenter(CockpitWheelTrackingCenter(cockpit.WheelCenter(),controlsLocal),assets.HasAuthoredCar(carSlot),
                cockpitFit.nativeWheel[3]/std::max(.01f,VrOptionsInUse().worldScale),assets.AuthoredWheelAxis(carSlot));
        }
        markPhase("course-cockpit");
        const size_t cockpitLast=items.size();
        // Ours: a car seen from outside has a driver; the player's helmet is blue in every car (driver_figure.h).
        const auto appendDriver = [&](size_t i, int slot, const float* mvp, const float* carAt) {
            const auto& body = race.CarAt(i).body;
            const bool blend = interp && i == localCar && !PoseJump(previous.poses[localCar], race.Pose(localCar));
            const float steer = float(blend ? LerpInt(previous.steerAngle, body.steerAngle, at) : body.steerAngle);
            const float seenFrom[3] = {eye.x, eye.y, eye.z};
            assets.AppendDriver(items, slot, mvp, carAt, i < data.paints.size() ? data.paints[i] : 0u, seenFrom, body.steerLock ? steer / float(body.steerLock) : 0.f,
                                i == localCar ? std::optional(gt2view::DriverFigure::kPlayerHelmet) : std::nullopt);
        };
        if (hiddenCar != int(localCar)) { // reflection pass: the view-space normals need the camera frame (rows right, down, forward - the PS1 camera)
            assets.UpdateCarReflection(carSlot, model, cameraAxes);
            const uint32_t playerPaint = data.paints.empty() ? 0u : data.paints[localCar];
            const auto playerWheels = wheelModels(localCar, carSlot);
            const auto shadow = shadowClip(localCar, carSlot, localClip.data());
            appendDriver(localCar, carSlot, carMvp, model);
            assets.AppendCarItems(items, carSlot, carMvp, playerPaint, race.CarAt(localCar).body.brake > 0 ? 1u : 0u, true, &playerWheels, shadow.data()); // shadow + body + wheels + reflection
        }
        for (size_t i = 0; i < race.CarCount() && i < data.carIds.size(); i++) { // the other cars
            if (i == localCar) continue;
            if (int(i) == hiddenCar) continue;
            // Camera Draw Distance: the original car pass measures with ApproxDistance (0x800140A4); the followed car
            // always stays so a trackside replay does not lose its subject.
            if (graphics.drawDistance > 0 && int(i) != cam.target) {
                const sim::CarPose p = race.Pose(i);
                const int32_t carKey = sim::ApproxDistance(
                    int32_t(uint32_t(p.worldPosition[0]) - uint32_t(cam.view.t[0])),
                    int32_t(uint32_t(p.worldPosition[1]) - uint32_t(cam.view.t[1])),
                    int32_t(uint32_t(p.worldPosition[2]) - uint32_t(cam.view.t[2])));
                if (carKey > int64_t(graphics.drawDistance) * 65536 - 1) continue;
            }
            bool ghostLook = false;
            if (i == 1 && (race.HasGhost() || race.HasRallyGhost())) { // 0x800140A4: hidden / the ghost look / a normal car
                const sim::CarDrawMode m = sim::CarDrawRule(ghostDrawInputs(cam, false));
                if (!m.drawn) continue;
                ghostLook = m.group == sim::kCarDrawGhostLook;
            }
            const auto seenClip = carClipOf(i);
            if (!ghostLook && (stereoActive ? (outsideView(i, carClip[0]) && outsideView(i, carClip[1])) : outsideView(i, seenClip.data()))) {
                culledCars[i] = true;
                continue;
            }
            const int slot = ghostLook ? assets.UseCar(data.carIds[i], "ghost:" + data.carIds[i]) : assets.UseCar(data.carIds[i], "race:"+std::to_string(i)+":"+data.carIds[i]);
            if (slot < 0) continue;
            if (ghostLook) ghostSlots[i] = slot;
            if (visualDamageEnabled && (!damage[i].Empty() || damagePushed[i])) assets.SetCarDamage(slot, damage[i]);
            float otherModel[16], otherMvp[16];
            carModel(i, otherModel, slot);
            Multiply(seenClip.data(), otherModel, otherMvp);
            if (ghostLook) { // LOD 2, no body texels (empty CLUT rows), no wheels: the reflection pass (colour by the dirt, 0x800140A4) and the shadow
                const int32_t dirt = std::min<int32_t>(int32_t(race.CarAt(1).body.dirtiness << 12) / 600000, 0x1000);
                assets.UpdateCarReflection(slot, otherModel, cameraAxes, uint16_t(9), uint16_t(0x7FD7), uint8_t(((0x1000 - dirt) * 3) >> 7), 2);
                const auto shadow = shadowClip(i, slot, seenClip.data());
                assets.AppendCarItems(items, slot, otherMvp, 0u, 0, false, nullptr, shadow.data());
                continue;
            }
            if (pc::lampShadows && renderer.headlights.lamps[3])
                AddLampBlocker(renderer.headlights,model,otherModel);
            if (slot != carSlot || hiddenCar == int(localCar)) assets.UpdateCarReflection(slot, otherModel, cameraAxes); // a slot shared with a drawn player keeps the player's pass
            const auto otherWheels = wheelModels(i, slot);
            const auto shadow = shadowClip(i, slot, seenClip.data());
            appendDriver(i, slot, otherMvp, otherModel);
            assets.AppendCarItems(items, slot, otherMvp, i < data.paints.size() ? data.paints[i] : 0u, race.CarAt(i).body.brake ? 1u : 0u, true, &otherWheels, shadow.data());
        }
        if(online && panels && online->Active()) {
            for(size_t i=0;i<race.CarCount();++i){
                if(i==localCar && Clock::now()>=online->Status().emoteUntil[i])continue;
                float position[16];carModel(i,position);
                const Vec3 centre=(i==localCar && inCockpit)?eye+cf*2.5f+cu*.35f:Vec3{position[12],position[13]+2.1f,position[14]};
                const auto delta=centre-eye;
                if(Dot(delta,delta)>10000.0f || Dot(delta,cf)<0.1f)continue;
                const std::string name=online->Status().names[i].empty()?"AI":online->Status().names[i];
                const float scale=std::clamp(std::sqrt(Dot(delta,delta))/12.0f,1.0f,4.0f);
                float billboard[16]={cs.x*5*scale,cs.y*5*scale,cs.z*5*scale,0,-cu.x*4.6875f*scale,-cu.y*4.6875f*scale,-cu.z*4.6875f*scale,0,0,0,0,0,centre.x,centre.y,centre.z,1},clip[16];
                const auto& status=online->Status();
                const uint8_t emote=Clock::now()<status.emoteUntil[i]?status.emotes[i]:0;
                Multiply(vp,billboard,clip);panels->WorldLabel(name,i,clip,items,emote);
            }
        }
        { // tyre smoke: camera-facing sprites of the pool (0x8002EB60), additive; dark shards opaque (also with the smoke setting off)
            const float smokeEye[3] = {eye.x, eye.y, eye.z}, smokeRight[3] = {cs.x, cs.y, cs.z}, smokeUp[3] = {cu.x, cu.y, cu.z}, smokeForward[3] = {cf.x, cf.y, cf.z};
            if (cloudOn()) {
                static const SmokePool none;
                assets.AppendSmokeItems(items, blended, none, &debris, courseVp, smokeEye, smokeRight, smokeUp, smokeForward, float(projectionDistance));
                if (!cloudTextures) {
                    const auto pictures = SmokeCloud::Textures();
                    renderer.UploadExternalTexture(Hud::kSmokeTexelBase, uint32_t(pictures.size()), pictures.data());
                    cloudTextures = true;
                }
                const auto& sky = assets.SkyColor(); // a night's smoke is dark
                const float day = std::clamp(.26f + 1.05f * (.3f * sky[0] + .5f * sky[1] + .2f * sky[2]), .26f, .92f);
                const SmokeCloud::Vec light{day * (.92f + .08f * sky[0]), day * (.92f + .08f * sky[1]), day * (.92f + .08f * sky[2])};
                const auto lensOf = [&](int row) { return std::sqrt(vp[row] * vp[row] + vp[4 + row] * vp[4 + row] + vp[8 + row] * vp[8 + row]); };
                const float lens[2] = {lensOf(0), lensOf(1)}; // the projection's scales, whatever the view
                const auto puffs = cloud.Geometry(smokeEye, smokeRight, smokeUp, smokeForward, interp ? float(at) : 1.f, light, Hud::kSmokeTexelBase, SmokeCloud::Quality(graphics.smokeQuality, lens[1], lens[1] / lens[0]));
                if (!puffs.empty()) {
                    constexpr uint32_t first = SceneAssets::kSmokeVertexBase + ImpactDebris::kCapacity * 3; // the debris is written before it
                    static_assert(ImpactDebris::kCapacity * 3 + SmokeCloud::kPuffs * 6 <= SceneAssets::kSmokeVertexLimit);
                    renderer.SetVertices(first, puffs);
                    DrawItem item;
                    item.firstVertex = first, item.vertexCount = uint32_t(puffs.size());
                    std::copy(courseVp, courseVp + 16, item.mvp);
                    item.blend = kBlendAlpha;
                    if (!VrMode()) { // the renderer's smoke pass
                        item.softParticle = 3;
                        const auto area = SmokeCloud::Area(puffs, courseVp);
                        std::copy(area.begin(), area.end(), item.scissor);
                    }
                    blended.push_back(item);
                }
            } else if (particles && interp) assets.AppendSmokeItems(items, blended, InterpolatedSmoke(previous.smoke, smoke, at), &debris, courseVp, smokeEye, smokeRight, smokeUp, smokeForward, float(projectionDistance));
            else assets.AppendSmokeItems(items, blended, smoke, &debris, courseVp, smokeEye, smokeRight, smokeUp, smokeForward, float(projectionDistance));
        }
        constexpr uint32_t lensBase=SceneAssets::kMirrorVertexBase+96;
        if (workingLamps!=3 && hiddenCar!=int(localCar)) {
            const auto broken=BrokenLenses(fit,workingLamps,visualDamageEnabled?&damage[localCar]:nullptr);
            renderer.SetVertices(lensBase,broken);
            DrawItem lens;
            lens.firstVertex=lensBase;
            lens.vertexCount=uint32_t(broken.size());
            std::copy_n(carMvp,16,lens.mvp);
            items.push_back(lens);
        }
        // GT2's own bodies have no picture of a lit headlamp by day: the glow shows that the lights are on, whatever its setting.
        const bool litLens = litLamps && !assets.UsesGt4(carSlot) && !assets.NightCourse(), lampHalo = (pc::lampGlow || litLens) && hiddenCar!=int(localCar), amber = !replaying && signals.Amber(steps) && hiddenCar!=int(localCar);
        if ((renderer.headlights.lamps[3] && (pc::lampVolume || lampHalo)) || lampHalo || amber) {
            auto vertices=renderer.headlights.lamps[3] ? LampGeometry(renderer.headlights,lampHalo,pc::lampVolume,pc::lampQuality,litLens,fit.lean) : std::vector<SceneVertex>{};
            if (lampHalo && pc::lampGlow) AppendTailGlow(vertices,assets.PlayerTail(carSlot),headlights,race.CarAt(localCar).body.brake > 0);
            if (amber) AppendHazards(vertices,fit,assets.PlayerTail(carSlot));
            constexpr uint32_t first = SceneRenderer::kLampVertexBase;
            static_assert(lensBase + 72 <= SceneAssets::kBackdropVertexBase);
            static_assert(first + kLampVertexBudget <= SceneRenderer::kImportedCourseVertexBase);
            if (!vertices.empty()) {
                renderer.SetVertices(first,vertices);
                DrawItem light;
                light.firstVertex=first;
                light.vertexCount=uint32_t(vertices.size());
                std::copy_n(carMvp,16,light.mvp);
                light.blend=1;
                blended.push_back(light);
            }
        }
        if (const auto fire = hiddenCar == int(localCar) ? std::vector<SceneVertex>{} : exhaustFlame.Geometry(interp ? float(at) : 0.f); !fire.empty()) {
            constexpr uint32_t first = SceneRenderer::kLampVertexBase + kLampVertexBudget;
            static_assert(first + ExhaustFlame::kVertexBudget <= SceneRenderer::kImportedCourseVertexBase);
            renderer.SetVertices(first, fire);
            DrawItem flame;
            flame.firstVertex = first;
            flame.vertexCount = uint32_t(fire.size());
            std::copy_n(carMvp, 16, flame.mvp);
            flame.blend = 1;
            blended.push_back(flame);
        }
        const auto controlsFirst=items.size();
        if (stereoActive && !replaying && (inCockpit || race.HoldFrames()==0))
            window.AppendDrivingVisuals(items,inCockpit ? controlsFrame.data() : nullptr);
        tagSpace(items, worldFirst, kSpaceWorld); // course, cars, mod objects, smoke: the reference space
        tagSpace(blended, worldBlendedFirst, kSpaceWorld);
        // Opaque cabin surfaces occlude the expensive course before it is shaded.
        // Preserve authored ordering for any blended cabin layers.
        if(inCockpit && !std::getenv("GT2_AUDIT_COCKPIT_LAST")) {
            const auto opaqueEnd=std::stable_partition(items.begin()+cockpitFirst,items.begin()+cockpitLast,
                [](const auto& item){return item.blend==kBlendOpaque && !item.clearDepth;});
            std::rotate(items.begin(),items.begin()+cockpitFirst,opaqueEnd);
        }
        if(!inCockpit && controlsFirst<items.size()) {
            const auto opaqueEnd=std::stable_partition(items.begin()+controlsFirst,items.end(),
                [](const auto& item){return item.blend==kBlendOpaque && item.cabinDepth==2 && !item.clearDepth;});
            std::rotate(items.begin(),items.begin()+controlsFirst,opaqueEnd);
        }
        SortModelTransparency(items);
        markPhase("cars");
        if(!std::getenv("GT2_AUDIT_SKY_FIRST"))DeferOpaqueBackdrop(items);
        if(std::getenv("GT2_AUDIT_BACKDROP_ORDER") && OpaqueDrawsAfterBackdrop(items))
            throw std::runtime_error("backdrop regression: opaque world submitted after sky");
        items.insert(items.end(), blended.begin(), blended.end());
        std::copy(assets.SkyColor().begin(), assets.SkyColor().end(), renderer.clearColor);

        std::vector<DrawItem> lateMirrorFrame; // the mirror's 2D chrome: after the scene, so MSAA never covers it
        // The rear-view mirror (0x800294D4, camera + 0x109: the driver view not looking back; not split, game mode != 0,
        // frame-rate mode 0x801D5864 > 1 - 2 in every dumped 30 Hz race): a second view drawn over the scene before the
        // HUD, in the frame's rectangle (100, 20) 120 x 32 (centred like the HUD's centre block), from the camera copy
        // camera::MirrorCamera: the backdrop's two flat colours, the course's mirror copies (chunk + 0x94) nearer than
        // 100 m (0x80020110 with param 1), the cars (0x8001545C with param 1; the followed car stays hidden), the frame.
        if (config.mirror && OverlayHudVisibility().mirror && !config.oldCamera &&
            (!inCockpit || OverlayCockpitSettings(data.modCar ? data.mod.modelId : carId, assets.UsesGt4(carSlot)).mirror || OverlayCockpitSettings(data.modCar ? data.mod.modelId : carId, assets.UsesGt4(carSlot)).sideMirrors) &&
            ((inCockpit && !cam.lookBack) || (!look.Behind() && camera::MirrorShown(cam, data.constants.gameMode, data.constants.step.rate == 60 ? 1 : 2)))) {
            const size_t mirrorFirst = items.size();
            const camera::RaceCamera mirrorCam = camera::MirrorCamera(cam);
            float rect[4] = {0.5f + float(camera::kMirrorRect[0] - 160) / (240.0f * hudAspect), float(camera::kMirrorRect[1]) / 240.0f,
                                   0.5f + float(camera::kMirrorRect[0] + camera::kMirrorRect[2] - 160) / (240.0f * hudAspect),
                                   float(camera::kMirrorRect[1] + camera::kMirrorRect[3]) / 240.0f};
            const bool hudMirror=stereoActive && !inCockpit;
            const std::array<float,4> hudRect{rect[0],rect[1],rect[2],rect[3]};
            if (inCockpit || hudMirror) { rect[0] = rect[1] = 0; rect[2] = rect[3] = 1; }
            float mirrorVp[16];
            // with the high frame rate: the mirror copies of the two steps' cameras, interpolated like the main view
            const camera::CameraProjection mp = cameraInterp ? InterpolatedProjection(camera::MirrorCamera(previous.camera), mirrorCam, at) : camera::ProjectionOf(mirrorCam);
            if (cameraInterp) ClipMatrixOf(mp, float(camera::kMirrorRect[2]) / float(camera::kMirrorRect[3]), 0.1f, mirrorVp);
            else camera::ClipMatrix(mirrorCam, float(camera::kMirrorRect[2]) / float(camera::kMirrorRect[3]), 0.1f, mirrorVp);
            // NDC of the mirror's own window -> the rectangle inside the game window (x' = sx x + ox w, clip space).
            const float sx = rect[2] - rect[0], ox = rect[0] + rect[2] - 1.0f, sy = rect[3] - rect[1], oy = rect[1] + rect[3] - 1.0f;
            for (int col = 0; col < 4; col++) {
                const float w = mirrorVp[col * 4 + 3];
                mirrorVp[col * 4 + 0] = sx * mirrorVp[col * 4 + 0] + ox * w;
                mirrorVp[col * 4 + 1] = sy * mirrorVp[col * 4 + 1] + oy * w;
            }
            // The horizon row: a far point straight ahead of the mirror camera at its own height.
            float hx = mp.forward[0], hz = mp.forward[2];
            const float hl = std::sqrt(hx * hx + hz * hz);
            float horizonY = rect[1] + (rect[3] - rect[1]) * 0.5f;
            if (hl > 1e-6f) {
                hx /= hl;
                hz /= hl;
                const float p[4] = {mp.eye[0] + hx * 10000.0f, mp.eye[1], mp.eye[2] + hz * 10000.0f, 1.0f};
                float clip[4] = {0, 0, 0, 0};
                for (int row = 0; row < 4; row++)
                    for (int col = 0; col < 4; col++) clip[row] += mirrorVp[col * 4 + row] * p[col];
                if (clip[3] > 1e-6f) horizonY = (clip[1] / clip[3] + 1.0f) * 0.5f;
            }
            const float border[2] = {1.0f / (240.0f * hudAspect), 1.0f / 240.0f};
            // The mirror has its own Draw Distance: Original keeps the PS1's ~100 m key cap, Entire course adds every
            // chunk, a metre setting uses the same original chunk distance key as the main view.
            const float mirrorDistance = graphics.mirrorDrawDistance < 0 ? 1e30f : graphics.mirrorDrawDistance > 0 ? float(graphics.mirrorDrawDistance) : 100.0f;
            std::vector<DrawItem> mirrorFrame, mirrorBlended;
            assets.AppendMirrorFrameItems(items, mirrorFrame, rect, horizonY, border, hudMirror ? hudRect.data() : nullptr);
            assets.AppendMirrorTrackItems(items, mirrorBlended, mirrorVp, {mp.eye[0], mp.eye[1], mp.eye[2]}, mirrorCam.chunk,
                                          mirrorDistance, float(graphics.mirrorDrawDistance), rect);
            if (const size_t marks = items.size(); graphics.tyreMarks && marks) {
                AppendTyreMarks(tyreMarks, renderer, items, mirrorVp);
                for (size_t k = marks; k < items.size(); k++) std::copy(rect, rect + 4, items[k].scissor), items[k].mirrorView = items[marks - 1].mirrorView;
            }
            const size_t firstCar = items.size();
            for (size_t i = 0; i < race.CarCount() && i < data.carIds.size(); i++) {
                if (int(i) == hiddenCar) continue;
                if (i == 1 && (race.HasGhost() || race.HasRallyGhost()) && !sim::CarDrawRule(ghostDrawInputs(mirrorCam, true)).drawn) continue; // 0x800140A4 in the mirror's pass
                // 0x800140A4 skips cars beyond 0x63FFFF with ApproxDistance; the same key now follows Mirror Distance.
                const sim::CarPose carPose = race.Pose(i);
                const int32_t carKey = sim::ApproxDistance(
                    int32_t(uint32_t(carPose.worldPosition[0]) - uint32_t(mirrorCam.view.t[0])),
                    int32_t(uint32_t(carPose.worldPosition[1]) - uint32_t(mirrorCam.view.t[1])),
                    int32_t(uint32_t(carPose.worldPosition[2]) - uint32_t(mirrorCam.view.t[2])));
                const int64_t carLimit = graphics.mirrorDrawDistance < 0 ? 0x7FFFFFFF
                                       : int64_t(graphics.mirrorDrawDistance > 0 ? graphics.mirrorDrawDistance : 100) * 65536 - 1;
                if (carKey > carLimit || outsideView(i, mirrorVp)) continue;
                const int slot = i == localCar ? carSlot : assets.UseCar(data.carIds[i], "race:"+std::to_string(i)+":"+data.carIds[i]);
                if (slot < 0) continue;
                float mirrorModel[16], carMirrorMvp[16];
                carModel(i, mirrorModel, slot);
                if (culledCars[i] && (slot != carSlot || hiddenCar == int(localCar)))
                    assets.UpdateCarReflection(slot, mirrorModel, cameraAxes);
                Multiply(mirrorVp, mirrorModel, carMirrorMvp);
                const auto mirrorWheels = wheelModels(i, slot);
                const auto shadow = shadowClip(i, slot, mirrorVp);
                assets.AppendCarItems(items, slot, carMirrorMvp, i < data.paints.size() ? data.paints[i] : 0u, race.CarAt(i).body.brake ? 1u : 0u, true, &mirrorWheels, shadow.data());
            }
            for (size_t k = firstCar; k < items.size(); k++) {
                std::copy(rect, rect + 4, items[k].scissor);
                items[k].mirrorView = 3; // cars keep the reflected winding test and solid coverage
            }
            items.insert(items.end(), mirrorBlended.begin(), mirrorBlended.end());
            if (inCockpit || hudMirror) {
                for (size_t k = mirrorFirst; k < items.size(); ++k) {
                    items[k].space = kSpaceMirrorSource;
                    items[k].clearDepth = 0;
                }
            }
            if (inCockpit) {
                const size_t surfaceFirst = items.size();
                if(OverlayCockpitSettings(data.modCar ? data.mod.modelId : carId, assets.UsesGt4(carSlot)).mirror) cockpit.AppendMirror(items, carMvp, OverlayCockpitSettings(data.modCar ? data.mod.modelId : carId, assets.UsesGt4(carSlot)).mirrorScalePercent*.01f);
                assets.AppendSideMirrorItems(items, carSlot, carMvp, OverlayCockpitSettings(data.modCar ? data.mod.modelId : carId, assets.UsesGt4(carSlot)).sideMirrors);
                const auto authoredMirrorSettings=OverlayCockpitSettings(data.modCar ? data.mod.modelId : carId,assets.UsesGt4(carSlot));
                assets.AppendAuthoredMirrors(items,carSlot,carMvp,authoredMirrorSettings.mirror,authoredMirrorSettings.sideMirrors);
                tagSpace(items, surfaceFirst, kSpaceWorld);
            } else lateMirrorFrame = std::move(mirrorFrame);
        }
        markPhase("mirrors");
        sceneCount = items.size(); // the HUD and the panels below are 2D layers at the window's resolution
        items.insert(items.end(), lateMirrorFrame.begin(), lateMirrorFrame.end()); // 1x mirror chrome

        if (photo.on) { // the picture alone; on the screen also what the pad does
            if (!photo.shoot) {
                const std::string title = photo.wanted || photo.saver.Busy() ? "Saving the picture" : photo.notice ? photo.title : kPhotoMotions[photo.motion].name;
                const std::string detail = !photo.wanted && !photo.saver.Busy() && photo.notice ? photo.detail : "{RS} turn   {LS} move   {RT} {LT} zoom   {A} photo   {X} back";
                if (const std::string text = "photo" + title + detail; text != bannerText) {
                    bannerText = text, bannerVersion++;
                    banner = NoticeBoard(title, detail);
                }
                HudFrame hf;
                hf.banner = &banner, hf.bannerVersion = bannerVersion, hf.bannerAlone = true;
                hud->Build(hf, hudAspect, items);
            }
        } else if (hud && phase != Phase::kPreRace && phase != Phase::kSettings) { // the HUD's inputs: the player's car record and the race shell (race_shell.h)
            const sim::CarBody& body = race.CarAt(localCar).body; // car record + 0x2C
            const sim::RaceShellState& shell = race.Shell().State();
            const sim::PlayerResults& results = shell.results[localCar];
            // The high frame rate: the needles / readouts and the running clock between the two steps (display only).
            const uint32_t clock = interp && previous.clock <= race.RaceClock() ? uint32_t(LerpInt(int32_t(previous.clock), int32_t(race.RaceClock()), at)) : race.RaceClock();
            HudFrame hf;
            hf.gameMode = testRun ? 1 : config.hudMode; // a Test Run: race block + 0xA = 1 (0x80017098; captured: "Lap 1", Record / Best Lap)
            if (raceOptions.license) hf.licenseType = raceOptions.license->Type(); // 0x801C98A2
            hf.licenseByte = licenceIndex;                                          // 0x801D5867: no course map on licences 1..5
            const camera::RaceCamera& replayCamera = raceCamera.Camera();
            const size_t followedCar = std::min<size_t>(replayCamera.target, race.CarCount() - 1); // the followed car's entry (0x8002E818)
            hf.replay = config.replayHud || replaying || data.constants.flag800A951C != 0;
            hf.replayView = (replaying || data.constants.flag800A951C != 0) && !config.replayViewGiven ? replayCamera.replayInfo : config.replayView; // camera + 0x107: Cross / I cycles it in replays
            hf.carName = config.sessionReplay && !config.sessionName.empty() ? config.sessionName
                         : config.replay && followedCar < config.replay->cars.size() ? config.replay->cars[followedCar].name()
                         : flow && flow->licence ? std::string() // a licence car's slot has no name (0x8004C7A0; captured replays show "Replay" alone)
                         : flow && followedCar < flow->carNames.size() ? flow->carNames[followedCar] // the race slot's name (+ 0x90) in the replays of the menus' races
                         : followedCar < data.carIds.size() ? data.carIds[followedCar] // a replay file: the followed slot's name
                                                            : carId;
            // The title's demos and replays from a file know the cars by their id: show the name.
            if (hf.replay && hf.carName.size() == 5) {
                const auto known = replayNames.find(hf.carName);
                hf.carName = known != replayNames.end() ? known->second : (replayNames[hf.carName] = NameOfCarId(vol, hf.carName));
            }
            hf.lapCount = activeOptions.laps;
            hf.lap = body.lap;                           // car + 0x634
            hf.position = int(int8_t(body.racePosition)); // car + 0x77C
            hf.finished = body.finishFlag != 0;          // car + 0x728
            // The interpolated race clock already includes fractional steps and stops during the grid intro.
            hf.totalMs = hf.finished ? results.finishTime : int32_t(clock / 3);
            hf.lapMs = int32_t(clock / 3) - body.lastLineTime; // car + 0x7AC
            if (hf.lapMs < 0) hf.lapMs = int32_t(race.RaceClock() / 3) - body.lastLineTime; // (interpolated) the line was crossed in the last step
            for (int i = 0; i < results.count && i < 10; i++) hf.laps.push_back(results.laps[i].time);
            hf.resultsLapNumber = results.lapNumber;
            hf.bestLapMs = results.count > 0 ? results.best.time : -1;
            hf.bestLapSpeed = results.count > 0 ? results.best.maxSpeed : 0;
            if (online) {
                const auto& r = online->Results()[localCar];
                hf.totalMs = r.finishTime >= 0 ? r.finishTime : int32_t(clock / 3);
                hf.bestLapMs = r.bestLap; hf.bestLapSpeed = 0;
                hf.resultsLapNumber = r.laps;
                hf.laps.clear();
                if (r.lastLap >= 0) hf.laps.push_back(r.lastLap);
                hf.mapHighlight = int(localCar);
            }
            hf.recordMs = shell.courseRecord.time;
            hf.recordSpeed = shell.courseRecord.maxSpeed;
            hf.machineRecord = config.machineRecord; // sub-modes 7..9: 0x8002D20C of the career record's entry 0
            hf.rpm = interp ? LerpInt(previous.rpm, body.engineRpm, at) : body.engineRpm; // car + 0x6D8
            hf.revLimitRpm = body.revLimitRpm;     // car + 0x134
            hf.redlineRpm = body.upshiftRpm;       // car + 0x3C2
            hf.speedReadout = interp ? LerpInt(previous.speedReadout, body.speedReadout, at) : body.speedReadout; // car + 0x6DA
            hf.topKmh = body.topSpeed / 4096.0 * 3.6;
            TakeCarGauges(ownId());
            hf.periodStyle = GaugeStyleOf(ownId(), OverlayCarGauges().kind);
            if (config.fuel && !online) driven = std::max(driven, racedKm()), hf.odometer = config.fuel->km + driven, hf.tampered = config.fuel->tampered;
            if (fuel.measured && fuel.car.capacity > 0) hf.tankShare = fuel.car.litres / fuel.car.capacity;
            { const std::time_t now = std::time(nullptr); const std::tm* t = std::localtime(&now); if (t) hf.hours = t->tm_hour + t->tm_min / 60. + t->tm_sec / 3600.; }
            hf.automatic = !activeOptions.manual;
            hf.gear = body.gear;                   // car + 0x644
            hf.neutral = race.WheelInNeutral(localCar);
            hf.wheelDirectionBlocked = wheelShiftHint.Visible();
            hf.clutchEngaged = body.clutchState == 1; hf.clutchSlips = (body.ecuFlags & sim::kClutchSlips) != 0; // car + 0x645
            hf.turbo = body.boostCap;              // car + 0x154
            hf.boost = interp ? LerpInt(previous.boost, body.intakeLoad, at) : body.intakeLoad; // car + 0x76E
            hf.throttle = interp ? LerpInt(previous.throttle, body.throttle, at) : body.throttle; // car + 0x610
            hf.brake = interp ? LerpInt(previous.brake, body.brake, at) : body.brake;            // car + 0x612
            hf.steerInput = interp ? LerpInt(previous.steerInput, body.steerInput, at) : body.steerInput; // car + 0x768
            hf.handbrake = body.handbrake;         // car + 0x614
            hf.frontSteer = {body.wheels[0].steerAngle, body.wheels[1].steerAngle}; // car + 0x498 / 0x500 (the car record is the body at +0x2C)
            hf.metric = OverlayMetricUnits(config.metric);
            for (size_t i = 0; i < race.CarCount(); i++) { // car + 0x832 / 0x83A: the integer metres of the world position
                const sim::CarPose carPose = interp ? InterpolatedPoseRounded(previous.poses[i], race.Pose(i), at) : race.Pose(i);
                hf.mapCars.push_back({int16_t(carPose.worldPosition[0] >> 16), int16_t(carPose.worldPosition[2] >> 16), true});
            }
            hf.courseMap = !haveOptions || settings->options.courseMap; // Course Map option (career + 0xB1; new game: On)
            hf.startTimer = shell.startTimer;   // 0x800AF224: countdown digits and START / REPLAY (0x8002A19C)
            hf.messageCode = body.messageCode;  // car + 0x790: the warning line (0x8002E204)
            if (raceOptions.license)            // mode 3: the medal times of the record block (0x8002D12C)
                for (uint32_t m = 0; m < 3; m++) hf.medalMs[m] = int32_t(raceOptions.license->MedalTime(m + 1));
            hf.tyrePanel = data.constants.wear.wearLimit != 0 || data.constants.shellControlClass == 2; // 0x8002DE8C's test
            for (size_t w = 0; w < 4; w++) {
                hf.wheelDamage[w] = body.wheels[w].damage;       // wheel + 0x22
                hf.wheelWearStage[w] = body.wheels[w].wearStage; // wheel + 0x3F
            }
            if (body.tyreRubber && !race.HasExternalDynamics()) { // ours: one picture for the temperature and the tread
                hf.tyrePanel = true, hf.tyreFigures = tyreDegrees;
                auto& tyres = hf.tyres.emplace();
                const int32_t limit = data.constants.wear.wearLimit;
                for (uint32_t w = 0; w < 4; w++) {
                    tyres[w].heat = sim::heat::Level(body, w), tyres[w].degrees = int(std::lround(sim::heat::Degrees(body, w)));
                    if (limit > 0) tyres[w].tread -= std::clamp(double(body.wheels[w].wear) / limit, 0.0, 1.0);
                    if (trouble.own && drive.freshTyresKm < 0) tyres[w].tread *= 1 - std::clamp(w < 2 ? trouble.own->chassis.front : trouble.own->chassis.rear, 0.0, 1.0);
                    tyres[w].damage = body.wheels[w].damage / 255.0;
                }
            }
            hf.raceFinished = body.finishFlag != 0 && !(panels && flow); // with the flow: "Finish" of the race-end display 0x8002B170
            // the shell's message block (car record + 0xA8C..0xAA3, 0x8002D664)
            hf.timeInvalid = body.hudInvalid != 0;
            hf.crashKind = body.hudMessageKind;
            hf.captionTimer = body.hudTimer;
            hf.splitTimer = body.hudTimer2;
            hf.crashTimer = body.hudTimer3;
            hf.captionMs = body.hudValue;
            hf.caption = hud->Strings().At(body.hudLabel);
            hf.splitA = uint32_t(body.hudCompare);
            hf.splitB = uint32_t(body.hudGap);
            hf.visibility = OverlayHudVisibility();
            if (!hf.visibility.classicGauges) readMixture(localCar, body, hf, steps);
            if (!replaying) hf.engineLamp = std::max(engine.lamp, trouble.own && std::ranges::any_of(chassis::NotesOf(trouble.own->chassis, trouble.own->kit.diesel), [](const auto& n) { return chassis::CheckEngine(n.kind); }) ? 1 : 0);
            if (localCar < data.params.size() && !race.HasExternalDynamics() && body.finishFlag == 0) {
                const bool player = !replaying && !race.Driven(localCar);
                hf.aids = AidsShown(aidLamps, body, data.params[localCar], player || replaying ? trims.now.off : 0);
            }
            if (engine.tune && (engine.tune->second.modes || engine.tune->second.sets)) { // which map the engine is on
                const int mode = dyno::Trimmed(engine.tune->second, engine.tune->first, trims.now).mode;
                hf.engineMap = 1 + (!engine.tune->second.sets && mode == dyno::kWhole ? int(dyno::kAggressive) : mode);
            }
            if (fuel.on) hf.litres = fuel.car.litres, hf.fuelLow = fuel.dry ? 2 : fuel.low;
            if (fuel.measured && fuel.metered) hf.consumption = fuel.shown, hf.consumption.unit = consumptionUnit, hf.consumption.needle = fuel.dry ? -1 : interp ? fuel.needleWas + (fuel.needle - fuel.needleWas) * at : fuel.needle;
            if (const auto gap = lapDelta.Difference(); gap && !config.contest && !config.licenceLap && !hf.finished && !raceOptions.license && body.finishFlag == 0) hf.timed = true, hf.delta = *gap;
            if (config.duel && config.duel->SinceGreen() < 0) hf.startTimer = -1; // the tree instead of the digits
            const auto screenUnit = [&] { return std::min(1. / 240, double(hudAspect) / 320) * renderer.Extent().height; }; // pixels for a line of the display
            if (phase != Phase::kPaused) switches.Slide(false);
            if (phase == Phase::kPaused && pauseTrims()) { // ours: the D-pad and all it sets
                trims.setup.colour = OverlayGaugeColour(), trims.setup.lights = headlights;
                switches.Slide(trims.paused);
                if (switches.Shown() > 0) {
                    fitPanel();
                    const int style = DecadeStyleOf(ownId()); // the switches are as old as the car
                    SwitchState state = SwitchStateOf(trims.setup, engine.tune ? &*engine.tune : nullptr, trims.now, NextOnPanel(trims.setup, trims.panel, 0), style);
                    state.direct = trims.direct;
                    const bool fresh = switches.Step(state);
                    if (fresh || bannerText != "switches") bannerText = "switches", bannerVersion++;
                    hf.banner = &switches.Picture(), hf.bannerW = SwitchPanel::W, hf.bannerH = SwitchPanel::H;
                    const double left = 1 - switches.Shown();
                    hf.bannerShown = float(1 - left * left);
                } else {
                    if (bannerText != "switches tab") bannerText = "switches tab", bannerVersion++, banner = SwitchPanel::Tab();
                    hf.banner = &banner, hf.bannerW = SwitchPanel::kTabW, hf.bannerH = SwitchPanel::kTabH;
                }
                hf.bannerVersion = bannerVersion, hf.bannerPause = true;
            } else
            if (config.duel && config.duel->SinceGreen() < 60) {
                const quarter::Duel& duel = *config.duel;
                if (const std::string text = "tree" + std::to_string(int(duel.Lights()) * 4 + duel.Red() * 2 + duel.Away(0)); text != bannerText) {
                    bannerText = text, bannerVersion++;
                    std::printf("drag race: step %u, lights %d%s%s\n", unsigned(steps), int(duel.Lights()), duel.Red() ? ", red" : "", duel.Away(0) ? ", away" : "");
                    banner = quarter::DrawTree(duel);
                }
                hf.banner = &banner, hf.bannerVersion = bannerVersion, hf.bannerW = quarter::kTreeW, hf.bannerH = quarter::kTreeH, hf.bannerSide = true;
            } else
            if (config.licenceLap && (!replaying || config.sessionReplay)) { // the gold lap has its board too
                if (const std::string text = config.licenceLap->BoardKey(); text != bannerText) {
                    bannerText = text, bannerVersion++;
                    banner = config.licenceLap->Board();
                }
                hf.banner = &banner, hf.bannerVersion = bannerVersion, hf.bannerTop = true;
                hf.visibility.lap = hf.visibility.records = hf.visibility.messages = false; // one lap, its time is on the board
            } else
            if (config.contest && !replaying) {
                if (const std::string text = config.contest->BoardKey(); text != bannerText) {
                    bannerText = text, bannerVersion++;
                    banner = config.contest->Board();
                }
                hf.banner = &banner, hf.bannerVersion = bannerVersion, hf.bannerTop = true;
                hf.visibility.lap = hf.visibility.records = hf.visibility.messages = false; // laps and their times mean nothing here
            } else
            if (steps < moneyShift.until && !replaying && body.finishFlag == 0) {
                if (const std::string text = std::string(moneyShift.reverse ? "reverse" : "money shift") + (moneyShift.broke ? "" : " prevented " + std::to_string(moneyShift.saved)); text != bannerText) {
                    bannerText = text, bannerVersion++;
                    if (moneyShift.reverse) banner = moneyShift.broke ? WarningBoard("R IS FOR REPAIR", "Gearbox damage 50%. The Workshop rebuilds it") : WarningBoard("R IS NOT FOR RACE", "Don't test your luck");
                    else if (moneyShift.broke) banner = WarningBoard("MONEY SHIFT: GEARBOX WRECKED", "Should have installed the NoShift Downshift Lockout", "Or learn to downshift like a real man");
                    else banner = WarningBoard("MONEY SHIFT PREVENTED", moneyShift.saved == 1 ? "Only one per race" : moneyShift.saved ? "Last time and I mean it" : "Don't test your luck");
                }
                if (moneyShift.broke && !moneyShift.reverse) hf.bannerH = kLongBoardH;
                hf.banner = &banner, hf.bannerVersion = bannerVersion, hf.bannerMiddle = true;
            } else
            if (fuel.on && body.finishFlag == 0 && (fuel.dry || (fuel.warned >= 0 && steps - fuel.warned < 180 && !pit.open))) {
                const double laps = fuel.car.litres / fuelPerKm() / (data.extras.courseLength / 65536.0 / 1000);
                char left[80];
                std::snprintf(left, sizeof left, "%.1f l left, about %.1f laps. ", fuel.car.litres, laps);
                const std::string title = fuel.dry ? "OUT OF FUEL" : "LOW FUEL";
                const std::string detail = fuel.dry ? "The race is over: press Start and choose Exit" : left + std::string(refuels() ? "Come in to the pits" : "Go easy on the throttle");
                if (const std::string text = title + detail; text != bannerText) {
                    bannerText = text, bannerVersion++;
                    banner = NoticeBoard(title, detail);
                }
                hf.banner = &banner, hf.bannerVersion = bannerVersion, hf.bannerHigh = true;
            } else
            if (manifold.Shown() && !replaying && body.finishFlag == 0) { // the laptop of The Fast and the Furious
                if (const std::string text = "manifold"; text != bannerText) {
                    bannerText = text, bannerVersion++;
                    banner = ManifoldBoard();
                }
                hf.banner = &banner, hf.bannerVersion = bannerVersion, hf.bannerW = kManifoldW, hf.bannerH = kManifoldH, hf.bannerColour = ManifoldColour(steps);
            } else
            if (const auto& flags = race.Flags(); !online && !replaying && body.finishFlag == 0 && body.raceState == 0 && (flags.Yellow() || flags.Penalised(localCar))) {
                const bool off = flags.Cause() == int(localCar);
                const std::string title = flags.Penalised(localCar) ? "PASSED UNDER YELLOW" : "YELLOW FLAG";
                const std::string detail = flags.Penalised(localCar) ? "Give the place back to get your power back"
                                           : off                      ? "You are off. The others run on reduced power"
                                           : flags.Holds(localCar)    ? "Accident in " + std::to_string(int(flags.Ahead(localCar) / 20 + 1) * 20) + " m, no overtaking"
                                                                      : "Accident on the track, reduced power";
                if (const std::string text = title + detail; text != bannerText) {
                    bannerText = text, bannerVersion++;
                    banner = FlagBoard(title, detail);
                }
                hf.banner = &banner, hf.bannerVersion = bannerVersion, hf.bannerHigh = true, hf.bannerDark = steps / 12 % 3 == 2;
            } else
            if (pit.open && !replaying && (!pit.working || race.InPitBox(localCar))) { // ours: the crew's orders
                const auto& choice = pit.choices[size_t(pit.chosen)];
                const wear::Wear now = pit.crew->At(pit.km);
                const auto worn = [](const char* part, double v) { return std::string(part) + " " + std::to_string(int(std::lround(v * 100))) + "%   "; };
                std::string title = "PIT STOP     ", detail;
                if (pit.working) title += choice.name + "     " + std::to_string((race.CarAt(localCar).body.penaltyFrames + 29) / 30) + " s";
                else title += (pit.choices.size() > 1 ? "{S} " : "") + choice.name + (fuel.order > .5 ? " + " + std::to_string(int(std::ceil(fuel.order))) + " l" : "") + "     " + std::to_string(stopSeconds(choice)) + " s" + (choice.cost ? "     $" + std::to_string(choice.cost) : "");
                const auto percent = [](double v) { return std::to_string(int(std::lround(v * 100))) + "%"; };
                if (pit.working) detail = pit.crew->Power() > pit.powerBefore ? "Engine power " + percent(pit.powerBefore) + ", then " + percent(pit.crew->Power()) : "Engine power " + percent(pit.crew->Power());
                else detail = "Power " + percent(pit.crew->Power()) + "     Wear:   " + worn("oil", now.oil) + worn("clutch", now.clutch) + (pit.crew->Turbo() ? worn("turbo", now.turbo) : "") + worn("engine", now.engine) + (engine.faults.empty() ? "" : engine.faults[0].label);
                if (const std::string text = title + detail; text != bannerText) {
                    bannerText = text, bannerVersion++;
                    banner = NoticeBoard(title, detail);
                }
                hf.banner = &banner, hf.bannerVersion = bannerVersion;
            } else
            if ((steps < trims.shownUntil || steps < trims.pressUntil) && !replaying && trims.setup.Count() && body.finishFlag == 0) { // ours: what the D-pad sets
                trims.setup.colour = OverlayGaugeColour(), trims.setup.lights = headlights;
                const TrimText text = steps < trims.pressUntil ? trims.press : TrimTextOf(trims.setup, engine.tune ? &*engine.tune : nullptr, trims.now, trims.item);
                const double fine = std::clamp(screenUnit() / 4.6, .5, 1.5);
                if (const std::string key = text.Key() + std::to_string(fine); key != bannerText) {
                    bannerText = key, bannerVersion++;
                    banner = TrimBoard(text, fine);
                }
                hf.bannerFine = float(fine), hf.bannerW = int(std::ceil(gt2view::Hud::kBannerW * fine)), hf.bannerH = int(std::ceil(gt2view::Hud::kBannerH * fine));
                hf.banner = &banner, hf.bannerVersion = bannerVersion;
            } else
            if (steps < trouble.until && !replaying && body.finishFlag == 0) { // ours: a fault on the road
                if (const std::string text = trouble.title + trouble.detail; text != bannerText) {
                    bannerText = text, bannerVersion++;
                    banner = NoticeBoard(trouble.title, trouble.detail);
                }
                hf.banner = &banner, hf.bannerVersion = bannerVersion;
            } else
            if (const int first = engine.faults.empty() ? 0 : 300; steps >= first && steps < first + 150 * int(tyreNotes.size()) && !replaying && !online && body.finishFlag == 0) { // ours: worn tyres and brakes
                const auto& n = tyreNotes[size_t((steps - first) / 150)];
                std::string title = n.title;
                std::ranges::transform(title, title.begin(), [](unsigned char c) { return char(std::toupper(c)); });
                if (title + n.text != bannerText) {
                    bannerText = title + n.text, bannerVersion++;
                    banner = NoticeBoard((chassis::CheckEngine(n.kind) ? "CHECK ENGINE     " : "") + title, n.text);
                }
                hf.banner = &banner, hf.bannerVersion = bannerVersion;
            } else
            if (steps < 300 && !replaying && !config.testDrive && !engine.faults.empty() && body.finishFlag == 0) { // ours: what the lamp is lit for
                const wear::Fault& f = engine.faults[size_t(steps / 150) % engine.faults.size()];
                const std::string title = std::string(f.lamp > 1 ? "STOP ENGINE     " : "CHECK ENGINE     ") + f.name;
                if (title != bannerText) {
                    bannerText = title, bannerVersion++;
                    banner = NoticeBoard(title, f.text);
                }
                hf.banner = &banner, hf.bannerVersion = bannerVersion;
            } else
            // Ours: who drives. Before the start an invitation, later only while the driver is at work.
            if (config.bspec && !online && !replaying && !race.HasExternalDynamics() && body.finishFlag == 0 && (race.Driven(localCar) || race.HoldFrames() > 0)) {
                const bool on = race.Driven(localCar);
                const std::string text = on ? (race.DriftShow(localCar) ? "B-SPEC DRIFT   " : "B-SPEC   ") + config.bspec->about + "   x" + std::to_string(timeScale) : "{View} let your driver race   (" + config.bspec->about + ")";
                if (text != bannerText) {
                    bannerText = text, bannerVersion++;
                    banner = NoticeBoard(text, on ? "{View} take over     {U}time" : "", on);
                }
                hf.banner = &banner, hf.bannerVersion = bannerVersion;
            }
            hud->Build(hf, hudAspect, items);
        }

        // ---- the flow's panels over the scene (a replay without a flow: its pause menu)
        if (phase == Phase::kPreRace || (phase == Phase::kRacing && race.CarAt(localCar).body.finishFlag == 0)) pausePanel.Hide();
        if (panels && (flow || phase == Phase::kPaused)) {
            if (fieldFrame) panels->SoundFrame();
            panels->Clear();
            if (phase != Phase::kPreRace) licenceShown.reset(), eventShown.reset();
            if (phase == Phase::kPreRace && (flow->licenceMenu || flow->eventMenu || flow->machineTest)) {
                items.clear(); // the menus are the race overlay's full screen (0x800479AC clears it): no race scene behind them
                sceneCount = 0;
                renderer.clearColor[0] = renderer.clearColor[1] = renderer.clearColor[2] = 0.0f; // black around the 352 x 480 frame
                // Ours: the licence test's menu as a page like the licence centre's (licence_card.h); its records, BONUS and the like stay the disc's.
                const bool leaving = dynamic_cast<gt2::screens::WaitView*>(menuStack.Top()) != nullptr;
                if (licenceView && !gt2::licence_page::Old() && (leaving || dynamic_cast<gt2::screens::BorrowedView*>(menuStack.Top()))) {
                    licenceLight = leaving ? std::max(0., licenceLight - .08) : LicenceCardFade(*licenceView);
                    LicenceCard card = LicenceCardOf(*licenceView);
                    if (leaving && licenceShown) card = *licenceShown;
                    if (!licenceShown || !(*licenceShown == card)) {
                        const auto pixels = DrawLicenceCard(card);
                        renderer.UploadExternalTexture(gt2view::MovieView::kTexelBase, uint32_t(pixels.size()), pixels.data());
                        licenceShown = std::move(card);
                    }
                    items = PageItems(renderer, float(licenceLight));
                } else if (eventView && flow->eventCard && !OldRaceMenu() && (leaving || dynamic_cast<gt2::screens::BorrowedView*>(menuStack.Top()))) {
                    licenceLight = leaving ? std::max(0., licenceLight - .08) : EventCardFade(*eventView);
                    EventCard card = EventCardOf(*flow->eventCard, *eventView, rivalsChoice() ? cpuLevel : -1);
                    if (leaving && eventShown) card = *eventShown;
                    if (!eventShown || !(*eventShown == card)) {
                        const auto pixels = DrawEventCard(card);
                        renderer.UploadExternalTexture(gt2view::MovieView::kTexelBase, uint32_t(pixels.size()), pixels.data());
                        eventShown = std::move(card);
                    }
                    items = PageItems(renderer, float(licenceLight));
                } else {
                    // 0x800479AC: the view manager's frame (the menu, a leave view, the transitions; the event menu's car 0x80048754).
                    size_t modelAt = 0;
                    std::optional<gt2::screens::PostRaceModel> menuModel;
                    std::vector<MenuPrim> prims = menuStack.Frame(menuAssets(), modelAt, menuModel);
                    const Panels::Screen screen = flow->licenceMenu ? Panels::Screen::kLicence : Panels::Screen::kSettings;
                    // The licence BONUS brings its own car (the licence's GT car); the other views draw the race slot's car.
                    const uint32_t modelCar = menuModel && menuModel->carId ? menuModel->carId : flow->menuCarId;
                    const int modelPaint = menuModel && menuModel->carId ? menuModel->paint : flow->menuCarPaint;
                    if (menuModel && modelCar != 0) panels->FullScreenModel(std::move(prims), screen, modelAt, menuModel, modelCar, modelPaint);
                    else panels->FullScreen(std::move(prims), screen);
                }
            } else if (phase == Phase::kPreRace) {
                Panels::Menu m;
                m.title = flow->title;
                m.lines = flow->info;
                m.items = preRaceItems();
                m.selected = std::min(menuSelected, int(m.items.size()) - 1);
                m.footer = {"Up/Down choose, Enter select"};
                panels->DrawMenu(m, 70);
            } else if (phase == Phase::kSettings) {
                flow->settings->Draw(*panels);
            } else if (photo.on) {
            } else if (phase == Phase::kPaused) {
                if (trims.paused) {} // the panel of switches takes its place
                else if (!PausePanelView::Used(VrMode())) panels->Overlay(gt2::raceui::BuildPauseFrame(panels->OverlayAssets(), pauseMenu)); // 0x80029E80
                else if (pauseMenu.IsOpen()) pausePanel.Append(renderer, items, PausePanelOf(pauseMenu));
            } else if (phase == Phase::kResult) {
                Panels::Menu m;
                m.title = flow->licence ? "Licence Test Result" : "Race Result";
                m.lines = resultLines;
                m.items = {flow->licence ? "Continue" : flow->continueLabel};
                m.selected = 0;
                panels->DrawMenu(m, 150); // below the HUD's lap / record blocks
            } else if (race.CarAt(localCar).body.finishFlag != 0 && !race.RaceTaskOver()) {
                // The race-end display while the shell waits for X (0x8002A700): 0x8002B170 from the HUD.
                auto end = RaceEndOf(race, *flow, activeOptions);
                if (end.timer >= 0xBE) {
                    const auto now = std::chrono::steady_clock::now();
                    if (!resultsStarted) resultsStarted = now;
                    end.resultsPage = unsigned(std::chrono::duration_cast<std::chrono::seconds>(now - *resultsStarted).count() / 6);
                }
                gt2::raceui::RaceEndTable table;
                panels->Overlay(gt2::raceui::BuildRaceEndFrame(panels->OverlayAssets(), end, PausePanelView::Used(VrMode()) ? &table : nullptr));
                if (!table.title.empty()) pausePanel.Append(renderer, items, ResultPanelOf(table));
            }
            panels->Append(hudAspect, items);
        }
        if(online && panels && online->Active() && online->FinishSeconds()) {
            panels->Clear();
            panels->Box(115,48,282,28,0x101010,true);
            panels->TextCentre(256,51,"Race ends in: "+std::to_string(online->FinishSeconds())+" s");
            AppendNetworkPanel(*panels,window,hudAspect,items);
        }
        if(online && panels && emoteWheel) {
            panels->Clear();panels->EmoteWheel(emoteSelected);AppendNetworkPanel(*panels,window,hudAspect,items);
        }
        if (online && panels && (onlineMenu || !online->Active())) {
            panels->Clear();
            if (onlineMenu) {
                Panels::Menu menu; menu.title = confirmDisconnect ? "Disconnect from this room?" : "Multiplayer";
                menu.lines = {"The race continues while this menu is open."};
                menu.items = confirmDisconnect ? std::vector<std::string>{"Stay in room", "Disconnect"} : std::vector<std::string>{"Resume race", "Return to room", "Disconnect..."};
                if(!confirmDisconnect)for(const auto& target:onlineKickTargets)menu.items.push_back("Kick "+target.second);
                menu.selected = onlineMenuSelected; menu.width = 470;
                menu.footer = {NetworkMenuHint(window)}; panels->DrawMenu(menu, 60);
            } else online->DrawPanel(*panels,window);
            AppendNetworkPanel(*panels,window,hudAspect,items);
        }
        if (visualDamageEnabled) // after every slot's call of this frame: a cleared list is pushed exactly once (the repair)
            for (size_t i = 0; i < damagePushed.size(); i++) damagePushed[i] = !damage[i].Empty();
        markPhase("hud-panels");
        if(profilePhases)std::printf("build fit %.3f shadow %.3f ms\n",contactMs,shadowMs);
        // Depth of field: the followed car's drawn centre is the focus; car-attached eyes stay off (distance < 4 m).
        {
            const size_t target = std::min<size_t>(cam.target, race.CarCount() - 1);
            const sim::CarPose focusPose = displayedPose(target);
            float focusModel[16];
            if (interp && !PoseJump(previous.poses[target], focusPose))
                InterpolatedModelMatrix(previous.poses[target], focusPose, at, focusModel);
            else
                ModelMatrix(focusPose, focusModel);
            const Vec3 centre{focusModel[12], focusModel[13], focusModel[14]};
            const float metres = std::sqrt(Dot(eye - centre, eye - centre));
            renderer.SetDepthOfFieldFocus(!stereoActive && metres >= 4.0f ? metres : 0.0f, sceneNear);
        }
        }; // buildFrame

        // The field's frame: the original's presentation (the last step as it is), or with the high frame rate the state of
        // its predicted present time between the last two steps - one step behind, like every fixed-step interpolation.
        auto alphaAt = [&](Clock::time_point t) {
            return std::clamp(std::chrono::duration<double>(t - stepAnchor).count() / stepSeconds, 0.0, 1.0);
        };
        auto seconds = [](double s) { return std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(s)); };
        double fieldAlpha = -1;
        if (config.interpAlpha >= 0) fieldAlpha = config.interpAlpha;
        else if (highRate && phase == Phase::kRacing) fieldAlpha = alphaAt(Clock::now() + seconds(buildEstimate));
        if (!(highRate && window.XrPaced())) buildFrame(fieldAlpha, true);
        if (photo.shoot) { // the frame just built has no writing on it
            renderer.frameTaker = [&](std::vector<uint8_t> rgba, int w, int h) { photo.saver.Save(std::move(rgba), w, h); };
            renderer.Draw(items, "photo", sceneCount);
            renderer.frameTaker = nullptr;
            photo.shoot = false;
            buildFrame(fieldAlpha, false);
        }
        if (!online && !vrStereo && window.KeyPressed(keys::kF8) && gt2::generated::allowed) {
            try {
                CaptureTexturePair([&](const std::string& path) {
                    buildFrame(fieldAlpha, false);
                    renderer.Draw(items, path, sceneCount);
                });
            } catch (const std::exception& e) { std::fprintf(stderr, "F8 comparison: %s\n", e.what()); }
            buildFrame(fieldAlpha, false);
        }


        {
            const auto telemetry = race.Telemetry(localCar);
            const bool activePedals = phase == Phase::kRacing && !replaying && (!online || online->Active()) && config.triggerPedals && AdaptivePedalStrength() > 0;
            const int strength = AdaptivePedalStrength();
            // A firmer brake as pressure rises; light accelerator resistance rises with engine speed.
            const int accelerator = activePedals ? std::max(1, (2 + std::clamp(int(telemetry.rpm) / 3000, 0, 2)) * strength / 100) : 0;
            const int brake = activePedals ? std::max(1, (3 + std::clamp(int(telemetry.brake) * 3 / 4096, 0, 3)) * strength / 100) : 0;
            window.Input().SetPedalResistance(uint8_t(accelerator), uint8_t(brake));
        }

        if (flow && phase != loggedPhase) { // the flow's screens with the window's field (for scripted runs)
            static const char* const kPhase[] = {"pre-race panel", "machine settings", "racing", "pause panel", "result panel"};
            std::printf("race f%d: %s\n", window.Field(), kPhase[int(phase)]);
            loggedPhase = phase;
        }
        if (flow && !finishLogged && race.CarAt(localCar).body.finishFlag != 0 && phase == Phase::kRacing) {
            std::printf("race f%d: the player finished (the shell waits for X / Enter to end the race task)\n", window.Field());
            finishLogged = true;
        }
        const bool capture = !config.shotPath.empty() && frame == config.shotFrames;
        if (!highRate) {
            // VR without pacing (--xr-deterministic, --shot): one compositor frame per field. The rig runs inside
            // that frame, so the list has to be built again - the field's build above is the mono one.
            if (vrStereo && window.WillPresent(capture ? config.shotPath : std::string())) {
                window.BeginPresent();
                if (beginStereo(fieldAlpha)) buildFrame(fieldAlpha, false);
            }
            window.EndFrame(items, capture ? config.shotPath : std::string(), std::chrono::nanoseconds(16'666'667), sceneCount);
            stereoActive = false;
            if (!config.frameLog.empty()) frameLog.Presented(false, fieldAlpha, steps);
        } else if (window.XrPaced()) {
            // VR (docs/research/vr_port_plan.md): the compositor's frames are the clock. One frame per display
            // period, each built AFTER xrWaitFrame for the time the runtime will show it (predictedDisplayTime), until
            // a frame reaches past the next field's time - which is 72 / 90 frames per second from 60 fields per second
            // with none of the compositor's periods skipped, while the simulation keeps the original's 30 Hz steps.
            window.SkipFrame(std::chrono::nanoseconds(16'666'667), std::chrono::nanoseconds(66'666'667)); // catch up to 4 fields
            const bool racing = phase == Phase::kRacing && !(replaying && replayOver());
            const bool presented = PresentXrField(window.NextField(), window.DisplayTime(), [&](bool between) {
                const auto simulatedThrough = window.DisplayTime();
                window.BeginPresent(); // blocks until the runtime wants the next frame
                if (window.Closed()) return window.NextField();

                const auto display = window.DisplayTime();
                double a = fieldAlpha;
                // The field loop has advanced to the previous XR deadline. At half
                // refresh the new deadline can already be past the next physics
                // tick. Sample on the simulated timeline to avoid clamping.
                if (racing) a = alphaAt(warpPacing() && simulatedThrough>=stepAnchor ? simulatedThrough : display);
                // The rig needs this frame's predicted display time, so it runs after BeginPresent and before the
                // build; no redundant mono frame is constructed for this XR field.
                beginStereo(a);
                buildFrame(a, !between); // field side effects once; pose/geometry for every XR frame
                const auto presentStart = Clock::now();
                window.FinishPresent(items, sceneCount);
                stereoActive = false;
                const auto after = Clock::now();
                frameLog.Presented(between, a, steps, lastBuildMs,
                                   std::chrono::duration<double, std::milli>(after - presentStart).count(), renderer.GpuMilliseconds());
                if (!presentModeLogged) {
                    std::printf("render: OpenXR display-time pacing (no 60 Hz sleep), MSAA %ux\n", renderer.EffectiveMsaa());
                    presentModeLogged = true;
                }
                return display;
            });
            if (!presented) buildFrame(fieldAlpha, true); // field side effects still run exactly once during catch-up
        } else {
            // The display frame rate: the field (input, script, logic: 60 Hz) only advances; the frames are presented at
            // their own cadence, each drawing the state of the time it reaches the screen between the last two steps:
            // - vsync (FIFO): Vulkan synchronizes display; the refresh period paces CPU submissions.
            // - no vsync: at the cap's period (sleeping), or as fast as frames are built without a cap.
            window.SkipFrame(std::chrono::nanoseconds(16'666'667), std::chrono::nanoseconds(66'666'667)); // catch up to 4 fields
            const bool racing = phase == Phase::kRacing && !(replaying && replayOver());
            const auto capPeriod = graphics.frameCap > 0 ? std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(1.0 / graphics.frameCap))
                                                         : Clock::duration::zero();
            const int presentMode = int(renderer.PresentMode()); // VkPresentModeKHR: 2 FIFO, 3 FIFO_RELAXED
            Clock::time_point vblank;
            Clock::duration refresh{};
            const bool vsyncPaced = (presentMode == 2 || presentMode == 3) && window.VBlankTiming(vblank, refresh);
            const auto presentPeriod = vsyncPaced ? std::max(refresh, capPeriod) : capPeriod;
            bool fresh = true; // `items` = the field's own frame (fieldAlpha, built for its present right away)
            for (;;) {
                const auto t = Clock::now();
                Clock::time_point slot = std::max(t, nextPresent);
                const bool rebuild = racing && (!fresh || slot > t);
                if (!DesktopFrameDue(t, window.NextField(), nextPresent, fresh)) break;
                double a = fieldAlpha;
                const auto buildStart = rebuild ? std::max(Clock::now(), slot - seconds(buildEstimate)) : Clock::now();
                window.SleepUntil(buildStart);
                if (rebuild) {
                    a = alphaAt(std::max(slot, buildStart + seconds(buildEstimate))); // the state of the time it is presented
                    buildFrame(a, false);
                    // a hitch (page-in, a first-use pipeline) must not stop the in-between frames: at most a third of a field
                    const double built = std::min(std::chrono::duration<double>(Clock::now() - buildStart).count(), 0.0055);
                    buildEstimate = built > buildEstimate ? built : buildEstimate * 0.9 + built * 0.1;
                }
                window.SleepUntil(slot);
                const auto presentStart = Clock::now();
                window.Present(items, sceneCount);
                const auto after = Clock::now();
                frameLog.Presented(!fresh, a, steps, lastBuildMs,
                                   std::chrono::duration<double, std::milli>(after - presentStart).count(), renderer.GpuMilliseconds());
                // the cap's cadence: a slot delayed by the field's work is made up by the next one; no catch-up bursts beyond that
                nextPresent = NextDesktopPresent(slot, after, presentPeriod);
                fresh = false;
                if (!presentModeLogged) {
                    static const char* const kModes[] = {"IMMEDIATE", "MAILBOX", "FIFO (vsync)", "FIFO_RELAXED"};
                    const int m = int(renderer.PresentMode());
                    std::printf("render: present mode %s, MSAA %ux\n", m >= 0 && m < 4 ? kModes[m] : "other", renderer.EffectiveMsaa());
                    presentModeLogged = true;
                }
                if (!racing) break; // nothing moves: one frame per field
            }
            window.SleepUntil(window.NextField());
            frameLog.Field(steps);
        }
        LoadingDone();
        if (online) online->SceneLoaded();
        if (config.exitFade) {
            shownItems = items;
            shownScene = sceneCount;
        }
        if (capture) {
            std::printf("wrote %s after %d steps:\n", config.shotPath.c_str(), steps);
            PrintTelemetry(race, localCar, steps);
            const camera::RaceCamera& c = raceCamera.Camera(); // compare with the original's camera object (0x801FF97C + 0xB8)
            std::printf("camera: position %u%s, eye (%d %d %d), H %d, car (%d %d %d)\n", unsigned(c.position), c.lookBack ? " back" : "", c.view.t[0], c.view.t[1],
                        c.view.t[2], int(c.H), race.Pose(localCar).worldPosition[0], race.Pose(localCar).worldPosition[1], race.Pose(localCar).worldPosition[2]);
            result.exit = RaceExit::kShot;
            break;
        }

        if (frame % 30 == 0) {
            const sim::CarTelemetry t = race.Telemetry(localCar);
            const sim::CarBody& body = race.CarAt(localCar).body;
            const int lap = body.lap - ((body.flags78D & 2) ? 1 : 0);
            const uint32_t hold = race.HoldFrames();
            char state[64];
            if (phase == Phase::kPreRace || phase == Phase::kSettings) std::snprintf(state, sizeof(state), "pre-race");
            else if (hold != 0) std::snprintf(state, sizeof(state), "start in %u", (hold + 59) / 60);
            else if (body.finishFlag != 0) std::snprintf(state, sizeof(state), "FINISHED P%u", t.racePosition);
            else std::snprintf(state, sizeof(state), "lap %d/%u P%u", lap < 1 ? 1 : lap, activeOptions.laps, t.racePosition);
            char title[240];
            if (!highRate) {
                std::snprintf(title, sizeof(title), "gt2game - %s - %s - %.0f km/h - %d rpm - gear %u - %s - last lap %s - %s", trackName.c_str(), carId.c_str(),
                              t.forwardSpeed / 4096.0 * 3.6, t.rpm, t.gear, state, ShellLog::Time(PlayerLastLap(race)).c_str(), ShellLog::Time(int32_t(race.RaceClock() / 3)).c_str());
            } else { // the display frame rate: SetWindowText waits for the compositor (~20 ms) - only when the lap / position changes
                std::snprintf(title, sizeof(title), "gt2game - %s - %s - %s - last lap %s", trackName.c_str(), carId.c_str(), state,
                              ShellLog::Time(PlayerLastLap(race)).c_str());
            }
            if (windowTitle != title) {
                windowTitle = title;
                window.SetTitle(title);
            }
        }
    }
    result.steps = std::max(result.steps, steps);
    if (flow && flow->callerHandlesResults && nativeRaceUsed && !replaying && replayDriver.stream.Frames()) {
        ReplayStream recorded = replayDriver.stream;
        recorded.End(false);
        result.sessionReplay = {recorded.Bytes(), physics};
    }
    writeReplay(); // --replay-out when the race was left before the recorder's end
    if (exitFade && !shownItems.empty()) PlayTitleExitFade(window, shownItems, shownScene); // the scene's resources still alive
    window.SetDrivingActive(false);
    window.SetOnlineEmotes(false);
    window.BlockMenuInputUntilRelease();
    keepLog();
    return result;
}

} // namespace gt2game

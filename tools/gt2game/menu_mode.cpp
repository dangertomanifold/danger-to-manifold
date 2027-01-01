#include "period_cars.h"
#include "gt2export/rim_paint.h"
#include "cockpit_filter_shortcut.h"
// gt2game --menu: the GT-mode menus (src/game/menu, gt2view/menu_view). See menu_mode.h.
#include "menu_mode.h"
#include "name_logo.h"
#include "dyno_screen.h"
#include "game/career/special_events.h"
#include "banger_screen.h"
#include "game/career/car_history.h"
#include "game/career/achievements.h"
#include "driver_choice.h"
#include "empty_garage.h"
#include "retired_cars_page.h"
#include "parts_page.h"
#include "grip_test.h"
#include "gt4_track_menu.h"
#include "parts_screen.h"
#include "save_page.h"
#include "setup_screen.h"
#include "car_sheet_screen.h"
#include "quarter_mile.h"
#include "racing_licence.h"
#include "two_players.h"
#include "adverts_screen.h"
#include "game/career/adverts.h"
#include "showroom_screen.h"
#include "body_screen.h"
#include "wheel_screen.h"
#include "gt2view/cockpit_badge.h"
#include "pc_overlay.h"

#include "platform/os/keys.h"
#include "platform/os/paths.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>

#include "game/audio/menu_audio.h"
#include "game/audio/race_audio.h"
#include "game/career/results.h"
#include "game/menu/menu_runtime.h"
#include "game/shell/title_options.h"
#include "game_window.h"
#include "gt2export/png_writer.h"
#include "gt2formats/engine_extras.h"
#include "gt2formats/backyard_mods.h"
#include "gt2formats/styling.h"
#include "gt2formats/car_info.h"
#include "gt2formats/gt_menu.h"
#include "gt2formats/gt_menu_images.h"
#include "gt2formats/licence_pages.h"
#include "dialog_page.h"
#include "race_board.h"
#include "gt2formats/overlay_data.h"
#include "gt2formats/png_reader.h"
#include "gt2vfs/disc_image.h"
#include "gt2vfs/gtfs.h"
#include "gt2view/menu_view.h"
#include "gt2view/scene_renderer.h"
#include "graphics_options.h"
#include "panel.h"
#include "turbo_fit.h"

using namespace gt2;
using gt2game::GameWindow;

namespace {

uint32_t KeyBit(int key) {
    switch (key) {
    case gt2::keys::kUp: return menu::pad::kUp;
    case gt2::keys::kDown: return menu::pad::kDown;
    case gt2::keys::kLeft: return menu::pad::kLeft;
    case gt2::keys::kRight: return menu::pad::kRight;
    // The original's logical bits (0x800A6F3C): choose = cross 0x200 / circle 0x800, back = triangle 0x100 /
    // square 0x400. Enter = cross, Space = circle (the other choose: 0x95 / 0x96 step -1), Backspace / Esc = back
    // (triangle), Delete = square (scripts).
    case gt2::keys::kReturn: return menu::pad::kCross;
    case gt2::keys::kSpace: return menu::pad::kCircle;
    case gt2::keys::kBack:
    case gt2::keys::kEscape: return menu::pad::kTriangle;
    case gt2::keys::kDelete: return menu::pad::kSquare;
    case 'S': return menu::pad::kStart;
    case 'Q': case gt2::keys::kPageUp: return menu::pad::kPrevious; // the pad's L1 and R1 come as Q and W (game_window.cpp)
    case 'W': case 'E': case gt2::keys::kPageDown: return menu::pad::kNext;
    default: return 0;
    }
}

uint32_t HeldKeys(const GameWindow& w) {
    uint32_t bits = 0;
    for (int k : {gt2::keys::kUp, gt2::keys::kDown, gt2::keys::kLeft, gt2::keys::kRight, gt2::keys::kReturn, gt2::keys::kSpace, gt2::keys::kBack, gt2::keys::kEscape, gt2::keys::kDelete, int('S'), int('Q'), int('W')})
        if (w.Held(k)) bits |= KeyBit(k);
    return bits;
}

// Our Vulkan frame (a PNG of a 512 x 480 square-pixel window) against a gt2play --prims VRAM dump: 5-bit channels,
// ours | original | differences.
void CompareShot(const std::string& shot, const std::string& capture) {
    const PngImage ours = ReadPngFile(shot);
    std::FILE* f = std::fopen(capture.c_str(), "rb");
    if (!f) throw std::runtime_error("cannot read " + capture);
    std::vector<uint16_t> vram(1024 * 512);
    const size_t n = std::fread(vram.data(), 2, vram.size(), f);
    std::fclose(f);
    if (n != vram.size()) throw std::runtime_error(capture + ": not a 1024 x 512 VRAM dump");
    if (ours.width != MenuCanvas::kWidth || ours.height != MenuCanvas::kHeight) {
        std::printf("compare: the shot is %d x %d (needs --window 512x480 --menu-square)\n", ours.width, ours.height);
        return;
    }
    const int W = MenuCanvas::kWidth, H = MenuCanvas::kHeight;
    std::vector<uint8_t> side(size_t(W) * 3 * H * 4, 255);
    size_t diff = 0;
    int minX = W, minY = H, maxX = -1, maxY = -1;
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            const uint8_t* o = &ours.rgba[(size_t(y) * W + x) * 4];
            const uint16_t c = vram[size_t(y) * 1024 + size_t(x)];
            const int cr = c & 31, cg = (c >> 5) & 31, cb = (c >> 10) & 31;
            const bool d = (o[0] >> 3) != cr || (o[1] >> 3) != cg || (o[2] >> 3) != cb;
            if (d) {
                diff++;
                minX = std::min(minX, x), minY = std::min(minY, y), maxX = std::max(maxX, x), maxY = std::max(maxY, y);
            }
            uint8_t* a = &side[(size_t(y) * W * 3 + size_t(x)) * 4];
            std::memcpy(a, o, 3);
            uint8_t* b = &side[(size_t(y) * W * 3 + size_t(W + x)) * 4];
            b[0] = uint8_t(cr << 3), b[1] = uint8_t(cg << 3), b[2] = uint8_t(cb << 3);
            uint8_t* e = &side[(size_t(y) * W * 3 + size_t(2 * W + x)) * 4];
            const uint8_t grey = uint8_t((b[0] + b[1] + b[2]) / 12);
            e[0] = d ? 255 : grey, e[1] = d ? 0 : grey, e[2] = d ? 0 : grey;
        }
    std::printf("compare %s vs %s: %zu differing pixels", shot.c_str(), capture.c_str(), diff);
    if (diff) std::printf(" (box %d,%d - %d,%d)", minX, minY, maxX, maxY);
    std::printf("\n");
    std::filesystem::path sidePath = shot;
    sidePath.replace_filename(sidePath.stem().string() + "_side.png");
    WritePngRgba(sidePath.string(), W * 3, H, side);
    std::printf("wrote %s (ours | original | differences)\n", sidePath.string().c_str());
}

} // namespace

// `again`: another game has been loaded from the map, everything about the old one is to be built anew.
static int RunMenus(GameWindow& window, const DiscImage& disc, const GtfsVolume& vol, career::CareerSave& save, const MenuModeOptions& options, const MenuRaceHook& race, bool& again) {
    // The card the career goes back into on F5 (--save-out .mcd over the card it came from keeps the card's other files).
    std::vector<uint8_t> inputCard;
    if (!options.careerPath.empty()) {
        std::vector<uint8_t> bytes = career::ReadFileBytes(options.careerPath);
        if (bytes.size() >= 128 * 1024 && bytes[0] == 'M' && bytes[1] == 'C') inputCard = std::move(bytes);
    }
    const menu::MenuData data = menu::MenuData::Load(disc, vol);
    const auto newGameDefaults = career::ReadNewGameDefaults(disc);
    const MenuPages pages = MenuPages::Load(vol);
    const MenuAssets assets = MenuAssets::Load(disc, vol, "usa", &pages);
    menu::CareerMenuActions actions(save.state, data);
    std::string pendingRace;
    int pendingPath = 0;
    bool exitRequested = false;
    actions.onRace = [&](const std::string& name, int path) {
        pendingRace = name;
        pendingPath = path;
        std::printf("menu: race %s requested (0x801EF5F5 = %d)\n", name.c_str(), path);
    };
    actions.onExit = [&] { exitRequested = true; };
    std::string cappedRace; // ours: over the power limit, the player is asked whether the ECU is to hold the car down
    int cappedAt = 0;
    actions.onPowerCap = [&](const std::string& name, int limit) { cappedRace = name, cappedAt = limit; };
    bool dynoRequested = false;
    int32_t dynoMarked = 0; // garage cars seen by the dyno
    career::MarkGarageForDyno(save.state.garage, data.career.tables);
    static bool testCarGiven = false; // once a start: the menus come back here after every race
    if (const char* test = std::getenv("GT2_TEST_TURBO"); test && *test == '1' && !std::exchange(testCarGiven, true) && career::GiveWornTurbo(save.state.garage, save.state.record.days, data.career))
        std::printf("menu: a car with a dying turbo for a test\n");
    gt2game::LearnPeriods(data.career, pages);
    int32_t garageCount = save.state.garage.count;
    actions.onDyno = [&] { dynoRequested = true; };
    int showroomRequested = -1; // 0 the GT4 cars, 1 our own
    std::optional<MenuPages::Dealer> dealerRequested;
    std::map<std::string, gt2game::ShowroomPlace> dealerPlaces;
    actions.onDealer = [&](uint32_t page) { return (dealerRequested = pages.DealerOf(page)).has_value(); };
    gt2game::ShowroomPlace showroomPlaces[2];
    actions.onShowroom = [&](bool own) {
        if (!own && pages.ShowroomCars().empty()) return false;
        showroomRequested = !own ? 0 : pages.ShowroomOwnBrand().empty() ? 2 : 1; // 2 = no cars of our own: the garage is empty
        return true;
    };
    bool advertsRequested = false;
    actions.onAdverts = [&] { return advertsRequested = !pages.ShowroomCars().empty(); };
    actions.onCircuits = [&] { // runs as a race: the menus come back to this page
        if (!race || !gt2game::HasGt4TrackMenu((gt4ModelSetRoot / "gt4-tracks").string())) return false;
        pendingRace = gt2game::kGt4CircuitsRace;
        pendingPath = 0;
        return true;
    };
    actions.onBangers = [&] { // likewise; its courses are the disc's
        if (!race) return false;
        pendingRace = gt2game::kBangerRace, pendingPath = 0;
        return true;
    };
    actions.hasCourse = [](const std::string& track) { return gt2game::HasGt4Course((gt4ModelSetRoot / "gt4-tracks").string(), track); };
    actions.onQuarterMile = [&] { // a race of its own, then this map again
        if (!race) return false;
        pendingRace = gt2game::kQuarterMileRace, pendingPath = 0;
        return true;
    };
    actions.onRacingLicence = [&] {
        if (!race) return false;
        pendingRace = gt2game::kRacingLicenceRace, pendingPath = 3; // needs no car of the player's
        return true;
    };
    actions.onTwoPlayers = [&] { // likewise
        if (!race) return false;
        pendingRace = gt2game::kTwoPlayersRace, pendingPath = 0;
        return true;
    };
    bool wheelsRequested = false, rimsRequested = false;
    actions.onWheels = [&] { return wheelsRequested = gt2game::HasWheelShop(vol); };
    actions.onRims = [&] { return rimsRequested = gt2game::HasWheelShop(vol); };
    bool gameMenuRequested = false, achievementsRequested = false, unitsRequested = false;
    actions.onAchievements = [&] { return achievementsRequested = true; };
    actions.onUnits = [&] { return unitsRequested = true; };
    int featsRest = 0;
    actions.onGameMenu = [&] { return gameMenuRequested = window.NativeMenuEnabled(); };
    std::optional<bool> cardRequested; // true = load
    actions.onCard = [&](bool load) {
        cardRequested = load;
        return true;
    };
    constexpr int kNoParts = -2;
    std::unique_ptr<gt2game::GripPad> gripPad; // the parts shop's test pad, loaded with the first part looked at
    bool gripFailed = false;
    const auto onPad = [&](const CarConfig& config, bool tuned) {
        if (gripFailed) return gt2game::GripFigures{};
        try {
            if (!gripPad) gripPad = std::make_unique<gt2game::GripPad>(disc, vol, data.career.tables);
            return gripPad->Of(config, tuned);
        } catch (const std::exception& e) { // the pages do without the figures
            std::printf("test pad: %s\n", e.what());
            gripPad.reset(), gripFailed = true;
            return gt2game::GripFigures{};
        }
    };
    int partsRequested = kNoParts; // -1 = all of them
    actions.onParts = [&](int kind) {
        if (kind >= 0 && !(kind & menu::MenuActions::kTuningShop) && !pages.PartTextOf(career::GarageCarAt(save.state.garage, save.state.garage.currentCar).carId, kind)) return false;
        partsRequested = kind < 0 ? kind : kind & 0xFF;
        return true;
    };
    int setupRequested = -1; // a garage car
    actions.onSetup = [&](int index) {
        setupRequested = index;
        return true;
    };
    int backyardRequested = -1; // a garage car
    actions.onBackyard = [&](int index) {
        backyardRequested = index;
        return true;
    };
    bool scannerRequested = false;
    actions.onScanner = [&](int index) {
        backyardRequested = index, scannerRequested = true;
        return true;
    };
    int sheetRequested = -1; // a garage car
    actions.onCarSheet = [&](int index) {
        sheetRequested = index;
        return true;
    };
    actions.onNotAvailable = [](const std::string& what) { std::printf("menu: not available: %s\n", what.c_str()); };
    // Sound: the menu effects (0x80060840) and the SEQG menu music of the pages' flags (game/audio/menu_audio.h). The
    // device is closed while a race has its own (one output at a time) and opened again afterwards.
    std::unique_ptr<audio::MenuAudio> menuAudio;
    std::FILE* audioEvents = nullptr;
    auto openMenuAudio = [&](bool record) {
        if (!options.sound) return;
        try {
            menuAudio = std::make_unique<audio::MenuAudio>();
            menuAudio->Load(vol, LoadExeImage(disc), LoadOverlayImage(disc, 4));
            menuAudio->SetMusicVolume(uint8_t(shell::OptionValue(save.state, shell::kMusicVolume)));
            menuAudio->SetEffectsVolume(uint8_t(shell::OptionValue(save.state, shell::kSfxVolume)));
            menuAudio->SetReverbEnabled(options.reverb);
            std::string error;
            if (record && !options.recordAudio.empty()) {
                if (!menuAudio->RecordTo(options.recordAudio)) std::printf("menu sound: cannot record to %s\n", options.recordAudio.c_str());
                const std::string eventsPath = options.recordAudio + ".events.txt"; // effects, track starts, sequence notes per frame
                audioEvents = std::fopen(eventsPath.c_str(), "w");
                if (audioEvents) menuAudio->SetEventLog(audioEvents);
            }
            if (!menuAudio->OpenDevice(error,window.Pacing() && !gt2game::VrDeterministic())) std::printf("menu sound: no device (%s), running silently\n", error.c_str());
        } catch (const std::exception& e) {
            std::printf("menu sound: %s - running silently\n", e.what());
            menuAudio.reset();
        }
    };
    openMenuAudio(true);
    actions.onSound = [&](int id) {
        if (menuAudio) {
            // 0x80060840 plays the effects at the options' volume (0x801C9994, career + 0xB4).
            menuAudio->SetEffectsVolume(uint8_t(shell::OptionValue(save.state, shell::kSfxVolume)));
            menuAudio->Sound(id);
        }
    };
    actions.onMusic = [&](int track) {
        std::printf("menu: music track %d\n", track);
        if (menuAudio) {
            // 0x800228D4 reads the options' music volume (0x801C9993, career + 0xB3) at every track start.
            menuAudio->SetMusicVolume(uint8_t(shell::OptionValue(save.state, shell::kMusicVolume)));
            menuAudio->RequestMusic(track);
        }
    };
    actions.onShowCar = [](const menu::ShowCarRequest& r) {
        std::printf("menu: show car %s paint %d (garage %d)\n", UnpackCarId(r.modelId).c_str(), r.paintIndex, r.garageIndex);
    };
    menu::MenuRuntime runtime(pages, data, actions);
    runtime.AttachLists(menu::MakeCareerPopupList(MenuListKind::kGarage, assets, data, actions),
                        menu::MakeCareerPopupList(MenuListKind::kUsedCars, assets, data, actions));
    runtime.Start(options.startPage);

    gt2view::SceneRenderer& renderer = window.Renderer();
    renderer.SetOptions(gt2game::RenderOptionsOf(gt2game::CurrentGraphics()));
    renderer.SetDepthOfFieldFocus(0.0f, 0.0f); // no followed car in the menus
    renderer.clearColor[0] = renderer.clearColor[1] = renderer.clearColor[2] = 0.0f;
    gt2view::MenuView view(renderer);
    view.SetPainted(!ui::Old());
    auto carView = std::make_unique<gt2view::MenuCarView>(renderer, vol);
    std::unique_ptr<gt2game::Panels> panels;
    std::unique_ptr<gt2game::RaceBoard> raceBoard;
    uint32_t logoModel = 0; // the car whose name logo is in the VRAM (0 = none)
    // Fitted wheels of the shown car (game/menu/menu_car.h): the carwheel/ table of the boot (0x8001194C) and what the view
    // shows now (model, wheel word, preview dish), set again when any of them changes.
    const GuestImage wheelExe = LoadExeImage(disc);
    const menu::MenuWheelFiles wheelFiles = menu::LoadMenuWheelFiles(vol, wheelExe);
    struct ShownWheels { uint32_t model = 0, word = 0; int dish = -1; bool valid = false; } shownWheels;
    uint32_t shownLook = 0; // the shown car is loaded with its carbon bonnet
    // Comparisons with gt2play captures use the rules of the interpreter's GPU that made them (polygons / lines).
    const MenuCanvas::Rules rules = options.compare.empty() ? MenuCanvas::Rules::kPs1 : MenuCanvas::Rules::kInterpreter;
    view.SetRasterRules(rules);

    uint32_t uploadedPage = 0xFFFFFFFFu;
    uint32_t previousHeld = 0;
    int repeatTimer = 0;
    int lastShot = 0;
    for (const auto& s : options.shots) lastShot = std::max(lastShot, s.first);
    lastShot = std::max(lastShot, window.LastShotField());
    const auto fieldTime = std::chrono::nanoseconds(16'683'333); // the menus run one view update per field (NTSC 59.94 Hz)
    window.ResetPacing();
    for (;;) {
        gt2game::SetSimulationCheatContext(&save, &data.career, options.saveOut, &newGameDefaults, &vol);
        const bool keepRunning = window.BeginFrame();
        gt2game::SetSimulationCheatContext(nullptr, nullptr);
        // Leave all menu/garage caches behind. The title owns this same live save.
        if (gt2game::TakeCampaignChangeRequest()) break;
        if (!keepRunning) break;
        if(gt2game::CockpitFilterPressed(window.PadPressed(input::ps1::kL3) ? input::ps1::kL3 : 0, window.Pad().buttons)) runtime.ToggleCockpitFilter();
        const int field = window.Field();
        // Pad: keyboard / script (held + presses since the last field; directions auto-repeat - our choice: after 20
        // fields, every 5).
        menu::PadState pad;
        const uint32_t held = HeldKeys(window);
        uint32_t pressedKeys = 0;
        for (int k : window.PressedKeys()) pressedKeys |= KeyBit(k);
        pad.held = held;
        pad.pressed = (held & ~previousHeld) | pressedKeys;
        const uint32_t dirs = held & (menu::pad::kUp | menu::pad::kDown | menu::pad::kLeft | menu::pad::kRight);
        if (dirs && dirs == (previousHeld & dirs)) {
            if (++repeatTimer >= 20 && (repeatTimer - 20) % 5 == 0) pad.repeat = dirs;
        } else {
            repeatTimer = 0;
        }
        previousHeld = held;
        if (window.Pressed(gt2::keys::kF5)) { // ours: write the career now
            if (options.saveOut.empty()) {
                std::printf("menu: F5 - no --save-out file given, the career is not written\n");
            } else {
                career::SaveCareer(options.saveOut, save, inputCard);
                const career::CareerSave reread = career::LoadCareer(options.saveOut);
                const bool same = gt2::career::CareerStatesEqual(reread.state, save.state);
                std::printf("menu: F5 - career written to %s: CRC %s, reloaded state %s\n", options.saveOut.c_str(), reread.CrcOk() ? "ok" : "MISMATCH", same ? "identical" : "DIFFERS");
            }
        }

        { // the bar at the foot goes on beside the 4:3 frame, up to a 16:9 picture's edge
            float sx = 1, sy = 1;
            gt2view::MenuView::FrameScale(renderer.AspectRatio(), options.squarePixels, sx, sy);
            runtime.textRight = std::min(585, int(256 + 256 / sx) - (sx < 1 ? 12 : 6));
        }
        runtime.Update(pad);
        if (save.state.garage.count != dynoMarked) {
            dynoMarked = save.state.garage.count;
            for (int32_t i = garageCount; i < dynoMarked; i++) { // a new car's history starts here
                career::GarageCar& car = career::GarageCarAt(save.state.garage, i);
                career::history::Entry arrived;
                arrived.kind = career::history::Entry::kArrived, arrived.day = save.state.record.days, arrived.value = car.value;
                if (career::history::Of(car).empty()) career::history::Add(car, arrived);
            }
            garageCount = dynoMarked;
            career::MarkGarageForDyno(save.state.garage, data.career.tables);
        }
        if (menuAudio) menuAudio->Frame(); // the view update's sound part: music start countdown, sequencer tick
        for (const std::string& line : runtime.log) std::printf("menu f%d: %s\n", field, line.c_str());
        runtime.log.clear();
        if (!cappedRace.empty()) {
            const std::string name = std::exchange(cappedRace, {});
            const career::GarageCar& strong = career::GarageCarAt(save.state.garage, save.state.garage.currentCar);
            const CarInfoRecord* info = data.career.cars.Find(strong.modelId);
            const bool capped = gt2game::AskPowerCap(window, info ? info->Shown() : UnpackCarId(strong.modelId), strong.powerFlags & 0x3FFF, cappedAt, PowerCapEcuOf(data.career.tables, strong.config),
                                                     [&] { if (menuAudio) menuAudio->Frame(); });
            if (window.Closed()) break;
            if (capped) { // RunMenuRace caps the car: it finds it over the limit as well
                pendingRace = name, pendingPath = 2;
            } else { // the page owned GPU storage, so the menu's is loaded again, as after the parts shop
                uploadedPage = 0xFFFFFFFFu;
                logoModel = 0;
                shownWheels = ShownWheels{};
                carView = std::make_unique<gt2view::MenuCarView>(renderer, vol);
                view.InvalidateCache();
                previousHeld = 0, repeatTimer = 0;
                window.SetTitle("gt2game - GT mode");
                continue;
            }
        }
        if (const auto& g = save.state.garage; (dynoRequested || (!pendingRace.empty() && pendingPath != 3 && pendingRace != gt2game::kTwoPlayersRace)) && g.currentCar >= 0 && wear::NoStart(wear::Of(career::GarageCarAt(g, g.currentCar).config))) {
            dynoRequested = false, pendingRace.clear(); // ours: a car for spares or repair stays where it is
            const CarInfoRecord* info = data.career.cars.Find(career::GarageCarAt(g, g.currentCar).modelId);
            gt2game::TellNoStart(window, info ? info->Shown() : "Your car", [&] { if (menuAudio) menuAudio->Frame(); });
            if (window.Closed()) break;
            uploadedPage = 0xFFFFFFFFu; // the page owned GPU storage, as above
            logoModel = 0;
            shownWheels = ShownWheels{};
            carView = std::make_unique<gt2view::MenuCarView>(renderer, vol);
            view.InvalidateCache();
            previousHeld = 0, repeatTimer = 0;
            window.SetTitle("gt2game - GT mode");
            continue;
        }
        if (!pendingRace.empty()) {
            const std::string name = pendingRace;
            pendingRace.clear();
            const uint32_t page = runtime.PageId();
            if (menuAudio) menuAudio->StopMusic(); // 0x80018FF0: the menus are left
            menuAudio.reset();                     // the race opens its own output
            bool ran = false;
            if (race) {
                if (!panels) panels = std::make_unique<gt2game::Panels>(renderer, disc, vol);
                try {
                    ran = race(save, name, pendingPath, &window, panels.get());
                } catch (const std::exception& e) {
                    std::printf("menu: race %s failed: %s\n", name.c_str(), e.what());
                }
            }
            if (!race) std::printf("menu: event start not wired yet (%s)\n", name.c_str());
            else if (!ran) std::printf("menu: the race path did not run %s (see above)\n", name.c_str());
            if (window.Closed()) break;
            // Back in the menus: the GT-mode entry returns to the page the race was started from (0x801EF5F8). The
            // race used the renderer's VRAM rows and vertex ranges: the page, the logo and the 3D car are loaded again.
            openMenuAudio(false); // before Start: it re-requests the page's track for the new output (0x8001D118)
            runtime.Start(page);
            uploadedPage = 0xFFFFFFFFu;
            logoModel = 0;
            shownWheels = ShownWheels{};
            carView = std::make_unique<gt2view::MenuCarView>(renderer, vol);
            view.InvalidateCache(); // the race's card screens uploaded their own 2D layer
            renderer.clearColor[0] = renderer.clearColor[1] = renderer.clearColor[2] = 0.0f;
            window.SetTitle("gt2game - GT mode");
            window.ResetPacing();
            continue;
        }
        if (dynoRequested) {
            dynoRequested = false;
            const uint32_t page = runtime.PageId();
            const career::GarageCar& tuned = career::GarageCarAt(save.state.garage, save.state.garage.currentCar);
            carView = std::make_unique<gt2view::MenuCarView>(renderer, vol);
            carView->Use(tuned.modelId, true, gt2::LookOf(data.career.tables, tuned.config));
            carView->SetStance(gt2::CarStanceOf(data.career.tables, tuned.config));
            const uint32_t wheelWord = tuned.config.word00;
            if (rims::Dressed(wheelWord)) carView->SetWheels(nullptr, rims::Ours(wheelWord) ? int(menu::MenuWheelDish(wheelExe, int(wheelWord >> 8 & 3))) : -1, wheelWord);
            if (const int file = menu::MenuWheelFile(wheelFiles, wheelWord); file >= 0) {
                try {
                    const menu::MenuWheelTexture wheel = menu::LoadMenuWheelTexture(vol, wheelFiles.paths[size_t(file)]);
                    carView->SetWheels(&wheel, rims::Ours(wheelWord) ? int(menu::MenuWheelDish(wheelExe, int(wheelWord >> 8 & 3))) : -1, wheelWord);
                } catch (const std::exception& e) {
                    std::printf("dyno: wheels: %s\n", e.what());
                }
            }
            int paint = 0;
            if (const CarInfoRecord* info = data.career.cars.Find(tuned.modelId))
                paint = int(info->ShownPaint(tuned.paint));
            if (menuAudio) menuAudio->StopMusic();
            menuAudio.reset(); // one output at a time: the dyno has the car's own engine instead of the music
            std::unique_ptr<audio::RaceAudio> engine;
            if (options.sound) {
                try {
                    CarConfig config = tuned.config;
                    (void)BuildCarParams(vol, data.career.tables, config); // writes the sound fields
                    audio::CarSoundSetup setup;
                    setup.controlClass = 2, setup.diesel = dyno::Diesel(tuned.carId);
                    setup.turboFit = gt2game::TurboFitOf(data.career.tables, tuned.config);
                    setup.kit = gt2game::EngineKitOf(data.career.tables, tuned.config);
                    setup.computed = gt2game::ComputedCarOf(data.career.tables, ParseUniStrDb(vol.Read(RegionalDataPath(vol, "carparam/usa_unistrdb.dat", "carparam/eng_unistrdb.dat"))), config, true);
                    gt2game::FitCarburettors(setup, data.career.tables, config);
                    setup.soundId = extras::SoundIdOf(data.career.tables, config), setup.exhaustByte = backyard::ExhaustSound(config), setup.turbo = (config.flags & 2) != 0;
                    engine = std::make_unique<audio::RaceAudio>();
                    engine->Load(vol, LoadExeImage(disc), LoadOverlayImage(disc, kRaceOverlayIndex), std::span(&setup, 1));
                    engine->SetEngineMode(gt2game::engineAudioMode == audio::RaceAudio::kComputedEngines ? gt2game::engineAudioMode : 0); // the dyno plays the car's own otherwise
                    engine->SetLevels({gt2game::engineVolume, gt2game::spoolVolume, gt2game::blowOffVolume});
                    engine->SetMasterVolume(uint8_t(shell::OptionValue(save.state, shell::kSfxVolume)));
                    engine->SetReverbEnabled(options.reverb);
                    std::string error;
                    if (!engine->OpenDevice(error)) std::printf("dyno: no sound device (%s)\n", error.c_str());
                } catch (const std::exception& e) {
                    std::printf("dyno: sound: %s - running silently\n", e.what());
                    engine.reset();
                }
            }
            gt2game::RunDyno(window, save.state, data.career, *carView, paint, engine.get(), [&, id = tuned.carId](int kind) {
                const auto* text = pages.PartTextOf(id, kind);
                return text ? text->name : gt2game::CommonPartName(kind);
            });
            engine.reset();
            if (window.Closed()) break;
            openMenuAudio(false); // before Start, as after a race
            // The page owned GPU storage, so the menu's is loaded again.
            runtime.Start(page);
            uploadedPage = 0xFFFFFFFFu;
            logoModel = 0;
            shownWheels = ShownWheels{};
            carView = std::make_unique<gt2view::MenuCarView>(renderer, vol);
            view.InvalidateCache();
            previousHeld = 0, repeatTimer = 0;
            window.SetTitle("gt2game - GT mode");
            window.ResetPacing();
            continue;
        }
        if (showroomRequested >= 0 || dealerRequested || advertsRequested) { // as the parts shop
            const bool own = showroomRequested == 1, emptyGarage = showroomRequested == 2;
            showroomRequested = -1;
            if (emptyGarage) gt2game::ShowEmptyGarage(window);
            else if (advertsRequested) gt2game::RunAdverts(window, save.state, data.career, pages, vol, {[&] { if (menuAudio) menuAudio->Frame(); }, actions.onSound}, [&](const career::Advert& advert) {
                if (!race) return false;
                if (menuAudio) menuAudio->StopMusic();
                menuAudio.reset(); // the drive opens its own output
                if (!panels) panels = std::make_unique<gt2game::Panels>(renderer, disc, vol);
                bool whole = false;
                gt2game::testDriveCar = &advert;
                try {
                    whole = race(save, gt2game::kTestDriveRace, 0, &window, panels.get());
                } catch (const std::exception& e) {
                    std::printf("test drive: %s\n", e.what());
                }
                gt2game::testDriveCar = nullptr;
                if (window.Closed()) return false;
                openMenuAudio(false), runtime.Start(runtime.PageId());
                window.SetTitle("Used cars"), window.ResetPacing();
                return whole;
            });
            else gt2game::RunShowroom(window, save.state, data.career, pages, vol, own, dealerRequested ? &*dealerRequested : nullptr, dealerRequested ? dealerPlaces[dealerRequested->name + (dealerRequested->used ? " used" : dealerRequested->special ? " special" : "")] : showroomPlaces[own], {[&] { if (menuAudio) menuAudio->Frame(); }, actions.onSound});
            dealerRequested.reset(), advertsRequested = false;
            if (window.Closed()) break;
            uploadedPage = 0xFFFFFFFFu;
            logoModel = 0;
            shownWheels = ShownWheels{};
            carView = std::make_unique<gt2view::MenuCarView>(renderer, vol);
            view.InvalidateCache();
            previousHeld = 0, repeatTimer = 0;
            window.SetTitle("gt2game - GT mode");
            continue;
        }
        if (featsRest-- <= 0) { // what stands in the garage and the licences count too
            featsRest = 60;
            std::vector<std::string> makes;
            int stage = 0;
            for (int i = 0; i < save.state.garage.count; i++) {
                const auto& car = career::GarageCarAt(save.state.garage, i);
                if (const auto* info = data.career.cars.Find(car.carId)) makes.push_back(info->name.substr(0, info->name.find(' ')));
                if (!career::feats::Has(career::feats::kBigTurbo)) try { stage = std::max(stage, DynoPartsOf(data.career.tables, car.config).turboStage); } catch (const std::exception&) {}
            }
            career::feats::Garage(save.state, makes, stage);
        }
        if (achievementsRequested || unitsRequested) { // as the parts shop
            const gt2game::PartsShopSound sound{[&] { if (menuAudio) menuAudio->Frame(); }, actions.onSound};
            if (std::exchange(unitsRequested, false)) gt2game::RunUnits(window, sound);
            if (std::exchange(achievementsRequested, false)) gt2game::RunAchievements(window, save.state, sound);
            if (window.Closed()) break;
            uploadedPage = 0xFFFFFFFFu;
            logoModel = 0;
            shownWheels = ShownWheels{};
            carView = std::make_unique<gt2view::MenuCarView>(renderer, vol);
            view.InvalidateCache();
            previousHeld = 0, repeatTimer = 0;
            window.SetTitle("gt2game - GT mode");
            continue;
        }
        if (std::exchange(gameMenuRequested, false)) {
            window.OpenNativeMenu();
            if (window.Closed()) break;
            previousHeld = 0, repeatTimer = 0;
            continue;
        }
        if (cardRequested) { // as the parts shop
            const bool load = *cardRequested;
            cardRequested.reset();
            again = gt2game::RunSaveQuestion(window, save, save.state, options.saveOut.empty() ? options.careerPath : options.saveOut, load, {[&] { if (menuAudio) menuAudio->Frame(); }, actions.onSound});
            if (window.Closed() || again) break;
            uploadedPage = 0xFFFFFFFFu;
            logoModel = 0;
            shownWheels = ShownWheels{};
            carView = std::make_unique<gt2view::MenuCarView>(renderer, vol);
            view.InvalidateCache();
            previousHeld = 0, repeatTimer = 0;
            window.SetTitle("gt2game - GT mode");
            continue;
        }
        if (wheelsRequested || rimsRequested) { // as the parts shop
            const bool rims = std::exchange(rimsRequested, false);
            wheelsRequested = false;
            const gt2game::PartsShopSound sounds{[&] { if (menuAudio) menuAudio->Frame(); }, actions.onSound};
            if (rims) gt2game::RunWheelShop(window, save.state, data.career, vol, wheelExe, sounds);
            else gt2game::RunBodyShop(window, save.state, data.career, pages, vol, wheelExe, sounds);
            if (window.Closed()) break;
            uploadedPage = 0xFFFFFFFFu;
            logoModel = 0;
            shownWheels = ShownWheels{};
            carView = std::make_unique<gt2view::MenuCarView>(renderer, vol);
            view.InvalidateCache();
            previousHeld = 0, repeatTimer = 0;
            window.SetTitle("gt2game - GT mode");
            continue;
        }
        if (partsRequested != kNoParts) { // the menu waits on the page the part was chosen from, its music goes on
            const int kind = partsRequested;
            partsRequested = kNoParts;
            if (kind == menu::MenuActions::kService) gt2game::RunWorkshop(window, save.state, data.career, save.state.garage.currentCar, {[&] { if (menuAudio) menuAudio->Frame(); }, actions.onSound});
            else gt2game::RunPartsShop(window, save.state, data.career, pages, vol, kind, {[&] { if (menuAudio) menuAudio->Frame(); }, actions.onSound}, onPad);
            if (window.Closed()) break;
            uploadedPage = 0xFFFFFFFFu;
            logoModel = 0;
            shownWheels = ShownWheels{};
            carView = std::make_unique<gt2view::MenuCarView>(renderer, vol);
            view.InvalidateCache();
            previousHeld = 0, repeatTimer = 0;
            window.SetTitle("gt2game - GT mode");
            continue;
        }
        if (setupRequested >= 0) { // the garage car's page waits, its music goes on
            const int index = setupRequested;
            setupRequested = -1;
            gt2game::RunCarSetup(window, save.state, data.career, pages, vol, wheelExe, index, {[&] { if (menuAudio) menuAudio->Frame(); }, actions.onSound}, [&](const CarConfig& config) {
                gt2game::SetupFigures figures{onPad(config, false)};
                if (figures.pad.measured) figures.top = gripPad->TopSpeed(config);
                return figures;
            });
            if (window.Closed()) break;
            runtime.RefreshCar(); // its new stance
            uploadedPage = 0xFFFFFFFFu;
            logoModel = 0;
            shownWheels = ShownWheels{};
            carView = std::make_unique<gt2view::MenuCarView>(renderer, vol);
            view.InvalidateCache();
            previousHeld = 0, repeatTimer = 0;
            window.SetTitle("gt2game - GT mode");
            continue;
        }
        if (backyardRequested >= 0) { // as its settings
            const int index = backyardRequested;
            backyardRequested = -1;
            if (std::exchange(scannerRequested, false)) gt2game::RunWorkshop(window, save.state, data.career, index, {[&] { if (menuAudio) menuAudio->Frame(); }, actions.onSound}, true);
            else gt2game::RunBackyard(window, save.state, data.career, index, {[&] { if (menuAudio) menuAudio->Frame(); }, actions.onSound});
            if (window.Closed()) break;
            runtime.RefreshCar(); // its new stance
            uploadedPage = 0xFFFFFFFFu;
            logoModel = 0;
            shownWheels = ShownWheels{};
            carView = std::make_unique<gt2view::MenuCarView>(renderer, vol);
            view.InvalidateCache();
            previousHeld = 0, repeatTimer = 0;
            window.SetTitle("gt2game - GT mode");
            continue;
        }
        if (sheetRequested >= 0) { // as its settings
            const int index = sheetRequested;
            sheetRequested = -1;
            gt2game::RunCarSheet(window, save.state, data.career, pages, vol, wheelExe, index, {[&] { if (menuAudio) menuAudio->Frame(); }, actions.onSound});
            if (window.Closed()) break;
            uploadedPage = 0xFFFFFFFFu;
            logoModel = 0;
            shownWheels = ShownWheels{};
            carView = std::make_unique<gt2view::MenuCarView>(renderer, vol);
            view.InvalidateCache();
            previousHeld = 0, repeatTimer = 0;
            window.SetTitle("gt2game - GT mode");
            continue;
        }
        if (exitRequested) {
            std::printf("menu: exit GT mode (to the title)\n");
            break;
        }
        // The shown car (0x8001AC20): its model for the 3D view, its name logo into the VRAM (576, 164..).
        const menu::CarView& car = runtime.Car();
        bool vramDirty = runtime.PageId() != uploadedPage;
        if (car.shown && car.modelId != logoModel) {
            logoModel = car.modelId;
            std::optional<menu::MenuCarLogo> logo;
            try {
                logo = menu::LoadMenuCarLogo(vol, car.modelId);
                if (!logo) logo = gt2game::NameLogo(gt2game::LogoName(pages, data.career.cars, car.modelId)); // GT4's cars and our own
            } catch (const std::exception& e) {
                std::printf("menu: logo of %s: %s\n", UnpackCarId(car.modelId).c_str(), e.what());
            }
            runtime.SetCarLogo(std::move(logo));
            carView->Use(car.modelId, true, shownLook = car.look);
            shownWheels = ShownWheels{};
            vramDirty = true;
        }
        if (car.shown && car.look != shownLook) carView->Use(car.modelId, true, shownLook = car.look), shownWheels = ShownWheels{};
        if (car.shown) carView->SetStance(car.stance);
        if (car.shown) { // 0x8001AC20 (garage car: CarConfig +0x00, default dish) / 0x8001AEF8 (shop preview: dish of the colour)
            const int dish = car.wheelPreview ? int(menu::MenuWheelDish(wheelExe, car.wheelColour)) : rims::Ours(car.wheelId) ? int(menu::MenuWheelDish(wheelExe, int(car.wheelId >> 8 & 3))) : -1;
            if (!shownWheels.valid || shownWheels.model != car.modelId || shownWheels.word != car.wheelId || shownWheels.dish != dish) {
                shownWheels = ShownWheels{car.modelId, car.wheelId, dish, true};
                const int file = menu::MenuWheelFile(wheelFiles, car.wheelId);
                std::optional<menu::MenuWheelTexture> wheel;
                if (file >= 0) {
                    try {
                        wheel = menu::LoadMenuWheelTexture(vol, wheelFiles.paths[size_t(file)]);
                    } catch (const std::exception& e) {
                        std::printf("menu: wheels %s: %s\n", wheelFiles.paths[size_t(file)].c_str(), e.what());
                    }
                    std::printf("menu: wheels 0x%08X -> %s, dish %d\n", car.wheelId, wheelFiles.paths[size_t(file)].c_str(), dish);
                }
                carView->SetWheels(wheel ? &*wheel : nullptr, dish, car.wheelId);
            }
        }
        if (vramDirty) {
            MenuVram vram;
            ComposeMenuVram(assets, runtime.Page(), vram);
            if (!ui::Old()) PaintMenuVram(assets, vram);
            if (runtime.CarLogo()) menu::UploadMenuCarLogo(vram, *runtime.CarLogo());
            view.UploadVram(vram);
            uploadedPage = runtime.PageId();
        }
        MenuRenderState renderState = runtime.RenderState(assets);
        const city_map::Image* dialog = gt2game::dialog_page::Picture(runtime.Page());
        renderState.ownPicture = dialog;
        MenuFrame frame = BuildMenuFrame(assets, runtime.Page(), renderState);
        if (dialog) frame.board = dialog, frame.cityMap = gt2game::dialog_page::kNumber + int(runtime.PageId());
        if (runtime.Page().raceBoard) { // ours: the races to choose from
            bool gateOpen = true;
            for (const MenuItem& it : runtime.Page().items) if (it.Has(menu_item_flag::kLicenceGated)) gateOpen = licence_page::Held(renderState.licences, it.Byte4A() == 1 ? 0 : 1);
            if (!raceBoard) raceBoard = std::make_unique<gt2game::RaceBoard>(vol, pages, assets, data);
            frame.board = &raceBoard->Picture(runtime.Page(), runtime.CursorState().item, [&](const std::string& event) {
                uint32_t message = 0;
                if (career::SpecialEventOf(event) || event.starts_with("banger-")) // ours
                    return gt2game::RaceStanding{career::SpecialBest(event), actions.EntryCheck(event, message)};
                return gt2game::RaceStanding{renderState.eventResult(event), actions.EntryCheck(event, message)};
            }, gateOpen);
            frame.cityMap = raceBoard->Number();
        }
        // Type 0x0A (0x8001A8A4): the car view in the item's rectangle - the floor disc (2D, exact GTE path) and the
        // 3D car, drawn between the text OT and the late OT (MenuFrame::layer3dAt).
        const MenuItem* viewport = nullptr;
        for (const MenuItem& it : runtime.Page().items)
            if (it.Type() == 0x0A) viewport = &it;
        std::function<void(std::vector<gt2view::DrawItem>&)> layer3d;
        if (viewport && car.shown) {
            const menu::MenuCarProjection floorView = menu::MenuCarProject(*viewport, runtime.Camera(), false);
            const std::vector<MenuPrim> floor = menu::MenuCarFloor(floorView, runtime.Camera());
            frame.prims.insert(frame.prims.begin() + std::ptrdiff_t(frame.layer3dAt), floor.begin(), floor.end());
            frame.layer3dAt += floor.size();
            const menu::MenuCarProjection carProjection = menu::MenuCarProject(*viewport, runtime.Camera(), true);
            const int paint = car.paintIndex;
            gt2view::MenuCarView* cv = carView.get();
            layer3d = [&renderer, &options, cv, carProjection, paint](std::vector<gt2view::DrawItem>& out) {
                cv->Append(out, carProjection, paint, renderer.AspectRatio(), options.squarePixels);
            };
        }
        const bool ownPage=runtime.Page().nativePanel; // the showroom's view is lower: the labels go to its corner, off the car
        if(viewport && car.shown)gt2view::AppendCockpitBadge(frame.prims,carView->HasNativeInterior(),viewport->x0+(ownPage?160:8),viewport->y0+(ownPage?4:44));
        std::vector<gt2view::DrawItem> items;
        view.Build(frame, renderer.AspectRatio(), items, options.squarePixels, layer3d);
        if ((frame.cityMap == 1 || frame.cityMap == 2) && options.compare.empty() && window.NativeMenuEnabled()) gt2game::AppendMenuHint(renderer, items);
        std::string shotPath, comparePath;
        for (size_t k = 0; k < options.shots.size(); k++)
            if (options.shots[k].first == field) {
                shotPath = options.shots[k].second;
                if (k < options.compare.size()) comparePath = options.compare[k];
            }
        window.EndFrame(items, shotPath, fieldTime);
        if (!shotPath.empty()) {
            std::printf("menu f%d: page 0x%X, cursor (%d,%d) item %d, popup %d, car %s paint %d yaw %d pitch %d -> %s\n", field, runtime.PageId(), runtime.CursorState().x,
                        runtime.CursorState().y, runtime.CursorState().item, runtime.PopupMode(), car.shown ? UnpackCarId(car.modelId).c_str() : "-", car.paintIndex,
                        runtime.Camera().yaw, runtime.Camera().pitch, shotPath.c_str());
            std::printf("menu f%d: %zu primitives, 3D layer at %zu%s\n", field, frame.prims.size(), frame.layer3dAt, layer3d ? " (car view)" : "");
            if (!comparePath.empty()) {
                CompareShot(shotPath, comparePath);
                // The same primitives through the software canvas (gt2formats): separates state from GPU differences.
                MenuVram vram;
                ComposeMenuVram(assets, runtime.Page(), vram);
                if (runtime.CarLogo()) menu::UploadMenuCarLogo(vram, *runtime.CarLogo());
                MenuCanvas canvas;
                canvas.rules = rules;
                for (const MenuPrim& p : frame.prims) canvas.Draw(vram, p);
                std::filesystem::path canvasPath = shotPath;
                canvasPath.replace_filename(canvasPath.stem().string() + "_canvas.png");
                WritePngRgba(canvasPath.string(), MenuCanvas::kWidth, MenuCanvas::kHeight, canvas.Rgba());
                CompareShot(canvasPath.string(), comparePath);
            }
        }
        if (options.endAfterShots && lastShot > 0 && field >= lastShot && options.quitAfter == 0 && field >= window.ScriptEnd()) break;
        if (options.quitAfter > 0 && field + 1 >= options.quitAfter) break;
    }
    menuAudio.reset(); // closes the device (and the recording)
    if (audioEvents) std::fclose(audioEvents);
    std::printf("menu: day %u, money %d, %d car(s), current %d\n", save.state.record.days, save.state.garage.money, save.state.garage.count, save.state.garage.currentCar);
    return 0;
}

int RunMenuSession(GameWindow& window, const DiscImage& disc, const GtfsVolume& vol, career::CareerSave& save, const MenuModeOptions& options, const MenuRaceHook& race) {
    MenuModeOptions next = options;
    for (;;) {
        TakeBackRetiredCars(window, save.state, options.saveOut.empty() ? options.careerPath : options.saveOut, [&](uint32_t id) {
            static const CarInfoDirectory names = CarInfoDirectory::Load(vol);
            const auto* info = names.FindBase(id);
            return info ? info->Shown() : UnpackCarId(id);
        });
        if (window.Closed()) return 0;
        bool again = false;
        const int rc = RunMenus(window, disc, vol, save, next, race, again);
        if (!again || window.Closed()) return rc;
        next.startPage = 0; // the map
    }
}

int RunMenuMode(const DiscImage& disc, const GtfsVolume& vol, const MenuModeOptions& options, const MenuRaceHook& race) {
    // The career: a save / card image, or the new game of 0x800104A0.
    career::CareerSave save;
    if (!options.careerPath.empty()) {
        save = career::LoadCareer(options.careerPath);
        std::printf("career %s: CRC %s, day %u, money %d, %d car(s)\n", options.careerPath.c_str(), save.CrcOk() ? "ok" : "MISMATCH", save.state.record.days,
                    save.state.garage.money, save.state.garage.count);
    } else {
        save.state = career::NewCareer(career::ReadNewGameDefaults(disc));
        career::ApplyStartCredits(save.state);
        save.header = career::BuildSaveHeader(LoadExeImage(disc));
        std::printf("career: new game (day %u, money %d)\n", save.state.record.days, save.state.garage.money);
    }
    int rc = 0;
    {
        GameWindow window("gt2game - GT mode", options.windowWidth, options.windowHeight);
        window.SetPacing(options.pacing);
        if (!options.script.empty()) window.AddScript(options.script);
        for (const auto& s : options.anyShots) window.AddShot(s.first, s.second);
        rc = RunMenuSession(window, disc, vol, save, options, race);
    }
    if (!options.saveOut.empty()) {
        std::vector<uint8_t> inputCard;
        if (!options.careerPath.empty()) {
            std::vector<uint8_t> bytes = career::ReadFileBytes(options.careerPath);
            if (bytes.size() >= 128 * 1024 && bytes[0] == 'M' && bytes[1] == 'C') inputCard = std::move(bytes);
        }
        career::SaveCareer(options.saveOut, save, inputCard);
        const career::CareerSave reread = career::LoadCareer(options.saveOut);
        const bool same = gt2::career::CareerStatesEqual(reread.state, save.state);
        std::printf("career written to %s: CRC %s, reloaded state %s\n", options.saveOut.c_str(), reread.CrcOk() ? "ok" : "MISMATCH", same ? "identical" : "DIFFERS");
    }
    return rc;
}

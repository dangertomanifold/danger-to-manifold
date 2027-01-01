// The Game Menu (F10, L3 + R3) on a monitor: sections at the left, their options with one plain sentence each, and the frozen
// picture of the race at the right, drawn again with every change. It edits the same variables and writes the same file as
// ShowSettingsMenu, which stays for the headset (and for GT2_OLD_F10=1). Included by pc_overlay.cpp.
namespace f10 {
using page::Canvas;
using page::Rgb;
using page::Grey;
namespace font = page::font;
#include "settings_words.inl"

enum class When { kLive, kResume, kRace, kLaunch, kNow }; // when a change is seen
struct Option {
    std::string name, help;
    std::vector<std::string> labels;       // the values; empty: something to press
    std::vector<std::string> each;         // what each value means, shown for the chosen one under `help`; an empty one says nothing
    std::function<int()> get;
    std::function<void(int)> set;
    int usual = -1;                        // the value of a fresh installation, -1 = has none
    When when = When::kResume;
    bool slider = false;
    std::string locked;                    // why it cannot be changed now
    std::function<std::string()> press;    // what the line at the foot says afterwards
    int opens = -1;                        // a list behind it
    std::function<void(int)> step;         // changes by itself (the race's own list of physics)
    std::string value;                     // ... and what it shows
    int hud = -1;                          // its part of the picture of the screen
    bool heading = false;                  // a title between the options
    bool confirm = false;
    bool Free() const { return !heading && locked.empty(); }
};
enum Section { kResume, kGraphics, kRace, kSound, kScreen, kView, kControls, kGame, kCheats, kQuit, kSections, kButtons = kSections, kKeys, kTextures, kDownload, kCatalogue, kLeaveGame, kImport };
constexpr const char* kNames[] = {"Resume", "Graphics", "Race", "Sound", "Screen", "Driver's view", "Controls", "Cars and game", "Cheats", "Quit",
                                  "Pad buttons", "Keyboard", "HD textures", "Download", "Pick a car", "Change game", "Add a disc"};
constexpr const char* kSays[] = {"Back to the game, exactly where you left it.", "How the game looks and how smoothly it runs.", "Rivals, laps, physics and what can go wrong.",
                                 "Engines, turbos and music.", "What is shown on the screen while you drive, and in which units.", "The seat, the mirrors and the cameras.",
                                 "Pad, keyboard and wheel.", "Your saves, the discs and the extra packs.", "For playing around. None of it is needed.", "Close the game."};

constexpr const char* kOurPhysics = "Our own physics for your car: natural grip, and slides you hold on the throttle. Best for most players.";
constexpr const char* kGt2Physics = "The original game's physics: the car grips, then lets go at once. For those who want it as in 1999.";
constexpr const char* kGt4Physics = "The PlayStation 2 physics, for you and the rivals. An experiment that needs the GT4 data.";
constexpr const char* kHybridPhysics = "Cars from GT4 drive on its physics, cars from GT2 on the original one. An experiment.";

struct Menu {
    GameWindow& window;
    const std::vector<gt2view::DrawItem>& last;
    size_t scene;
    int section = kResume, sub = -1, row = 0, top = 0, backRow = 0;
    bool inside = false, done = false, armed = false; // armed: the next press does it
    int capture = -1;                                 // the keyboard action that waits for its key
    std::string said;                                 // the answer to the last press
    std::vector<Option> options;
    int held = 0;

    int List() const { return sub >= 0 ? sub : section; }

    // ---- the options
    static std::vector<std::string> Steps(int from, int to, int by, const char* unit) {
        std::vector<std::string> out;
        for (int v = from; v <= to; v += by) out.push_back(std::to_string(v) + unit);
        return out;
    }
    Option& Add(std::string name, std::string help) { return options.emplace_back(Option{std::move(name), std::move(help)}); }
    void Head(std::string name) { Add(std::move(name), "").heading = true; }
    Option& Switch(std::string name, std::string help, bool& value, bool usual, When when) {
        Option& o = Add(std::move(name), std::move(help));
        o.labels = {"Off", "On"}, o.get = [&value] { return int(value); }, o.set = [&value](int v) { value = v != 0; }, o.usual = usual, o.when = when;
        return o;
    }
    Option& Pick(std::string name, std::string help, std::vector<std::string> labels, int& value, int usual, When when) { // the value is the label's number
        Option& o = Add(std::move(name), std::move(help));
        o.labels = std::move(labels), o.get = [&value] { return value; }, o.set = [&value](int v) { value = v; }, o.usual = usual, o.when = when;
        return o;
    }
    Option& Range(std::string name, std::string help, int& value, int from, int to, int by, const char* unit, int usual, When when) {
        Option& o = Add(std::move(name), std::move(help));
        o.labels = Steps(from, to, by, unit), o.slider = true, o.when = when;
        o.get = [&value, from, by] { return (value - from + by / 2) / by; }, o.set = [&value, from, by](int v) { value = from + v * by; }, o.usual = (usual - from) / by;
        return o;
    }
    using G = gt2::shell::GraphicsSettings;
    void Apply(const G& g) { SetGraphicsFromOverlay(g), window.Renderer().SetOptions(RenderOptionsOf(g)); }
    template <class T> Option& Graphic(std::string name, std::string help, T G::*member, std::vector<std::pair<int, std::string>> values, When when) {
        Option& o = Add(std::move(name), std::move(help));
        std::vector<int> numbers;
        for (auto& [v, label] : values) numbers.push_back(v), o.labels.push_back(std::move(label));
        const auto at = [numbers](int v) { const auto it = std::find(numbers.begin(), numbers.end(), v); return it == numbers.end() ? 0 : int(it - numbers.begin()); };
        o.get = [member, at] { return at(int(CurrentGraphics().*member)); };
        o.set = [this, member, numbers](int v) { G g = CurrentGraphics(); g.*member = T(numbers[size_t(v)]); Apply(g); };
        o.usual = at(int(G::Usual().*member)), o.when = when;
        return o;
    }
    Option& Press(std::string name, std::string help, std::function<std::string()> press) {
        Option& o = Add(std::move(name), std::move(help));
        o.press = std::move(press), o.when = When::kNow;
        return o;
    }
    Option& Open(std::string name, std::string help, int list) { Option& o = Add(std::move(name), std::move(help)); o.opens = list, o.when = When::kNow; return o; }

    void Build() {
        options.clear();
        switch (List()) {
        case kGraphics: BuildGraphics(); break;
        case kRace: BuildRace(); break;
        case kSound: BuildSound(); break;
        case kScreen: BuildScreen(); break;
        case kView: BuildView(); break;
        case kControls: BuildControls(); break;
        case kGame: BuildGame(); break;
        case kCheats: BuildCheats(); break;
        case kQuit:
            Press("Quit the game", "Closes the game. What you have not saved in the game is lost.", [this] { std::puts("player: quit requested"); window.Close(), done = true; return std::string(); });
            break;
        case kLeaveGame:
            Press("Go to the disc selection", "Closes this game and lets you pick the other disc. What you have not saved in the game is lost.",
                  [this] { std::puts("player: change game requested"); RequestGameChange(), window.Close(), done = true; return std::string(); }).confirm = true;
            break;
        case kImport:
            Press("Close the game and pick a disc image", "The game closes and asks for a file of your own disc. What you have not saved in the game is lost.",
                  [this] { discImportRequested = true, gameChangeRequested = gameChangeDirect = false; std::puts("player: disc import requested"); window.Close(), done = true; return std::string(); }).confirm = true;
            break;
        case kButtons:
            for (int i = 0; i < int(std::size(gt2::vr::controlNames)); i++) {
                static const auto usual = gt2::vr::DesktopBindings();
                Option& o = Pick(gt2::vr::controlNames[i], "The button that does it while you drive. The menus keep their own buttons.",
                                 {std::begin(gt2::vr::desktopControlSources), std::end(gt2::vr::desktopControlSources)}, desktopBindings.source[size_t(i)], usual.source[size_t(i)], When::kResume);
                if (i != gt2::vr::kHeadlights) o.set = [i](int v) { desktopBindings.source[size_t(i)] = v, desktopCustom = true; };
            }
            break;
        case kKeys:
            for (int i = 0; i < int(gt2::input::KeyboardAction::kCount); i++) {
                Option& o = Press(gt2::input::kKeyboardActionNames[i], "Press Enter, then the new key. Escape keeps the old one.", [this, i] { capture = i; return std::string("Press the new key now"); });
                o.value = capture == i ? "..." : KeyLabel(keyboardBindings.key[size_t(i)]);
            }
            Press("All keys as they were", "Puts every key back where it was after the installation.", [] { keyboardBindings = {}; return std::string("The keys are back to normal"); }).confirm = true;
            break;
        case kTextures: {
            Option& o = Add("HD textures", !gt2::generated::allowed ? "The launch preset keeps them off." : !gt2::generated::PackAvailable() ? "No pack was found in the textures folder of your game data." : "Sharper roads, trees and buildings. Uses more video memory.");
            o.labels = {"Off", "On"}, o.get = [] { return int(gt2::generated::enabled); }, o.set = [](int v) { gt2::generated::SetEnabled(v != 0); }, o.usual = 0, o.when = When::kRace;
            for (unsigned i = 0; i < gt2::generated::Count; i++) {
                Option& part = Add(gt2::generated::labels[i], "Turns this part of the pack on or off by itself.");
                part.labels = {"Off", "On"}, part.get = [i] { return int(gt2::generated::categories >> i & 1u); }, part.usual = 1, part.when = When::kRace;
                part.set = [i](int v) { gt2::generated::categories = v ? gt2::generated::categories | 1u << i : gt2::generated::categories & ~(1u << i); };
                if (!gt2::generated::enabled) part.locked = "Turn HD textures on first.";
            }
#ifdef _WIN32
            Open("Download the packs", "Gets them from the page of gt-2-pc.", kDownload);
#endif
            break;
        }
#ifdef _WIN32
        case kDownload:
            for (int i = 0; i < 3; i++) {
                static constexpr const char* kPacks[] = {"For the Arcade disc", "For the Simulation disc", "For both discs"};
                Press(kPacks[i], "The packs you have are kept. Start the game again when it is done.", [i] { packs::Start(i); return std::string(); }).value = i == 2 ? "2.64 GB" : "1.32 GB";
            }
            said = packs::Status();
            break;
#endif
        case kCatalogue:
            for (const size_t index : catalogue) Press(cheatData->cars.At(index).name, "Puts this car in your garage.", [index] { return ApplySimulationCheat(2, index); });
            break;
        default: break;
        }
        for (Option& o : options)
            if (const auto* words = o.each.empty() && !o.labels.empty() && List() != kButtons ? ValueWords(o.name) : nullptr) o.each.assign(words->begin(), words->end());
        if (List() != kKeys && std::any_of(options.begin(), options.end(), [](const Option& o) { return o.usual >= 0; })) {
            Press("Restore defaults", "Puts everything on this page back to how it was after the installation. Your saves and cars are not touched.", [this] {
                Restore();
                return std::string("This page is back to normal");
            }).confirm = true;
        }
    }
    void Restore() {
        if (List() == kGraphics) Apply(G::Usual());
        const auto all = options; // setting one may rebuild nothing, but the lambdas outlive the list
        for (const Option& o : all)
            if (o.usual >= 0 && o.set && !o.step) o.set(o.usual);
        if (List() == kControls || List() == kButtons) desktopCustom = false;
        window.Input().SetRumbleScale(rumble);
    }

    void BuildGraphics() {
        const std::vector<std::pair<int, std::string>> offOn = {{0, "Off"}, {1, "On"}};
        const std::vector<std::pair<int, std::string>> reach = {{0, "Original"}, {250, "250 m"}, {500, "500 m"}, {1000, "1 km"}, {2000, "2 km"}, {-1, "Whole track"}};
        {
            Option& o = Add("Quality", "One choice for everything on this page.");
            const auto now = [] { const G g = CurrentGraphics(); return g == G::LowSpec() ? 0 : g == G::Vanilla() ? 1 : g == G::Modern() ? 2 : 3; };
            o.labels = {"Low", "Classic", "High"}, o.get = [now] { return std::min(now(), 2); }, o.when = When::kLive;
            if (now() == 3) o.labels.push_back("Your own"), o.get = [] { return 3; };
            o.set = [this](int v) { Apply(v == 0 ? G::LowSpec() : v == 1 ? G::Vanilla() : G::Modern()); };
        }
        Graphic("Resolution", "How many pixels the game draws. Fewer is faster.", &G::outputHeight, {{720, "720p"}, {900, "900p"}, {1080, "1080p"}, {0, "Display"}}, When::kLive);
        Graphic("Frame limit", "The most pictures a second. A limit keeps the computer cool and quiet.", &G::frameCap,
                {{0, "Display"}, {30, "30"}, {60, "60"}, {72, "72"}, {80, "80"}, {90, "90"}, {120, "120"}, {144, "144"}, {165, "165"}, {240, "240"}}, When::kResume);
        Head("Picture");
        Graphic("Smooth textures", "How roads, walls and cars look from close by.", &G::smoothTextures, offOn, When::kLive);
        Graphic("Smooth edges (MSAA)", "Takes the steps off slanted edges.", &G::msaa, {{1, "Off"}, {2, "2x"}, {4, "4x"}, {8, "8x"}}, When::kLive);
        Graphic("Extra edge smoothing", "A cheap filter over the whole picture. Good together with MSAA off.", &G::edgeSmoothing, offOn, When::kLive);
        Graphic("Bloom", "The glow of bright things.", &G::bloom, offOn, When::kLive);
#ifndef __EMSCRIPTEN__
        Graphic("Depth of field", "Blurs the distance, as in a photograph.", &G::depthOfField, offOn, When::kLive);
#endif
        Graphic("Distance fade", "How the end of the view appears. Works when How far you see is set in metres.", &G::distanceFade, offOn, When::kResume);
        Head("Track and cars");
        Graphic("How far you see", "How much of the track is drawn ahead of you.", &G::drawDistance, reach, When::kResume);
        Graphic("How far the mirrors see", "How much of the track is drawn in the mirrors.", &G::mirrorDrawDistance, reach, When::kResume);
        Graphic("Detailed scenery", "The shape of trees and buildings far away.", &G::maxDetail, offOn, When::kResume);
        Graphic("Rounder GT2 cars", "The bodies of the cars from the GT2 disc.", &G::restoredCars, offOn, When::kRace);
        {
            Option& o = Add("Reflections on cars", "What you see in the paint of the cars from the GT2 disc.");
            o.labels = {"Off", "Original", "Modern"}, o.usual = 1, o.when = When::kResume;
            o.get = [] { const G g = CurrentGraphics(); return !g.carReflections ? 0 : g.modernCarReflections ? 2 : 1; };
            o.set = [this](int v) { G g = CurrentGraphics(); g.carReflections = v > 0, g.modernCarReflections = v == 2; Apply(g); };
        }
        Graphic("New asphalt", "The look of the road. Only on the tracks of the GT2 disc.", &G::newAsphalt, offOn, When::kLive);
        Graphic("Tyre marks", "Rubber that sliding tyres leave on the road, yours and your rivals'.", &G::tyreMarks, offOn, When::kLive);
        Graphic("Smoke", "Smoke from tyres and exhausts.", &G::smokeQuality, {{0, "Low"}, {1, "Medium"}, {2, "High"}}, When::kResume);
        Head("Headlights");
        Switch("Headlight glow", "A soft light around the lamps.", gt2::pc::lampGlow, true, When::kResume);
        Switch("Light beams", "The beams of the headlights at night.", gt2::pc::lampVolume, true, When::kResume);
        if (Option& o = Pick("Beam quality", "How fine the beams are.", {"Normal", "High", "Ultra"}, gt2::pc::lampQuality, 0, When::kResume); !gt2::pc::lampVolume) o.locked = "Turn Light beams on first.";
        Switch("Shadows from headlights", "Shadows of the cars you light up.", gt2::pc::lampShadows, false, When::kResume);
        Head("For experts");
        Graphic("VSync", "Keeps the picture in step with your screen.", &G::vsync, offOn, When::kResume);
        Graphic("Smooth motion", "How many frames a second the game draws.", &G::frameRate, offOn, When::kResume);
        Graphic("Scene scale", "Draws the race smaller or larger than the screen, then fits it in.", &G::renderScale,
                {{50, "50%"}, {75, "75%"}, {100, "100%"}, {125, "125%"}, {150, "150%"}, {200, "200%"}}, When::kLive);
        Graphic("PlayStation texture wobble", "The bending textures of the first PlayStation.", &G::affine, offOn, When::kLive);
        Graphic("Keep the track in memory", "Keep it on. Turn it off only if the track shows errors.", &G::staticCourseCache, offOn, When::kResume);
        Switch("Speed meter for the computer", "Shows how fast your computer draws the game.", profiler, false, When::kNow);
    }
    void BuildRace() {
        if (racePhysicsLabel) {
            Option& o = Add("Physics", "How your car grips and slides.");
            o.value = racePhysicsLabel();
            if (const size_t colon = o.value.find(": "); colon != o.value.npos) o.value.erase(0, colon + 2);
            if (const size_t more = o.value.find(" / "); more != o.value.npos) o.value.erase(more); // who drives on what is in the text below
            o.each = {o.value.starts_with("GT2") ? kGt2Physics : o.value.starts_with("GT4") ? kGt4Physics : o.value.starts_with("Hybrid") ? kHybridPhysics : kOurPhysics};
            o.step = [this](int by) { if (racePhysicsToggle) said = racePhysicsToggle(by); }, o.when = When::kResume;
        } else {
            Option& o = Switch("Physics", "How your car grips and slides.", gt2::pc::streetPhysics, true, When::kRace);
            o.labels = {"GT2", "Danger to Manifold"}, o.each = {kGt2Physics, kOurPhysics};
        }
        Head("Rivals");
        const auto from = [&](const auto& choices, int& value, int usual, Option& o) {
            std::vector<int> v(std::begin(choices), std::end(choices));
            const auto at = [v](int x) { return int(std::max(ptrdiff_t(0), std::find(v.begin(), v.end(), x) == v.end() ? 0 : std::find(v.begin(), v.end(), x) - v.begin())); };
            o.get = [&value, at] { return at(value); }, o.set = [&value, v](int i) { value = v[size_t(i)]; }, o.usual = at(usual), o.when = When::kRace;
            return v;
        };
        {
            Option& o = Add("Cars on the grid", "You and your rivals, in Arcade and in GT Mode road races.");
            for (int n : from(gt2::shell::kOpponentChoices, raceOpponents, 5, o)) o.labels.push_back(std::to_string(n + 1));
        }
        Pick("Rivals' cars", "Which cars you race against, in GT Mode and in Arcade.", {"Mixed", "GT2 only", "GT4 only"}, raceOpponentSource, 0, When::kRace);
        Pick("Rivals' level", "How fast your rivals are. They get no extra power.", {kCpuLevels[0], kCpuLevels[1], kCpuLevels[2]}, cpuLevel, 1, When::kRace);
        Switch("Rivals wait for you", "Keeps the cars of a race close together.", aiCatchUp, false, When::kRace);
        Head("The race");
        {
            Option& o = Add("Longer races", "Multiplies the laps of GT Mode races. The prizes stay.");
            for (int n : from(gt2::shell::kLapsMultiplierChoices, careerLapsMultiplier, 1, o)) o.labels.push_back(n == 1 ? "Normal" : "x" + std::to_string(n));
        }
        {
            Option& o = Add("Tyre wear", "How fast tyres wear down in GT Mode races. Worn tyres grip less.");
            for (int n : from(gt2::shell::kTyreWearScaleChoices, careerTyreWearScale, 0, o)) o.labels.push_back(n ? "x" + std::to_string(n) : "Off");
        }
        Switch("Tyre temperature", "Whether warmth changes the grip. Your car only, not in licence tests.", tyreHeat, true, When::kRace);
        if (Option& o = Switch("Tyre gauge", "The fill is the tread that is left, the colour is the temperature.", tyreDegrees, true, When::kResume); true) {
            o.labels = {"Colour only", "With degrees"};
            if (!tyreHeat) o.locked = "Turn Tyre temperature on first.";
        }
        Switch("Fuel is used up", "Whether your car burns fuel in a race.", fuelUse, true, When::kRace);
        Switch("Yellow flags", "What the others do when somebody crashes.", yellowFlags, true, When::kResume);
        Head("Damage");
        Switch("Dents and scratches", "Marks of crashes on the bodywork. Only for the eyes.", gt2::pc::visualDamage, true, When::kRace);
        if (Option& o = Switch("Headlights can break", "Whether a crash can break your lamps.", gt2::pc::lampDamage, true, When::kRace); !gt2::pc::visualDamage) o.locked = "Turn Dents and scratches on first.";
        Switch("Crashes hurt the car", "Whether a crash changes how the car drives.", gt2::pc::simulationDamage, false, When::kRace);
        Head("After the race");
        {
            Option& o = Add("Show the replay", "What comes first when a race is over.");
            o.labels = {"Off", "On"}, o.get = [] { return int(!gt2::pc::skipRaceReplays); }, o.set = [](int v) { gt2::pc::skipRaceReplays = !v; }, o.usual = 1, o.when = When::kRace;
        }
        Head("Garage");
        Pick("Backyard events", "How often Backyard Mods surprise you when you fit them.", {"Off", "Normal", "Chaos"}, backyardEvents, 1, When::kResume);
    }
    void BuildSound() {
        Pick("Engine sound", "Where the sound of engines and turbos comes from.", {"GT2", "GT4", "Hybrid", "Computed"}, engineAudioMode, 3, When::kResume);
        Range("Engine and exhaust", "Engines and exhaust bangs of all cars. 0% is silent, 100% is normal.", engineVolume, 0, kLoudestVolume, 10, "%", 100, When::kResume);
        Range("Turbo whistle", "How loud turbos spool up. 0% is silent, 100% is normal.", spoolVolume, 0, kLoudestVolume, 10, "%", 100, When::kResume);
        Range("Blow-off", "The hiss when you lift off the throttle. 0% is silent, 100% is normal.", blowOffVolume, 0, kLoudestVolume, 10, "%", 100, When::kResume);
        {
            Option& o = Switch("Your car louder", "Makes your own car stand out from the rest.", gt2::pc::carSoundGain, false, When::kResume);
            (void)o;
        }
        {
            std::error_code error;
            const bool there = !gt2::gt4ModelSetRoot.empty() && std::filesystem::is_regular_file(gt2::gt4ModelSetRoot / "music/0.ads", error);
            Option& o = Add("Music", there ? "The songs of the menus and races." : "GT4's songs play once you import them from your own GT4 disc.");
            o.labels = {"GT2", "GT4"}, o.get = [] { return int(gt2::audio::useGt4Music.load()); }, o.set = [](int v) { gt2::audio::useGt4Music = v != 0; }, o.usual = 0, o.when = When::kResume;
        }
    }
    void BuildScreen() {
        Head("Units");
        {
            Option& o = Add("Speed", "For the gauges and all pages.");
            o.labels = {"mph", "km/h"}, o.get = [] { return int(OverlayMetricUnits(baseMetricUnits)); }, o.set = [](int v) { metricUnits = v; };
        }
        {
            Option& o = Add("Power", "Of engines, on all pages.");
            using gt2::PowerUnits;
            static constexpr PowerUnits kUnits[] = {PowerUnits::kAuto, PowerUnits::kHp, PowerUnits::kPs, PowerUnits::kKw};
            o.labels = {"Auto", "hp", "PS", "kW"}, o.usual = 0;
            o.get = [] { return int(std::find(std::begin(kUnits), std::end(kUnits), gt2::powerUnits) - std::begin(kUnits)); };
            o.set = [this](int v) {
                gt2::powerUnits = kUnits[v], gt2::ApplyPowerUnits();
                try {
                    auto settings = gt2::shell::PcSettings::Load(baseSettingsPath);
                    settings.powerUnits = gt2::powerUnits;
                    if (!baseSettingsPath.empty()) settings.Save(baseSettingsPath);
                } catch (const std::exception& e) { said = std::string("Not saved: ") + e.what(); }
            };
        }
        {
            Option& o = Add("Weight", "Of the cars, on all pages.");
            o.labels = {"kg", "lb"}, o.get = [] { return int(gt2::pounds); }, o.set = [](int v) { gt2::pounds = v != 0; }, o.usual = 0;
        }
        {
            Option& o = Add("Torque", "In the shops and on the dyno.");
            o.labels = {"Nm", "lb-ft"}, o.get = [] { return int(gt2::footPounds); }, o.set = [](int v) { gt2::footPounds = v != 0; }, o.usual = 0;
        }
        {
            Option& o = Add("Boost", "Of the gauge, the dyno and the turbo kits.");
            o.labels = {"bar", "psi"}, o.get = [] { return int(gt2::psi); }, o.set = [](int v) { gt2::psi = v != 0; }, o.usual = 0;
        }
        {
            Option& o = Add("Temperature", "Of the coolant, the tyres and the exhaust.");
            o.labels = {"°C", "°F"}, o.get = [] { return int(gt2::fahrenheit); }, o.set = [](int v) { gt2::fahrenheit = v != 0; }, o.usual = 0;
        }
        Pick("Fuel consumption", "Beside the gauges, for the cars of your garage.", {"Off", "l/100 km", "UK mpg", "US mpg"}, consumptionUnit, 1, When::kResume);
        const auto part = [&](const char* name, const char* help, bool gt2view::HudVisibility::*member, int number) {
            Switch(name, help, hudVisibility.*member, kDefaultHudVisibility.*member, When::kResume).hud = number;
        };
        using H = gt2view::HudVisibility;
        Head("While you drive");
        part("Speed, revs and gear", "Your gauges, at the bottom right.", &H::gauges, 0);
        part("Boost gauge", "Pressure and mixture, for cars that have the gauges.", &H::turbo, 1);
        part("Track map", "The track and everybody on it.", &H::map, 2);
        part("Laps and times", "Which lap it is and how long it takes.", &H::lap, 3);
        part("Records", "The record and your best lap.", &H::records, 4);
        part("Gap to your best lap", "Live, above the rev counter.", &H::lapDelta, 5);
        part("Tyres", "How warm and how worn each one is.", &H::tyres, 6);
        part("Rear-view mirror", "The small one at the top.", &H::mirror, 7);
        part("Messages", "Split times and news about the race.", &H::messages, 8);
        part("Warnings", "Wrong way, and trouble with the car.", &H::warnings, 9);
        part("Start countdown", "The lights before the start.", &H::countdown, 10);
        part("Pedals and steering", "Bars that show what you do.", &H::meters, 11);
        Head("Style");
        part("Two round gauges", "Speed and revs side by side. Off shows one rev counter with figures.", &H::e46Gauges, 0);
        part("Gauges of the car's age", "Of its make or its decade. The pause menu sets them for each car.", &H::periodGauges, 0);
        part("Original GT2 gauges", "The rev counter of 1999 instead of ours.", &H::classicGauges, 0);
        part("Original GT2 smoke", "The simple tyre smoke of 1999.", &H::classicSmoke, -1);
        Head("Elsewhere");
        part("Replay caption", "Names and places during a replay.", &H::replay, -1);
        part("Hint to skip movies", "Tells how to skip a movie.", &H::movieHint, -1);
    }
    void BuildView() {
        using C = CockpitSettings;
        {
            Option& o = Pick("Right stick", "What the right stick of the pad does.", {"Look around", "Gas and brake", "As in GT2"}, unusedStick, 0, When::kResume);
            RightStick(o);
        }
        {
            Option& o = Switch("Replay camera", "How replays are filmed.", tvReplays, true, When::kResume);
            o.labels = {"Original", "TV"};
        }
        Head("Behind the wheel");
        Range("Seat height", "The cockpit view is there in cars with a real interior.", cockpitSettings.seatHeightCm, C::kMinHeightCm, C::kMaxHeightCm, 2, " cm", 0, When::kResume);
        if (!cockpitCar.empty() && cockpitCarInterior && CockpitCarGt4()) {
            const bool gt4 = CockpitCarGt4();
            const std::string key = CarSeatKey(cockpitCar, gt4);
            Option& o = Add("Seat height in this car", "Only for the car you drive now. Restoring it follows the height above.");
            o.labels = Steps(C::kMinHeightCm, C::kMaxHeightCm, 2, " cm"), o.slider = true;
            o.get = [gt4] { return (OverlayCockpitSettings(cockpitCar, gt4).seatHeightCm - C::kMinHeightCm) / 2; };
            o.usual = (cockpitSettings.seatHeightCm - C::kMinHeightCm) / 2;
            o.set = [key, usual = o.usual](int v) { if (v == usual) carSeatHeights.erase(key); else carSeatHeights[key] = C::kMinHeightCm + v * 2; };
        }
        Range("Seat forward or back", "Further back shows more of the dashboard.", cockpitSettings.seatBackCm, C::kMinBackCm, C::kMaxBackCm, 2, " cm", 0, When::kResume);
        Switch("Steering wheel", "The steering wheel in the cockpit view.", cockpitSettings.steeringWheel, true, When::kResume);
        Switch("Centre mirror", hudVisibility.mirror ? "The mirror on the windscreen." : "The mirror on the windscreen. Rear-view mirror is off under Screen.", cockpitSettings.mirror, true, When::kResume);
        Range("Size of the mirror", "Smaller leaves more of the road.", cockpitSettings.mirrorScalePercent, C::kMinMirrorScalePercent, C::kMaxMirrorScalePercent, 5, "%", 100, When::kResume);
        Switch("Side mirrors", "The mirrors on the doors, in the cockpit view.", cockpitSettings.sideMirrors, true, When::kResume);
        Switch("Clear windows", "The glass of your car, seen from the seat.", cockpitSettings.clearGlass, false, When::kResume);
    }
    int unusedStick = 0;
    static void RightStick(Option& o) {
        o.get = [] { return rightStickPedals ? 1 : rightStickLook ? 0 : 2; };
        o.set = [](int v) { rightStickPedals = v == 1, rightStickLook = v == 0; };
    }
    void BuildControls() {
        Head("Pad");
        Switch("Your own buttons", "Which button layout you drive with.", desktopCustom, false, When::kResume);
        Open("Pad buttons", "Choose what each button does while you drive.", kButtons);
        {
            Option& o = Pick("Steer with", "Which stick steers when you use your own buttons.", {"Left stick", "Right stick"}, desktopBindings.steeringStick, 0, When::kResume);
            if (!desktopCustom) o.locked = "Turn Your own buttons on first.";
        }
        Pick("Right stick", "What the right stick does.", {"Look around", "Gas and brake", "As in GT2"}, unusedStick, 0, When::kResume);
        RightStick(options.back());
        Switch("D-pad in a race", "What the D-pad does while you drive.", dpadTunes, true, When::kResume).labels = {"Steering", "Car settings"};
        Switch("Brake also reverses", "How you reverse with an automatic gearbox.", desktopBindings.brakeReverse, gt2::vr::DesktopBindings().brakeReverse, When::kResume);
        {
            Option& o = Range("Vibration", "How strong the pad shakes. 0% turns it off. You feel it at once.", rumble, 0, 100, 5, "%", 50, When::kNow);
            o.set = [this](int v) { rumble = v * 5, window.Input().SetRumbleScale(rumble); };
        }
        Range("Heavy pedals (DualSense)", "How hard the triggers push back, like real pedals. 0% turns it off.", adaptive, 0, 100, 10, "%", 60, When::kResume);
        Head("Keyboard and wheel");
        Open("Keyboard", "Choose the keys for driving.", kKeys);
        if (WheelsWork()) Press("Steering wheel, pedals, shifter", "Force feedback, rotation, pedals, gears: everything live and explained.", [this] { ShowWheelFeel(window, scene > 0); return std::string(); });
    }
    void BuildGame() {
        Press("Saves and backups", "Copy, restore or start a career.", [this] { done = ShowCampaignManager(window); return std::string(); });
        {
            Option& o = Add("Language", "The language of the whole game.");
            o.labels = {"English", "Polski"}, o.get = [] { return int(gt2::lang::Current()); }, o.set = [](int v) { gt2::lang::Choose(gt2::lang::Language(v)); }, o.usual = 0, o.when = When::kNow;
        }
        Head("Packs");
        {
            const bool there = gt2::Gt4ModelSetInstalled();
            Option& o = Switch("GT4 car models", there ? "Finer cars from your own GT4 disc, in all views." : "No pack found. Import it from your own GT4 disc.", gt4ModelSet, there, When::kResume);
            if (!there && !gt4ModelSet) o.locked = "No GT4 pack found.";
        }
        {
            Option& o = Add("HD menus and movies", "The pictures of the menus, and the movies.");
            o.labels = {"Off", "On"}, o.get = [] { return int(gt2::hd::Enabled()); }, o.set = [](int v) { gt2::hd::SetEnabled(v != 0); }, o.usual = 1, o.when = When::kResume;
        }
        Open("HD textures", "Sharper roads, trees and buildings.", kTextures).value = gt2::generated::Enabled() ? "On" : "Off";
        Head("Game");
        if (Option& o = Open("Change game", "Switch between the Arcade and the Simulation disc.", kLeaveGame); !gameChangeAvailable) o.locked = "Needs both discs, installed and started from the disc selection.";
        if (discImportAvailable) Open("Add another disc", "Import a second disc of yours.", kImport);
        Switch("PlayStation start-up", "What you see when the game starts.", playStationIntro, true, When::kLaunch);
        Switch("Bigger garage", "How many cars you can own. The cars you have always stay.", gt2::pc::expandedGarage, true, When::kNow);
        {
            Option& o = Add("Turbo page fix", "The turbo page of Change Parts, under Settings before a race.");
            o.labels = {"Auto", "On", "Off"}, o.get = [] { return int(gt2::pc::turboSectionFix); }, o.set = [](int v) { gt2::pc::turboSectionFix = gt2::pc::TurboSectionFix(v); }, o.usual = 0, o.when = When::kLaunch;
        }
        Head("Credits");
        Press("The project this is built on", "gt-2-pc by Yevhen Dubrovskiy. Opens its page in your browser.", [] { OpenRepository(); return std::string(); });
    }
    void BuildCheats() {
        const bool gtMode = cheatSave && cheatData;
        const std::string only = gtMode ? "" : "Works in the menus of GT Mode, not in a race.";
        Head("GT Mode");
        Switch("All events open", "Which races of GT Mode you can enter.", gt2::pc::unlockSimulationEvents, false, When::kNow);
        const auto cheat = [&](const char* name, const char* help, int number) {
            Option& o = Press(name, help, [number] { return ApplySimulationCheat(number); });
            o.locked = only, o.confirm = true;
        };
        cheat("Gold in all licences", "Changes your save. It cannot be taken back.", 0);
        cheat("$99,999,999", "Changes your save. It cannot be taken back.", 1);
        const auto pick = [&](const char* name, const char* help, bool gt4) {
            Option& o = Press(name, help, [this, gt4]() -> std::string {
                catalogueGt4 = gt4, catalogue = gt2::career::CheatCatalogue(*cheatData);
                if (gt4) {
                    try {
                        gt2::ModelSet models(gt2::gt4ModelSetRoot);
                        std::erase_if(catalogue, [&](size_t index) { return !models.Has(gt2::UnpackCarId(cheatData->cars.At(index).carId)); });
                    } catch (const std::exception& e) { catalogue.clear(); return e.what(); }
                    if (catalogue.empty()) return "No matching GT4 pack was found.";
                }
                if (!catalogue.empty()) Enter(kCatalogue);
                return {};
            });
            o.locked = only;
        };
        pick("Pick any car", "Choose a car for your garage from the whole list.", false);
        pick("Pick a car with a GT4 body", "Only the cars that have a finer body.", true);
        Option& all = Press("Every car in the garage", "Changes your save. It cannot be taken back.", []() -> std::string {
            try { return cheatSave ? ApplySimulationCheat(3) : arcadeGarageCheat ? arcadeGarageCheat() : "Works in the menus of Arcade or GT Mode, not in a race."; }
            catch (const std::exception& e) { return e.what(); }
        });
        all.confirm = true;
        if (!cheatSave && !arcadeGarageCheat) all.locked = "Works in the menus of Arcade or GT Mode, not in a race.";
    }

    // ---- moving about
    void Enter(int list) { backRow = row, sub = list, row = top = 0, armed = false, said.clear(), Build(), First(); }
    void First() { row = 0; Skip(1); }
    void Skip(int by) { // over the titles
        const int n = int(options.size());
        for (int i = 0; i < n && options[size_t(row)].heading; i++) row = (row + by + n) % n;
    }
    void Go(int by) {
        armed = false, said.clear();
        if (!inside) { section = (section + by + kSections) % kSections, top = 0, Build(); return; }
        if (options.empty()) return;
        const int n = int(options.size());
        row = (row + by + n) % n, Skip(by);
    }
    void Section(int by) { inside = true, sub = -1, top = 0; do section = (section + by + kSections) % kSections; while (section == kResume || section == kQuit); said.clear(), armed = false, Build(), First(); }
    void Keep(const std::string& answer) {
        try { Save(); if (!answer.empty()) said = answer; }
        catch (const std::exception& e) { said = std::string("Not saved: ") + e.what(); }
    }
    void Change(int by, bool wraps) {
        if (options.empty()) return;
        const Option o = options[size_t(row)];
        if (!o.locked.empty()) { said = o.locked; return; }
        armed = false;
        if (o.step) { o.step(by), Keep(""); return; }
        if (o.labels.empty()) return;
        const int n = int(o.labels.size()), at = o.get();
        // "Your own" of the quality is where one is, not a choice
        const int count = o.name == "Quality" ? 3 : n;
        int to = at + by;
        if (o.slider || (count > 3 && !wraps)) to = std::clamp(to, 0, count - 1);
        else to = at >= count ? (by < 0 ? count - 1 : 0) : (to + count) % count;
        if (o.name == "Quality" && at >= count) to = 2; // from one's own settings to the usual ones
        if (to == at) return;
        o.set(to), said.clear(), Keep("");
    }
    void Usual() {
        if (options.empty()) return;
        const Option o = options[size_t(row)];
        if (o.usual < 0 || !o.set || !o.locked.empty() || o.get() == o.usual) return;
        o.set(o.usual), Keep("Back to default: " + o.labels[size_t(o.usual)]);
    }
    void Accept() {
        if (!inside) {
            if (section == kResume) { done = true; return; }
            inside = true, sub = -1, top = 0, said.clear(), Build(), First();
            return;
        }
        if (options.empty()) return;
        const Option o = options[size_t(row)];
        if (!o.locked.empty()) { said = o.locked; return; }
        if (o.opens >= 0) { Enter(o.opens); return; }
        if (!o.press) { Change(1, true); return; }
        if (o.confirm && !armed) { armed = true, said = "Press again to do it"; return; }
        armed = false, said.clear();
        const std::string answer = o.press();
        if (!done && capture < 0) Keep(answer);
        else said = answer;
    }
    void Back() {
        said.clear();
        if (armed) { armed = false; return; }
        if (sub >= 0) {
            sub = sub == kDownload ? int(kTextures) : -1, Build();
            row = sub < 0 ? std::min(backRow, int(options.size()) - 1) : 0, top = 0;
            Skip(1);
        } else if (inside) inside = false, top = 0;
        else done = true;
    }
    void Capture() {
        const int action = capture;
        if (window.KeyPressed(gt2::keys::kEscape)) { capture = -1, said = "The old key stays"; return; }
        for (int key = 1; key < 256; key++)
            if (window.KeyPressed(key)) {
                if (!gt2::input::AssignKeyboardKey(keyboardBindings, gt2::input::KeyboardAction(action), key)) { said = "The game needs that key itself. Try another one"; return; }
                capture = -1, Keep(std::string(gt2::input::kKeyboardActionNames[action]) + " is now " + KeyLabel(key));
                return;
            }
    }

    // ---- the picture
    static constexpr int kPanelW = 800, kSideW = 218, kListX = 236, kListW = 544, kListY = 78, kRow = 33, kShown = 11, kHelpY = 454, kHelpH = 200;
    Canvas c;
    std::vector<uint32_t> sent;

    static std::vector<std::string> Lines(const font::Font& f, std::string_view text, int width, int first = 0) { // the first line begins that much further right
        text = gt2::lang::Tr(text);
        std::vector<std::string> out;
        std::string line, word;
        const auto put = [&] {
            if (word.empty()) return;
            if (Canvas::Width(f, line.empty() ? word : line + " " + word) > width - (out.empty() ? first : 0) && (!line.empty() || (first && out.empty()))) out.push_back(std::exchange(line, ""));
            line += (line.empty() ? "" : " ") + std::exchange(word, "");
        };
        for (const char ch : text) if (ch == ' ') put(); else word += ch;
        put();
        if (!line.empty()) out.push_back(line);
        return out;
    }
    static std::string Fitted(const font::Font& f, std::string s, int width) {
        s = gt2::lang::Tr(s);
        if (Canvas::Width(f, s) <= width) return s;
        while (s.size() > 1 && (Canvas::Width(f, s + "...") > width || (uint8_t(s.back()) & 0x80))) s.pop_back();
        return s + "...";
    }
    void Icon(int id, double x, double y, uint32_t ink) {
        const auto l = [&](double a, double b, double d, double e) { c.Line(x + a * .62, y + b * .62, x + d * .62, y + e * .62, ink, 2); };
        const auto ring = [&](double a, double b, double r, double from = -181, double to = 181) { c.Arc(x + a * .62, y + b * .62, r * .62 - 1, r * .62 + 1, from, to, ink); };
        switch (id) {
        case kResume: for (int i = 0; i < 11; i++) c.Line(x - 4 + i, y - 8 + i * .73, x - 4 + i, y + 8 - i * .73, ink, 1.6); break;
        case kGraphics: l(-21, -15, 21, -15), l(20, -15, 20, 10), l(-20, -15, -20, 10), l(-21, 10, 21, 10), l(0, 10, 0, 17), l(-11, 17, 11, 17); break;
        case kRace:
            l(-15, -18, -15, 19), l(-15, -17, 17, -17), l(17, -17, 17, 4), l(-15, 4, 17, 4);
            for (int a = 0; a < 4; a++) for (int b = 0; b < 3; b++) if ((a + b) % 2 == 0) c.Box(int(x - 9 + a * 5), int(y - 11 + b * 4.6), 5, 5, ink);
            break;
        case kSound: l(-19, -6, -10, -6), l(-19, 6, -10, 6), l(-19, -6, -19, 6), l(-10, -6, 0, -15), l(-10, 6, 0, 15), l(0, -15, 0, 15), ring(0, 0, 11, 45, 135), ring(0, 0, 19, 45, 135); break;
        case kScreen: ring(0, 5, 19, -120, 120), l(0, 5, 10, -7), ring(0, 5, 3); break;
        case kView: ring(0, 0, 19), ring(0, 0, 5), l(-18, -4, -4, -1), l(18, -4, 4, -1), l(0, 5, 0, 19); break;
        case kControls: l(-16, -12, 16, -12), l(-16, -12, -23, 12), l(16, -12, 23, 12), l(-23, 12, -18, 15), l(23, 12, 18, 15), l(-18, 15, -8, 6), l(18, 15, 8, 6), l(-8, 6, 8, 6), l(-14, -2, -5, -2), l(-9.5, -6, -9.5, 2), ring(9, -2, 2.5); break;
        case kGame: l(-22, 2, -17, -9), l(-17, -9, 13, -9), l(13, -9, 22, 2), l(-22, 2, 22, 2), l(-22, 2, -22, 10), l(22, 2, 22, 10), l(-22, 10, 22, 10), ring(-12, 12, 5), ring(12, 12, 5); break;
        case kCheats: for (int i = 0; i < 5; i++) { const double a = i * 1.2566 - 1.5708, b = a + 2.5133; l(20 * std::cos(a), 20 * std::sin(a), 20 * std::cos(b), 20 * std::sin(b)); } break;
        case kQuit: ring(0, 1, 15, 35, 181), ring(0, 1, 15, -181, -35), l(0, -17, 0, 0); break;
        default: break;
        }
    }
    static const char* Seen(When when, bool race) {
        switch (when) {
        case When::kLive: return race ? "You see it at the right" : "Works at once";
        case When::kResume: return "Works when you go back";
        case When::kRace: return "From the next race";
        case When::kLaunch: return "From the next start";
        default: return "Works at once";
        }
    }
    void Row(const Option& o, int y, bool on) {
        const auto& f = font::kSmall;
        const int ty = y + (kRow - 3 - f.height) / 2, right = kListX + kListW - 12;
        if (o.heading) {
            c.Text(f, kListX + 4, ty + 3, o.name, page::kMain);
            const int x = kListX + 16 + Canvas::Width(f, o.name);
            c.Box(x, y + kRow / 2 + 2, kListX + kListW - x, 1, page::kMainDark);
            return;
        }
        const bool dead = !o.locked.empty();
        c.Round(kListX, y, kListW, kRow - 3, 6, on ? page::kMain : Rgb(27, 30, 40));
        const uint32_t ink = on ? Rgb(6, 10, 20) : dead ? Grey(112) : page::kText;
        int room = kListW - 24;
        if (!o.labels.empty() || !o.value.empty()) {
            const int at = o.labels.empty() ? -1 : std::clamp(o.get(), 0, int(o.labels.size()) - 1);
            const std::string shown = at >= 0 ? o.labels[size_t(at)] : o.value;
            const bool own = o.usual >= 0 && at != o.usual, arrows = on && !dead && (at >= 0 || o.step);
            int x = right;
            if (o.opens >= 0) c.Line(x - 8, y + 9, x - 2, y + 15, ink, 2), c.Line(x - 2, y + 15, x - 8, y + 21, ink, 2), x -= 20;
            if (arrows) Triangle(x - 4, y + 15, 1, ink);
            if (at >= 0 || o.step) x -= 18;
            const std::string text = Fitted(f, shown, 250);
            c.Text(f, x, ty, text, on ? ink : dead ? Grey(112) : own ? page::kMain : Grey(204), 2);
            x -= Canvas::Width(f, text);
            if (o.slider) {
                const int w = 150, bx = right - 18 - 74 - w, n = int(o.labels.size()) - 1;
                c.Round(bx, y + 12, w, 6, 3, on ? Rgb(34, 84, 156) : Rgb(52, 57, 72)), c.Round(bx, y + 12, std::max(6, w * at / std::max(1, n)), 6, 3, on ? ink : page::kMain);
                x = bx;
            }
            if (arrows) Triangle(x - 14, y + 15, -1, ink), x -= 22;
            room = x - kListX - 24;
        } else if (o.opens >= 0) c.Line(right - 8, y + 9, right - 2, y + 15, ink, 2), c.Line(right - 2, y + 15, right - 8, y + 21, ink, 2), room -= 20;
        c.Text(f, kListX + 12, ty, Fitted(f, o.name, room), ink);
    }
    void Triangle(int x, int y, int to, uint32_t ink) { for (int i = 0; i < 7; i++) c.Line(x + to * (i - 3), y - 6 + i, x + to * (i - 3), y + 6 - i, ink, 1.2); }

    // The parts of the race's screen, drawn small; the chosen one is lit.
    void Schematic(int chosen) {
        constexpr int X = 836, Y = 120, W = 408, H = 230;
        using H_ = gt2view::HudVisibility;
        c.Round(X - 14, Y - 44, W + 28, H + 58, 12, page::kBack), c.Round(X - 14, Y - 44, W + 28, H + 58, 12, page::kMainDark, 2);
        c.Text(font::kSmall, X, Y - 36, "Your screen in a race", page::kText);
        for (int y = 0; y < H; y++) c.Box(X, Y + y, W, 1, y < H * 45 / 100 ? page::Mix(Rgb(24, 30, 46), Rgb(44, 54, 78), y / (H * .45)) : Rgb(22, 26, 24));
        for (int y = H * 45 / 100; y < H; y++) { const double t = (y - H * .45) / (H * .55); c.Box(X + int(W / 2 - 6 - t * 150), Y + y, int(12 + t * 300), 1, Rgb(52, 54, 60)); }
        c.Round(X + W / 2 - 34, Y + 140, 68, 40, 10, Rgb(96, 100, 112)), c.Round(X + W / 2 - 26, Y + 128, 52, 26, 10, Rgb(70, 74, 86));
        const auto on = [&](bool H_::*member) { return hudVisibility.*member; };
        const auto ink = [&](int part) { return part == chosen ? page::kMain : Grey(214); };
        const auto text = [&](int part, int x, int y, const char* s, int align = 0) { c.Text(font::kSmall, X + x, Y + y, s, ink(part), align); };
        const auto frame = [&](int part, bool shown, int x, int y, int w, int h) { if (part == chosen) c.Round(X + x, Y + y, w, h, 6, shown ? page::kMain : page::kMainDark, 2); };
        const auto dial = [&](int part, int x, int y, int r) { c.Arc(X + x, Y + y, 0, r, -181, 181, Rgb(12, 14, 20)), c.Arc(X + x, Y + y, r - 2, r, -181, 181, ink(part)), c.Line(X + x, Y + y, X + x + r * .5, Y + y - r * .6, page::kTag, 2); };
        frame(3, on(&H_::lap), 6, 4, 104, 56); if (on(&H_::lap)) text(3, 12, 6, "Lap 1/2"), text(3, 12, 30, "0:54.9");
        frame(4, on(&H_::records), W - 110, 4, 104, 56); if (on(&H_::records)) text(4, W - 12, 6, "Best", 2), text(4, W - 12, 30, "1:22.4", 2);
        frame(7, on(&H_::mirror), 142, 4, 124, 34); if (on(&H_::mirror)) c.Round(X + 146, Y + 8, 116, 26, 4, ink(7)), c.Round(X + 148, Y + 10, 112, 22, 3, Rgb(60, 72, 92));
        frame(8, on(&H_::messages), 130, 44, 148, 28); if (on(&H_::messages)) text(8, W / 2, 45, "Split 0:31.0", 1);
        frame(10, on(&H_::countdown), 160, 74, 88, 26); if (on(&H_::countdown)) for (int i = 0; i < 3; i++) c.Arc(X + 182 + i * 22, Y + 87, 0, 8, -181, 181, i < 2 ? page::kTag : Grey(60));
        frame(9, on(&H_::warnings), 120, 102, 168, 27); if (on(&H_::warnings)) c.Text(font::kSmall, X + W / 2, Y + 102, "WRONG WAY", 9 == chosen ? page::kMain : page::kWarn, 1);
        frame(6, on(&H_::tyres), W - 50, 72, 44, 52); if (on(&H_::tyres)) for (int i = 0; i < 4; i++) c.Round(X + W - 42 + i % 2 * 18, Y + 78 + i / 2 * 22, 11, 18, 3, 6 == chosen ? page::kMain : page::kGood);
        frame(2, on(&H_::map), 8, 92, 84, 74);
        if (on(&H_::map)) { static constexpr int p[][2] = {{20, 150}, {16, 118}, {34, 100}, {56, 122}, {82, 130}, {80, 154}, {20, 150}}; for (int i = 0; i < 6; i++) c.Line(X + p[i][0], Y + p[i][1], X + p[i + 1][0], Y + p[i + 1][1], ink(2), 3); c.Arc(X + 56, Y + 122, 0, 5, -181, 181, page::kTag); }
        frame(1, on(&H_::turbo), 8, 176, 60, 50); if (on(&H_::turbo)) dial(1, 38, 201, 20);
        frame(11, on(&H_::meters), 76, 196, 70, 30); if (on(&H_::meters)) c.Box(X + 82, Y + 202, 58, 7, ink(11)), c.Box(X + 82, Y + 213, 34, 7, 11 == chosen ? page::kMain : page::kTag);
        frame(5, on(&H_::lapDelta), W - 84, 128, 66, 26); if (on(&H_::lapDelta)) c.Text(font::kSmall, X + W - 50, Y + 128, "-0.4", 5 == chosen ? page::kMain : page::kGood, 1);
        frame(0, on(&H_::gauges), W - 134, 158, 128, 70);
        if (on(&H_::gauges)) { dial(0, W - 40, 194, 29); if (hudVisibility.e46Gauges && !hudVisibility.classicGauges) dial(0, W - 102, 194, 29); else text(0, W - 104, 190, "127", 1); }
    }

    void Draw() {
        std::fill(c.px.begin(), c.px.end(), page::kBack);
        const auto& f = font::kSmall;
        const bool race = scene > 0, pad = PadHints(window);
        // Its name over the blue line, as on the shops' pages.
        c.Text(font::kLarge, 24, 2, "Game Menu", Grey(214));
        c.Line(0, 62, 330, 62, page::kMain, 3), c.Line(330, 62, 352, 40, page::kMain, 3);
        if (const std::string version = ReleaseText(); !version.empty()) c.Text(f, kPanelW - 22, 26, version, page::kDim, 2);
        for (int i = 0; i < kSections; i++) {
            const int y = kListY + 4 + i * 53;
            const bool on = i == section;
            const uint32_t back = on ? inside ? page::kMainDeep : page::kMain : Rgb(20, 22, 31), ink = on && !inside ? Rgb(6, 10, 20) : page::kText;
            c.Round(14, y, kSideW - 14, 46, 8, back);
            if (on && inside) c.Round(14, y, kSideW - 14, 46, 8, page::kMain, 2);
            Icon(i, 40, y + 23, i == kQuit && !on ? page::kTag : ink), c.Text(f, 66, y + 10, kNames[i], ink);
        }
        c.Box(kSideW + 8, kListY, 1, 580, page::kMainDeep);
        const int n = int(options.size());
        int y = kListY;
        const int shown = sub >= 0 ? kShown - 1 : kShown;
        if (sub >= 0) c.Text(f, kListX + 4, y + 1, std::string(kNames[section]) + "  /  " + kNames[sub], page::kMain), y += kRow;
        if (n == 0) {
            c.Text(font::kMedium, kListX + 8, y + 12, kNames[section], page::kText);
            int ty = y + 66;
            for (const auto& line : Lines(f, kSays[section], kListW - 16)) c.Text(f, kListX + 8, ty, line, Grey(204)), ty += 28;
        }
        if (inside) {
            top = std::clamp(top, std::max(0, row - shown + 1), row);
            if (top > 0 && row == top && options[size_t(top - 1)].heading) top--;
        } else top = 0;
        top = std::clamp(top, 0, std::max(0, n - shown));
        for (int i = top; i < std::min(n, top + shown); i++) Row(options[size_t(i)], y + (i - top) * kRow, inside && i == row);
        if (n > shown) {
            const int h = shown * kRow, bar = std::max(24, h * shown / n);
            c.Box(kPanelW - 14, y, 4, h, Rgb(27, 30, 40)), c.Box(kPanelW - 14, y + (h - bar) * top / (n - shown), 4, bar, page::kMain);
        }
        // What it does, in a sentence, and when.
        if (n) {
            c.Round(kListX, kHelpY, kListW, kHelpH, 10, Rgb(14, 17, 26)), c.Round(kListX, kHelpY, kListW, kHelpH, 10, page::kMainDark, 2);
            const Option* o = inside ? &options[size_t(row)] : nullptr;
            c.Text(f, kListX + 16, kHelpY + 8, o ? o->name : kNames[section], page::kMain);
            if (o && !o->labels.empty()) c.Text(f, kListX + kListW - 16, kHelpY + 8, Seen(o->when, race), page::kDim, 2);
            int ty = kHelpY + 38;
            for (const auto& line : Lines(f, o ? o->help : kSays[section], kListW - 32)) if (ty < kHelpY + 90) c.Text(f, kListX + 16, ty, line, page::kText), ty += 27;
            // ... and what the value it stands on means: the others' words come with left and right.
            if (const size_t at = o && o->get ? size_t(std::max(0, o->get())) : 0; o && at < o->each.size() && !o->each[at].empty()) {
                const std::string value = std::string(gt2::lang::Tr(at < o->labels.size() ? o->labels[at] : o->value)) + ":";
                ty += 10, c.Box(kListX + 16, ty - 5, kListW - 32, 1, page::kMainDark);
                c.Text(f, kListX + 16, ty, value, page::kMain);
                int x = kListX + 16 + Canvas::Width(f, value + " ");
                for (const auto& line : Lines(f, o->each[at], kListW - 32, x - kListX - 16)) if (ty < kHelpY + 150) c.Text(f, x, ty, line, page::kText), ty += 27, x = kListX + 16;
            }
            std::string foot = !said.empty() ? said : o && !o->locked.empty() ? o->locked : o && o->usual >= 0 && !o->labels.empty() ? (o->get() == o->usual ? "Default setting" : "Default: " + o->labels[size_t(o->usual)]) : "";
            const bool alarm = armed || said.starts_with("Not saved");
            c.Text(f, kListX + 16, kHelpY + kHelpH - 38, Fitted(f, foot, kListW - 32), alarm ? page::kWarn : !said.empty() ? page::kGood : page::kDim);
        }
        // The buttons.
        std::string hints;
        if (capture >= 0) hints = "Press the new key     Esc  Keep the old one";
        else if (pad) hints = inside ? "{S} Change     {A} OK     {Y} Default     {LB}{RB} Section     {B} Back" : "{U} Choose     {A} Open     {B} Back to the game";
        else hints = inside ? "Left, Right  Change     Enter  OK     Del  Default     PgUp, PgDn  Section     Esc  Back" : "Up, Down  Choose     Enter  Open     Esc  Back to the game";
        c.Text(f, 24, 684, Fitted(f, hints, kPanelW - 40), page::kDim);
        const int part = inside && section == kScreen && sub < 0 && n ? options[size_t(row)].hud : -1;
        const bool drawing = section == kScreen;
        if (drawing) Schematic(part);
        else if (section == kGraphics) {
            const std::string text = race ? "Your race, live" : "Open this menu in a race to see changes live";
            const int w = Canvas::Width(f, text) + 36;
            c.Round(1264 - w, 16, w, 34, 17, Rgb(12, 15, 24)), c.Round(1264 - w, 16, w, 34, 17, race ? page::kMain : page::kMainDark, 2), c.Text(f, 1246, 20, text, page::kText, 2);
        }
        // Clear outside the panels; the edge of the big one is a blue line.
        c.Box(kPanelW - 2, 0, 2, Canvas::H, page::kMainDark);
        sent = c.px;
        const auto keep = [&](int x, int yy) {
            if (x < kPanelW) return 244u;
            if (drawing && x >= 822 && x < 1258 && yy >= 76 && yy < 364) return 244u;
            if (!drawing && section == kGraphics && yy >= 16 && yy < 50 && c.px[size_t(yy) * Canvas::W + size_t(x)] != page::kBack) return 255u;
            return race ? 0u : 150u;
        };
        for (int yy = 0; yy < Canvas::H; yy++)
            for (int x = 0; x < Canvas::W; x++) {
                uint32_t& p = sent[size_t(yy) * Canvas::W + size_t(x)];
                const uint32_t a = keep(x, yy);
                p = (p & 0xFFFFFFu) | (p == page::kBack || a < 244 ? a : 255u) << 24;
            }
    }

    // The race's picture moved to the right, so that the car stands beside the panel.
    std::vector<gt2view::DrawItem> Items(size_t& scenes) {
        std::vector<gt2view::DrawItem> items(last.begin(), scene ? last.begin() + ptrdiff_t(scene) : last.end());
        scenes = scene;
        const float aspect = window.Renderer().AspectRatio(), kx = std::min(1.f, 16.f / 9.f / aspect), ky = std::min(1.f, aspect / (16.f / 9.f));
        if (scene) {
            const float shift = kx * float(kPanelW) / float(Canvas::W);
            for (auto& it : items) for (int k = 0; k < 4; k++) it.mvp[k * 4] += shift * it.mvp[k * 4 + 3];
        }
        // Over a race in the place of the menus' pages, which it does not show: the gauges, the map and the smoke lie behind it.
        // Over a menu behind its page.
        const uint32_t kTexels = gt2view::MovieView::kTexelBase + (scene ? 0 : 2048 * 1024);
        auto& r = window.Renderer();
        if (!sent.empty()) r.UploadExternalTexture(kTexels, uint32_t(sent.size()), sent.data()), sent.clear();
        std::vector<gt2view::SceneVertex> vertices;
        for (int i : {0, 1, 2, 0, 2, 3}) {
            const bool right = i == 1 || i == 2, low = i >= 2;
            gt2view::SceneVertex v{};
            v.pos[0] = right ? kx : -kx, v.pos[1] = low ? ky : -ky, v.pos[2] = 1;
            v.texel[0] = right ? float(Canvas::W) : 0, v.texel[1] = low ? float(Canvas::H) : 0;
            v.color[0] = v.color[1] = v.color[2] = 1;
            v.flags = gt2view::kTextured | gt2view::kExternalTexture | gt2view::kReconstructedUi | gt2view::kModelClampU | gt2view::kModelClampV;
            v.page = kTexels, v.clut = uint32_t(Canvas::W) | uint32_t(Canvas::H) << 16;
            vertices.push_back(v);
        }
        r.SetVertices(vertexBase, vertices);
        gt2view::DrawItem page;
        page.firstVertex = vertexBase, page.vertexCount = 6, page.blend = gt2view::kBlendAlpha;
        page.mvp[0] = page.mvp[5] = page.mvp[10] = page.mvp[15] = 1;
        items.push_back(page);
        return items;
    }

    void Run() {
        using namespace gt2::input;
        namespace keys = gt2::keys;
        Build();
        gt2::vr::MenuTriggers triggers;
        triggers.Begin(window.Pad().pressureL2 / 255.f, window.Pad().pressureR2 / 255.f);
        bool first = true, dirty = true;
        auto controls = page::controls;
        while (!done && !window.Closed()) {
            if (!first) {
                if (!window.BeginFrame()) break;
                const bool capturing = capture >= 0;
                if (capturing) Capture();
                else {
                    if (window.MenuPressed() || window.SettingsPressed() || window.Pressed(keys::kF10)) break;
                    int up = window.Pressed(keys::kDown) - window.Pressed(keys::kUp), side = window.Pressed(keys::kRight) - window.Pressed(keys::kLeft);
                    const int holds = window.Held(keys::kDown) - window.Held(keys::kUp), slides = window.Held(keys::kRight) - window.Held(keys::kLeft);
                    held = holds || slides ? held + 1 : 0;
                    if (held > 22 && held % 4 == 0) up = holds, side = inside && !options.empty() && options[size_t(row)].slider ? slides : 0;
                    if (const int t = triggers.Update(window.Pad().pressureL2 / 255.f, window.Pad().pressureR2 / 255.f); t && !side && inside) side = t;
                    const bool back = window.KeyPressed(keys::kBack) || window.Pressed(keys::kEscape) || window.PadPressed(ps1::kCircle) || window.PadPressed(ps1::kSquare);
                    if (window.PadPressed(ps1::kL3) || window.KeyPressed(keys::kF7)) OpenRepository();
                    if (up) Go(up);
                    else if (back) Back();
                    else if (window.PadPressed(ps1::kTriangle) || window.KeyPressed(keys::kDelete)) { if (inside) Usual(); }
                    else if (window.PadPressed(ps1::kR1) || window.KeyPressed(keys::kPageDown)) Section(1);
                    else if (window.PadPressed(ps1::kL1) || window.KeyPressed(keys::kPageUp)) Section(-1);
                    else if (window.Pressed(keys::kReturn)) Accept();
                    else if (side) { if (inside) Change(side, false); else if (side > 0 && section != kResume) Accept(); }
                    else if (!(List() == kDownload && window.Field() % 30 == 0)) goto draw;
                    dirty = true;
                }
                if (capturing) dirty = true;
            }
        draw:
            if (done) break;
            if (controls != page::controls) controls = page::controls, dirty = true;
            if (dirty) {
                Build();
                if (!options.empty()) row = std::clamp(row, 0, int(options.size()) - 1);
                Draw(), dirty = false;
            }
            first = false;
            window.Input().StopFeedback();
            size_t scenes = 0;
            const auto items = Items(scenes);
            window.EndFrame(items, {}, std::chrono::nanoseconds(16'666'667), scenes);
        }
    }
};
} // namespace f10

void ShowGameMenu(GameWindow& window, const std::vector<gt2view::DrawItem>& last, size_t scene) {
    const gt2::audio::ScopedMixPause pause;
    PrepareNativeUi(window.Renderer()), window.Input().StopFeedback();
    if (vrScale < 0) vrScale = baseVrSettings.renderScale;
    std::printf("overlay: opened (desktop) at field %d\n", window.Field());
    auto menu = std::make_unique<f10::Menu>(f10::Menu{window, last, scene <= last.size() ? scene : 0});
    menu->Run();
    window.Input().StopFeedback(), window.ResetPacing();
    std::printf("overlay: closed at field %d\n", window.Field());
}

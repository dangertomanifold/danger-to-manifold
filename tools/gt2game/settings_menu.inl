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
constexpr const char* kNames[] = {"Resume", "Graphics", "Race", "Sound", "Screen", "View and replays", "Controls", "Game and units", "Cheats", "Quit",
                                  "Pad buttons", "Keyboard", "HD textures", "Download", "Pick a car", "Change game", "Add a disc"};
constexpr const char* kSays[] = {"Back to the game, exactly where you left it.", "How the game looks and how smoothly it runs.", "Rivals, laps, physics and what can go wrong.",
                                 "Engines, turbos and music.", "The gauges and everything else you see while you drive.", "The cockpit, its mirrors and the replays.",
                                 "Pad, keyboard and wheel.", "The language, the units, your garage, saves and discs.", "For playing around. None of it is needed.", "Close the game."};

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
            Option& o = Add("Quality", "Sets sharpness, picture, track and cars with one choice.");
            const auto now = [] { const G g = CurrentGraphics(); return g == G::LowSpec() ? 0 : g == G::Vanilla() ? 1 : g == G::Modern() ? 2 : 3; };
            o.labels = {"Low", "Classic", "High"}, o.get = [now] { return std::min(now(), 2); }, o.when = When::kLive;
            if (now() == 3) o.labels.push_back("Your own"), o.get = [] { return 3; };
            o.set = [this](int v) { Apply(v == 0 ? G::LowSpec() : v == 1 ? G::Vanilla() : G::Modern()); };
        }
        Head("Sharpness and smoothness");
        Graphic("Resolution", "How many pixels the game draws. Fewer is faster.", &G::outputHeight, {{720, "720p"}, {900, "900p"}, {1080, "1080p"}, {0, "Display"}}, When::kLive);
        Graphic("Scene scale", "Draws the race smaller or larger than the screen, then fits it in.", &G::renderScale,
                {{50, "50%"}, {75, "75%"}, {100, "100%"}, {125, "125%"}, {150, "150%"}, {200, "200%"}}, When::kLive);
        Graphic("Frame limit", "The most pictures a second. A limit keeps the computer cool and quiet.", &G::frameCap,
                {{0, "Display"}, {30, "30"}, {60, "60"}, {72, "72"}, {80, "80"}, {90, "90"}, {120, "120"}, {144, "144"}, {165, "165"}, {240, "240"}}, When::kResume);
        Graphic("VSync", "Keeps the picture in step with your screen.", &G::vsync, offOn, When::kResume);
        Graphic("Smooth motion", "How many frames a second the game draws.", &G::frameRate, offOn, When::kResume);
        Head("Picture");
        Graphic("Smooth textures", "How roads, walls and cars look from close by.", &G::smoothTextures, offOn, When::kLive);
        Graphic("Smooth edges (MSAA)", "Takes the steps off slanted edges.", &G::msaa, {{1, "Off"}, {2, "2x"}, {4, "4x"}, {8, "8x"}}, When::kLive);
        Graphic("Extra edge smoothing", "A cheap filter over the whole picture. Good together with MSAA off.", &G::edgeSmoothing, offOn, When::kLive);
        Graphic("Bloom", "The glow of bright things.", &G::bloom, offOn, When::kLive);
#ifndef __EMSCRIPTEN__
        Graphic("Depth of field", "Blurs the distance, as in a photograph.", &G::depthOfField, offOn, When::kLive);
#endif
        Head("Track and cars");
        Graphic("How far you see", "How much of the track is drawn ahead of you.", &G::drawDistance, reach, When::kResume);
        Graphic("Distance fade", "How the end of the view appears. Works when How far you see is set in metres.", &G::distanceFade, offOn, When::kResume);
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
        Switch("Original GT2 smoke", "The simple tyre smoke of 1999.", hudVisibility.classicSmoke, kDefaultHudVisibility.classicSmoke, When::kResume);
        Head("Models and textures");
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
        Head("Headlights");
        Switch("Headlight glow", "A soft light around the lamps.", gt2::pc::lampGlow, true, When::kResume);
        Switch("Light beams", "The beams of the headlights at night.", gt2::pc::lampVolume, true, When::kResume);
        if (Option& o = Pick("Beam quality", "How fine the beams are.", {"Normal", "High", "Ultra"}, gt2::pc::lampQuality, 0, When::kResume); !gt2::pc::lampVolume) o.locked = "Turn Light beams on first.";
        Switch("Shadows from headlights", "Shadows of the cars you light up.", gt2::pc::lampShadows, false, When::kResume);
        Head("For experts");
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
        Pick("Racing line", "Arrows on the road: the best way round, and where to brake at your speed.", {"Off", "Braking only", "All the way"}, racingLine, 0, When::kResume);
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
            for (int n : from(gt2::shell::kTyreWearScaleChoices, careerTyreWearScale, 1, o)) o.labels.push_back(n ? "x" + std::to_string(n) : "Off");
        }
        Switch("Tyre temperature", "Whether warmth changes the grip. Your car only, not in licence tests.", tyreHeat, true, When::kRace);
        Switch("Fuel is used up", "Whether your car burns fuel in a race.", fuelUse, true, When::kRace);
        Switch("Yellow flags", "What the others do when somebody crashes.", yellowFlags, true, When::kResume);
        Head("Damage");
        Switch("Dents and scratches", "Marks of crashes on the bodywork. Only for the eyes.", gt2::pc::visualDamage, true, When::kRace);
        if (Option& o = Switch("Headlights can break", "Whether a crash can break your lamps.", gt2::pc::lampDamage, true, When::kRace); !gt2::pc::visualDamage) o.locked = "Turn Dents and scratches on first.";
        Switch("Crashes hurt the car", "Whether a crash changes how the car drives.", gt2::pc::simulationDamage, false, When::kRace);
    }
    void BuildSound() {
        Pick("Engine sound", "Where the sound of engines and turbos comes from.", {"GT2", "GT4", "Hybrid", "Danger to Manifold"}, engineAudioMode, 3, When::kResume);
        Range("Engine and exhaust", "Engines and exhaust bangs of all cars. 0% is silent, 100% is normal.", engineVolume, 0, kLoudestVolume, 10, "%", 100, When::kResume);
        Range("Turbo whistle", "How loud turbos spool up. 0% is silent, 100% is normal.", spoolVolume, 0, kLoudestVolume, 10, "%", 100, When::kResume);
        Range("Blow-off", "The hiss when you lift off the throttle. 0% is silent, 100% is normal.", blowOffVolume, 0, kLoudestVolume, 10, "%", 100, When::kResume);
        Pick("Echo in tunnels", "Engines and tyres ring off the walls under a roof. Never the music.", {"Off", "Normal", "Strong"}, tunnelEcho, 1, When::kResume);
        {
            Option& o = Switch("Your car louder", "Makes your own car stand out from the rest.", gt2::pc::carSoundGain, false, When::kResume);
            (void)o;
        }
        {
            std::error_code error;
            const bool there = !gt2::gt4ModelSetRoot.empty() && std::filesystem::is_regular_file(gt2::gt4ModelSetRoot / "music/0.ads", error);
            Option& o = Add("Music", there ? "The songs of the menus and races." : "GT4's songs play once you import them from your own GT4 disc.");
            o.labels = {"GT2", "GT4", "GT2 and GT4"}, o.get = [] { return gt2::audio::musicChoice.load(); }, o.set = [](int v) { gt2::audio::musicChoice = v; }, o.usual = gt2::audio::kBothMusic, o.when = When::kResume;
        }
    }
    void BuildScreen() {
        const auto part = [&](const char* name, const char* help, bool gt2view::HudVisibility::*member, int number) {
            Switch(name, help, hudVisibility.*member, kDefaultHudVisibility.*member, When::kResume).hud = number;
        };
        using H = gt2view::HudVisibility;
        Head("Gauges");
        part("Speed, revs and gear", "Your gauges, at the bottom right.", &H::gauges, 0);
        part("Two round gauges", "Speed and revs side by side. Off shows one rev counter with figures.", &H::e46Gauges, 0);
        part("Gauges of the car's age", "Of its make or its decade. The pause menu sets them for each car.", &H::periodGauges, 0);
        part("Original GT2 gauges", "The rev counter of 1999 instead of ours.", &H::classicGauges, 0);
        part("Boost gauge", "Pressure and mixture, for cars that have the gauges.", &H::turbo, 1);
        Pick("Fuel consumption", "Beside the gauges, for the cars of your garage.", {"Off", "l/100 km", "UK mpg", "US mpg"}, consumptionUnit, 1, When::kResume);
        part("Pedals and steering", "Bars that show what you do.", &H::meters, 11);
        Head("Tyres");
        part("Tyres", "How warm and how worn each one is.", &H::tyres, 6);
        if (Option& o = Switch("Tyre gauge", "The fill is the tread that is left, the colour is the temperature.", tyreDegrees, true, When::kResume); true) {
            o.labels = {"Colour only", "With degrees"}, o.hud = 6;
            if (!tyreHeat) o.locked = "Turn Tyre temperature on first, under Race.";
        }
        Head("The race");
        part("Track map", "The track and everybody on it.", &H::map, 2);
        part("Laps and times", "Which lap it is and how long it takes.", &H::lap, 3);
        part("Records", "The record and your best lap.", &H::records, 4);
        part("Gap to your best lap", "Live, above the rev counter.", &H::lapDelta, 5);
        part("Rear-view mirror", "The small one at the top.", &H::mirror, 7);
        part("Start countdown", "The lights before the start.", &H::countdown, 10);
        Head("Messages");
        part("Messages", "Split times and news about the race.", &H::messages, 8);
        part("Warnings", "Wrong way, and trouble with the car.", &H::warnings, 9);
        Switch("Film quotes", "Lines from films when something fitting happens.", gt2::career::lines::on, true, When::kLive);
        part("Hint to skip movies", "Tells how to skip a movie.", &H::movieHint, -1);
    }
    void BuildView() {
        using C = CockpitSettings;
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
        Head("Replays");
        {
            Option& o = Add("Show the replay", "What comes first when a race is over.");
            o.labels = {"Off", "On"}, o.get = [] { return int(!gt2::pc::skipRaceReplays); }, o.set = [](int v) { gt2::pc::skipRaceReplays = !v; }, o.usual = 1, o.when = When::kRace;
        }
        {
            Option& o = Switch("Replay camera", "How replays are filmed.", tvReplays, true, When::kResume);
            o.labels = {"Original", "TV"};
        }
        Switch("Replay caption", "Names and places during a replay.", hudVisibility.replay, kDefaultHudVisibility.replay, When::kResume);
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
        Switch("D-pad in a race", "What the D-pad does while you drive.", dpadTunes, true, When::kResume).labels = {"Steering", "Dashboard"};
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
        {
            Option& o = Add("Language", "The language of the whole game.");
            o.labels = {"English", "Polski"}, o.get = [] { return int(gt2::lang::Current()); }, o.set = [](int v) { gt2::lang::Choose(gt2::lang::Language(v)); }, o.usual = 0, o.when = When::kNow;
        }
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
        Head("Garage and saves");
        Press("Saves and backups", "Copy, restore or start a career.", [this] { done = ShowCampaignManager(window); return std::string(); });
        Switch("Bigger garage", "How many cars you can own. The cars you have always stay.", gt2::pc::expandedGarage, true, When::kNow);
        Pick("Backyard events", "How often Backyard Mods surprise you when you fit them.", {"Off", "Normal", "Chaos"}, backyardEvents, 1, When::kResume);
        {
            Option& o = Add("Turbo page fix", "The turbo page of Change Parts, under Settings before a race.");
            o.labels = {"Auto", "On", "Off"}, o.get = [] { return int(gt2::pc::turboSectionFix); }, o.set = [](int v) { gt2::pc::turboSectionFix = gt2::pc::TurboSectionFix(v); }, o.usual = 0, o.when = When::kLaunch;
        }
        Head("Discs and start-up");
        if (Option& o = Open("Change game", "Switch between the Arcade and the Simulation disc.", kLeaveGame); !gameChangeAvailable) o.locked = "Needs both discs, installed and started from the disc selection.";
        if (discImportAvailable) Open("Add another disc", "Import a second disc of yours.", kImport);
        Switch("PlayStation start-up", "What you see when the game starts.", playStationIntro, true, When::kLaunch);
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
        cheat("Gold in all licences", "Also adds the prize cars you do not have. It changes your save and cannot be taken back.", 0);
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
    void Change(int by) {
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
        if (o.slider || count > 3) to = std::clamp(to, 0, count - 1);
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
        if (!o.press) { // only left and right change a value; A says it stays as it is
            armed = false;
            if (o.step || !o.labels.empty()) said.clear(), Keep("Saved. Left and right change it");
            return;
        }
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

    // ---- the picture (rally_board.h), in units of a 1920 x 1080 screen
    using Board = rally::Board;
    static constexpr double kSideX = 66, kSideW = 330, kSideStep = 76, kSideH = 64, kListX = 432, kListW = 796, kListY = 168, kRow = 57, kRowH = 50, kHelpY = 808, kHelpH = 214, kText = 27, kSmall = 24;
    static constexpr double kEdgeTop = 1356, kEdgeFoot = 1250; // the page's leaning edge: the race begins there
    static constexpr int kShown = 11;
    Board c{8, 8, 1}, ground{8, 8, 1};
    bool sending = false;
    static constexpr const rally::font::Face &kHeavy = rally::font::kBold, &kPlain = rally::font::kPlain;

    static rally::Icon SignOf(int id) {
        using I = rally::Icon;
        static constexpr I kSigns[] = {I::kPlay, I::kScreen, I::kFlag, I::kSound, I::kDial, I::kEye, I::kPad, I::kCar, I::kStar, I::kPower};
        return kSigns[std::clamp(id, 0, int(std::size(kSigns)) - 1)];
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
    void Chevron(double x, double y, rally::Ink ink) { c.Line({x - 6, y - 9}, {x + 3, y}, 4, ink), c.Line({x + 3, y}, {x - 6, y + 9}, 4, ink); }
    void Row(const Option& o, double y, bool on) {
        const double line = y + kRowH / 2 + kText * .343;
        double right = kListX + kListW - 20;
        if (o.heading) {
            const double w = c.Text(kHeavy, 30, kListX + 2, y + kRowH - 11, o.name, rally::kDark);
            c.Box(kListX + w + 20, y + kRowH - 23, kListW - w - 20, 4, rally::kRed);
            return;
        }
        const bool dead = !o.locked.empty();
        c.Plate(kListX, y, kListW, kRowH, on ? rally::kRed : dead ? rally::kPale : rally::kWhite, 4, on ? 7 : 0, rally::kDark, 0);
        const rally::Ink ink = on ? rally::kWhite : dead ? rally::kGrey : rally::kDark, strong = on ? rally::kWhite : dead ? rally::kGrey : rally::kBlue;
        if (!o.labels.empty() || !o.value.empty()) {
            const int at = o.labels.empty() ? -1 : std::clamp(o.get(), 0, int(o.labels.size()) - 1);
            const bool arrows = on && !dead && (at >= 0 || o.step);
            if (o.opens >= 0) Chevron(right - 4, y + kRowH / 2, strong), right -= 28;
            if (arrows) c.Triangle(right - 6, y + kRowH / 2, 20, 1, strong);
            if (at >= 0 || o.step) right -= 28;
            const double end = right;
            right -= c.Text(kHeavy, kText, right, line, Board::Fitted(kHeavy, kText, at >= 0 ? o.labels[size_t(at)] : o.value, 380), strong, 2);
            if (o.slider) {
                const double w = 220, x = end - 112 - w, part = w * at / std::max(1, int(o.labels.size()) - 1);
                c.Slab(x, y + kRowH / 2 - 8, w, 16, on ? rally::Rgb(120, 12, 20) : rally::kPale), c.Slab(x, y + kRowH / 2 - 8, std::max(6., part), 16, strong), right = x;
            }
            if (arrows) c.Triangle(right - 20, y + kRowH / 2, 20, -1, strong), right -= 34;
        } else if (o.opens >= 0) Chevron(right - 4, y + kRowH / 2, strong), right -= 28;
        const double room = right - kListX - 40, size = Board::Size(kHeavy, kText, o.name, room, 22);
        c.Text(kHeavy, size, kListX + 20, line, Board::Fitted(kHeavy, size, o.name, room), ink);
    }

    // The parts of the race's screen, drawn small; the chosen one is lit.
    void Schematic(int chosen) {
        constexpr double X = 1376, Y = 214, W = 500, H = 282, K = W / 408;
        using H_ = gt2view::HudVisibility;
        c.Plate(X - 16, Y - 70, W + 32, H + 86, rally::kWhite, 6, 12, rally::kDark, 0);
        c.Text(kHeavy, Board::Size(kHeavy, 30, "Your screen in a race", W, 20), X, Y - 22, "Your screen in a race", rally::kDark);
        c.Only(X, Y, W, H);
        c.Box(X, Y, W, H * .45, rally::Rgb(88, 104, 150)), c.Box(X, Y + H * .45, W, H * .55, rally::Rgb(48, 58, 52));
        c.Poly({{X + W / 2 - 8, Y + H * .45}, {X + W / 2 + 8, Y + H * .45}, {X + W / 2 + 210, Y + H}, {X + W / 2 - 210, Y + H}}, rally::Rgb(74, 78, 88));
        c.Slab(X + W / 2 - 42, Y + 172, 84, 48, rally::kWhite, 0), c.Slab(X + W / 2 - 32, Y + 156, 64, 24, rally::Rgb(40, 46, 60), 0);
        for (int i : {0, 1}) c.Box(X + W / 2 - 38 + i * 58, Y + 186, 18, 10, rally::kRed), c.Box(X + W / 2 - 36 + i * 54, Y + 220, 18, 12, rally::kDark);
        const auto on = [&](bool H_::*member) { return hudVisibility.*member; };
        // A little plate with its words; the chosen one is red, and only a red line when it is off.
        const auto plate = [&](int part, bool shown, double x, double y, double w, double h, const char* first = nullptr, const char* second = nullptr) {
            x = X + x * K, y = Y + y * K, w *= K, h *= K;
            const bool lit = part == chosen;
            if (shown) c.Plate(x, y, w, h, lit ? rally::kRed : rally::kWhite, 3);
            else if (lit) for (int i = 0; i < 4; i++) c.Box(i == 1 ? x + w - 4 : x, i == 2 ? y + h - 4 : y, i < 2 ? 4 : w, i < 2 ? h : 4, rally::kRed);
            if (!shown || !first) return;
            const rally::Ink ink = lit ? rally::kWhite : rally::kDark;
            const double size = second ? h * .36 : h * .6;
            for (const char* s : {first, second}) if (s) c.Text(kHeavy, Board::Size(kHeavy, size, s, w - 14, 9), x + w / 2, y + (second ? s == first ? h * .44 : h * .84 : h * .71), s, ink, 1, rally::kLean);
        };
        const auto dial = [&](int part, double x, double y, double r) {
            x = X + x * K, y = Y + y * K, r *= K;
            const bool lit = part == chosen;
            c.Disc(x, y, r, lit ? rally::kRed : rally::kWhite), c.Disc(x, y, r - 4, rally::kDark), c.Line({x, y}, {x + r * .5, y - r * .6}, 4, lit ? rally::kWhite : rally::kRed);
        };
        plate(3, on(&H_::lap), 10, 6, 100, 50, "Lap 1/2", "0:54.9"), plate(4, on(&H_::records), W / K - 112, 6, 100, 50, "Best", "1:22.4");
        plate(7, on(&H_::mirror), 142, 6, 124, 30);
        if (on(&H_::mirror)) c.Slab(X + 147 * K, Y + 11 * K, 114 * K, 20 * K, rally::Rgb(120, 134, 168));
        plate(8, on(&H_::messages), 134, 42, 140, 26, "Split 0:31.0");
        if (!on(&H_::countdown)) plate(10, false, 164, 74, 80, 24);
        else for (int i = 0; i < 3; i++) c.Disc(X + (182 + i * 22) * K, Y + 86 * K, 10 * K, chosen == 10 ? rally::kRed : rally::kDark), c.Disc(X + (182 + i * 22) * K, Y + 86 * K, 7 * K, i < 2 ? rally::kYellow : rally::kWhite);
        plate(9, on(&H_::warnings), 128, 102, 152, 24, "WRONG WAY");
        if (!on(&H_::tyres)) plate(6, false, W / K - 52, 72, 44, 52);
        else for (int i = 0; i < 4; i++) c.Box(X + W - (44 - i % 2 * 20) * K, Y + (76 + i / 2 * 24) * K, 14 * K, 21 * K, rally::kDark), c.Box(X + W - (42 - i % 2 * 20) * K, Y + (78 + i / 2 * 24) * K, 10 * K, 17 * K, chosen == 6 ? rally::kRed : rally::kGreen);
        if (!on(&H_::map)) plate(2, false, 8, 92, 84, 74);
        else {
            static constexpr double p[][2] = {{20, 150}, {16, 118}, {34, 100}, {56, 122}, {82, 130}, {80, 154}, {20, 150}};
            for (const double w : {10., 5.}) for (int i = 0; i < 6; i++) c.Line({X + p[i][0] * K, Y + p[i][1] * K}, {X + p[i + 1][0] * K, Y + p[i + 1][1] * K}, w, w > 6 ? rally::kDark : chosen == 2 ? rally::kRed : rally::kWhite);
            c.Disc(X + 56 * K, Y + 122 * K, 8, rally::kDark), c.Disc(X + 56 * K, Y + 122 * K, 5, rally::kYellow);
        }
        if (on(&H_::turbo)) dial(1, 38, 201, 20); else plate(1, false, 10, 178, 56, 46);
        plate(11, on(&H_::meters), 74, 196, 70, 28);
        if (on(&H_::meters)) c.Slab(X + 82 * K, Y + 202 * K, 54 * K, 6 * K, chosen == 11 ? rally::kWhite : rally::kGreen), c.Slab(X + 82 * K, Y + 212 * K, 32 * K, 6 * K, chosen == 11 ? rally::kWhite : rally::kRed);
        plate(5, on(&H_::lapDelta), W / K - 84, 130, 66, 24, "-0.4");
        if (!on(&H_::gauges)) plate(0, false, W / K - 134, 158, 128, 68);
        else {
            dial(0, W / K - 40, 192, 29);
            if (hudVisibility.e46Gauges && !hudVisibility.classicGauges) dial(0, W / K - 102, 192, 29);
            else plate(0, true, W / K - 132, 190, 56, 28, "127");
        }
        c.Everywhere();
    }

    // The line of the buttons: {A} and the like are the pad's.
    void Hints(std::string_view text, double x, double y, double room) {
        text = gt2::lang::Tr(text);
        const auto letter = [](std::string_view n) { return n == "A" || n == "B" || n == "X" || n == "Y"; };
        const auto arrows = [](std::string_view n) { return n == "U" || n == "S" || n == "D"; };
        const auto each = [&](double size, bool draw) { // gives the width
            double at = x;
            for (size_t i = 0; i < text.size();) {
                const size_t open = std::min(text.find('{', i), text.size()), close = text.find('}', open);
                const std::string_view part = text.substr(i, open - i);
                if (draw) c.Text(kHeavy, size, at, y, part, rally::kWhite);
                at += Board::Width(kHeavy, size, part);
                if (close == text.npos) break;
                const std::string_view n = text.substr(open + 1, close - open - 1);
                i = close + 1;
                const double r = size * .72, cy = y - size * .343;
                if (letter(n)) {
                    if (draw) {
                        const double cx = at + r, k = r * .46;
                        const rally::Ink ink = n == "A" ? rally::kGreen : n == "B" ? rally::kRed : n == "X" ? rally::kBlue : rally::kYellow;
                        c.Disc(cx, cy, r, rally::kWhite), c.Disc(cx, cy, r - 3, page::sonyPad ? rally::Rgb(50, 56, 70) : ink);
                        if (!page::sonyPad) c.Text(kHeavy, size * .84, cx, cy + size * .29, n, n == "Y" ? rally::kDark : rally::kWhite, 1);
                        else if (n == "A") c.Line({cx - k, cy - k}, {cx + k, cy + k}, 3, rally::Rgb(124, 178, 232)), c.Line({cx - k, cy + k}, {cx + k, cy - k}, 3, rally::Rgb(124, 178, 232));
                        else if (n == "B") c.Ring(cx, cy, k * 1.1, 3, 0, 360, rally::Rgb(240, 110, 100));
                        else if (n == "X") { const rally::Ink p = rally::Rgb(236, 150, 200); c.Line({cx - k, cy - k}, {cx + k, cy - k}, 3, p), c.Line({cx + k, cy - k}, {cx + k, cy + k}, 3, p), c.Line({cx + k, cy + k}, {cx - k, cy + k}, 3, p), c.Line({cx - k, cy + k}, {cx - k, cy - k}, 3, p); }
                        else { const rally::Ink p = rally::Rgb(110, 214, 180); c.Line({cx, cy - k * 1.2}, {cx + k * 1.1, cy + k * .7}, 3, p), c.Line({cx + k * 1.1, cy + k * .7}, {cx - k * 1.1, cy + k * .7}, 3, p), c.Line({cx - k * 1.1, cy + k * .7}, {cx, cy - k * 1.2}, 3, p); }
                    }
                    at += 2 * r + size * .3;
                    continue;
                }
                const std::string_view label = arrows(n) ? "" : Canvas::Label(n);
                const double w = arrows(n) ? size * 1.7 : Board::Width(kHeavy, size * .8, label) + size * .7;
                if (draw) {
                    c.Slab(at + 3, cy - r, w, 2 * r, rally::kWhite), c.Slab(at + 6, cy - r + 3, w - 6, 2 * r - 6, rally::Rgb(50, 56, 70));
                    const double cx = at + 3 + w / 2, t = size * .5;
                    if (n == "S" || n == "D") c.Triangle(cx - t * .75, cy, t, -1, rally::kWhite), c.Triangle(cx + t * .75, cy, t, 1, rally::kWhite);
                    if (n == "U" || n == "D") for (int s : {-1, 1}) c.Poly({{cx - t * .5, cy + s * t * .2}, {cx, cy + s * t * 1.1}, {cx + t * .5, cy + s * t * .2}}, rally::kWhite);
                    if (!label.empty()) c.Text(kHeavy, size * .8, cx, cy + size * .28, label, rally::kWhite, 1);
                }
                at += w + size * .45;
            }
            return at - x;
        };
        each(std::clamp(26 * room / std::max(1., each(26, false)), 15., 26.), true);
    }

    void Draw() {
        const bool race = scene > 0, pad = PadHints(window);
        const auto size = window.Renderer().Extent();
        const double scale = std::clamp(std::min(size.width / 1920., size.height / 1080.), .5, 1.333);
        if (ground.unit != scale || ground.W < 100) { // the page itself stays as it is
            ground = Board(1920, 1080, scale);
            ground.Dots(0, 0, 1920, 1080);
            if (race) { // clear beyond the leaning edge
                for (int y = 0; y < ground.H; y++) {
                    const double x = (kEdgeTop + (kEdgeFoot - kEdgeTop) * (y + .5) / ground.H) * scale;
                    for (int i = int(x); i < ground.W; i++) ground.px[size_t(y) * size_t(ground.W) + size_t(i)] &= 0xFFFFFFu;
                }
                ground.Line({kEdgeTop, 0}, {kEdgeFoot, 1080}, 8, rally::kDark);
            }
            ground.Swoosh(0, 560, 1920, 560);
            ground.Slab(-40, 1030, 1290, 60, rally::kDark);
            // The last column and row can be covered in part; they go on to the edge of a screen that is not 16:9.
            for (int y = 0; y < ground.H; y++) ground.px[size_t(y + 1) * size_t(ground.W) - 1] = ground.px[size_t(y + 1) * size_t(ground.W) - 2];
            std::copy_n(ground.px.end() - 2 * ground.W, ground.W, ground.px.end() - ground.W);
        }
        c = ground;
        c.Text(rally::font::kTitle, 104, 56, 120, "Game Menu", rally::kDark);
        if (const std::string version = ReleaseText(); !version.empty()) c.Text(kHeavy, 24, kListX + kListW, 120, version, rally::kGrey, 2);
        for (int i = 0; i < kSections; i++) {
            const double y = kListY + i * kSideStep, x = kSideX - (i == section && !inside ? 14 : 0), middle = y + kSideH / 2;
            const bool on = i == section;
            c.Plate(x, y, kSideW, kSideH, on ? inside ? rally::kBlue : rally::kRed : rally::kWhite, 4, on && !inside ? 7 : 0);
            c.Sign(SignOf(i), x + 42, middle, 28, on ? rally::kWhite : i == kQuit ? rally::kRed : rally::kBlue, rally::kLean);
            c.Text(kHeavy, Board::Size(kHeavy, 27, kNames[i], kSideW - 92, 18), x + 68, middle + 9, kNames[i], on ? rally::kWhite : rally::kDark, 0, rally::kLean);
        }
        const int n = int(options.size());
        double y = kListY;
        const int shown = sub >= 0 ? kShown - 1 : kShown;
        if (sub >= 0) {
            const double w = c.Text(kHeavy, 30, kListX + 2, y + 32, std::string(gt2::lang::Tr(kNames[section])) + "  /  ", rally::kGrey);
            c.Text(kHeavy, 30, kListX + 2 + w, y + 32, kNames[sub], rally::kDark), y += kRow;
        }
        if (n == 0) {
            c.Text(rally::font::kTitle, 60, kListX, y + 52, kNames[section], rally::kDark);
            double ty = y + 104;
            for (const auto& line : Board::Lines(kPlain, 30, kSays[section], kListW)) c.Text(kPlain, 30, kListX + 2, ty, line, rally::kDark), ty += 42;
        }
        if (inside) {
            top = std::clamp(top, std::max(0, row - shown + 1), row);
            if (top > 0 && row == top && options[size_t(top - 1)].heading) top--;
        } else top = 0;
        top = std::clamp(top, 0, std::max(0, n - shown));
        for (int i = top; i < std::min(n, top + shown); i++) if (!(inside && i == row)) Row(options[size_t(i)], y + (i - top) * kRow, false);
        if (inside && row < n) Row(options[size_t(row)], y + (row - top) * kRow, true); // above its neighbours, for its shadow
        if (n > shown) {
            const double h = shown * kRow - (kRow - kRowH), bar = std::max(40., h * shown / n);
            c.Box(kListX + kListW + 14, y, 10, h, rally::kPale), c.Box(kListX + kListW + 14, y + (h - bar) * top / (n - shown), 10, bar, rally::kDark);
        }
        // What it does, in a sentence, and when.
        if (n) {
            c.Box(kListX, kHelpY, kListW, kHelpH, rally::kDark);
            const double left = kListX + 24, wide = kListW - 48;
            const Option* o = inside ? &options[size_t(row)] : nullptr;
            const double when = o && !o->labels.empty() ? c.Text(kPlain, 21, left + wide, kHelpY + 34, Seen(o->when, race), rally::kSilver, 2) + 20 : 0;
            c.Text(kHeavy, 26, left, kHelpY + 35, Board::Fitted(kHeavy, 26, o ? o->name : kNames[section], wide - when), rally::kYellow);
            double ty = kHelpY + 67;
            const auto lines = Board::Lines(kPlain, kSmall, o ? o->help : kSays[section], wide);
            for (size_t i = 0; i < std::min(lines.size(), size_t(2)); i++) c.Text(kPlain, kSmall, left, ty, lines[i], rally::kWhite), ty += 30;
            // ... and what the value it stands on means: the others' words come with left and right.
            if (const size_t at = o && o->get ? size_t(std::max(0, o->get())) : 0; o && at < o->each.size() && !o->each[at].empty()) {
                ty += 6;
                double first = c.Text(kHeavy, kSmall, left, ty, std::string(gt2::lang::Tr(at < o->labels.size() ? o->labels[at] : o->value)) + ":", rally::kYellow) + 10;
                for (const auto& line : Board::Lines(kPlain, kSmall, o->each[at], wide, first)) if (ty < kHelpY + kHelpH - 36) c.Text(kPlain, kSmall, left + first, ty, line, rally::kWhite), ty += 30, first = 0;
            }
            std::string foot = !said.empty() ? said : o && !o->locked.empty() ? o->locked : o && o->usual >= 0 && !o->labels.empty() ? (o->get() == o->usual ? "Default setting" : "Default: " + o->labels[size_t(o->usual)]) : "";
            const bool alarm = armed || said.starts_with("Not saved");
            c.Text(kPlain, 21, left, kHelpY + kHelpH - 14, Board::Fitted(kPlain, 21, foot, wide), alarm ? rally::kYellow : !said.empty() ? rally::Rgb(110, 226, 140) : rally::kSilver);
        }
        // The buttons.
        std::string hints;
        if (capture >= 0) hints = "Press the new key     Esc  Keep the old one";
        else if (pad) hints = inside ? "{S} Change     {A} OK     {Y} Default     {LB}{RB} Section     {B} Back" : "{U} Choose     {A} Open     {B} Back to the game";
        else hints = inside ? "Left, Right  Change     Enter  OK     Del  Default     PgUp, PgDn  Section     Esc  Back" : "Up, Down  Choose     Enter  Open     Esc  Back to the game";
        Hints(hints, 60, 1064, 1160);
        if (section == kScreen) Schematic(inside && sub < 0 && n ? options[size_t(row)].hud : -1);
        else {
            if (!race) { // nothing to look at behind it: the sign of the section
                c.Plate(1430, 250, 360, 360, rally::kWhite, 10, 18, rally::kShade), c.Sign(SignOf(section), 1610, 430, 230, section == kQuit ? rally::kRed : rally::kBlue, rally::kLean);
            }
            if (section == kGraphics) {
                const std::string text = race ? "Your race, live" : "Open this menu in a race to see changes live";
                const double px = Board::Size(kHeavy, 26, text, 490, 18), w = Board::Width(kHeavy, px, text) + 44;
                c.Plate(1884 - w, 30, w, 48, race ? rally::kGreen : rally::kWhite, 4), c.Text(kHeavy, px, 1884 - w / 2, 54 + px * .343, text, race ? rally::kWhite : rally::kDark, 1, rally::kLean);
            }
        }
        sending = true;
    }

    // The race's picture moved to the right, so that the car stands beside the panel.
    std::vector<gt2view::DrawItem> Items(size_t& scenes) {
        std::vector<gt2view::DrawItem> items(last.begin(), scene ? last.begin() + ptrdiff_t(scene) : last.end());
        scenes = scene;
        const float aspect = window.Renderer().AspectRatio(), kx = std::min(1.f, 16.f / 9.f / aspect), ky = std::min(1.f, aspect / (16.f / 9.f));
        if (scene) {
            const float shift = kx * .67f;
            for (auto& it : items) for (int k = 0; k < 4; k++) it.mvp[k * 4] += shift * it.mvp[k * 4 + 3];
        }
        // In the store of the menus' large pictures: a race does not use it, and a menu behind this page brings its own back afterwards.
        constexpr uint32_t kTexels = gt2view::SceneRenderer::kHdMenuTexelBase;
        auto& r = window.Renderer();
        if (sending) r.UploadExternalTexture(kTexels, uint32_t(c.px.size()), c.px.data()), r.MarkHdPictureUploaded(), rally::pages++, sending = false;
        std::vector<gt2view::SceneVertex> vertices;
        for (int i : {0, 1, 2, 0, 2, 3}) {
            const bool right = i == 1 || i == 2, low = i >= 2;
            gt2view::SceneVertex v{};
            // The whole screen: on one that is not 16:9 the edge of the page goes on to the sides (or up and down).
            const float outX = (1 / kx - 1) * .5f * float(c.W), outY = (1 / ky - 1) * .5f * float(c.H);
            v.pos[0] = right ? 1.f : -1.f, v.pos[1] = low ? 1.f : -1.f, v.pos[2] = 1;
            v.texel[0] = right ? float(c.W) + outX : -outX, v.texel[1] = low ? float(c.H) + outY : -outY;
            v.color[0] = v.color[1] = v.color[2] = 1;
            v.flags = gt2view::kTextured | gt2view::kExternalTexture | gt2view::kReconstructedUi | gt2view::kModelClampU | gt2view::kModelClampV;
            v.page = kTexels, v.clut = uint32_t(c.W) | uint32_t(c.H) << 16;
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
        double shownAt = 0;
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
                    else if (side) { if (inside) Change(side); else if (side > 0 && section != kResume) Accept(); }
                    else if (!(List() == kDownload && window.Field() % 30 == 0)) goto draw;
                    dirty = true;
                }
                if (capturing) dirty = true;
            }
        draw:
            if (done) break;
            if (controls != page::controls) controls = page::controls, dirty = true;
            if (const auto size = window.Renderer().Extent(); std::min(size.width / 1920., size.height / 1080.) != shownAt) shownAt = std::min(size.width / 1920., size.height / 1080.), dirty = true;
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

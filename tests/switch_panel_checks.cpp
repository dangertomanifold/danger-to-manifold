// The switches of the pause (switch_panel.h): what is on them, the way through them, and a picture of each decade.
#include <cstdio>
#include <fstream>

#include "../tools/gt2game/switch_panel.h"
#include "gt2view/period_gauges.h"

using namespace gt2game;
static int failed = 0, passed = 0;
static void Check(bool ok, const char* what) { ok ? passed++ : failed++; if (!ok) std::printf("FAILED: %s\n", what); }
static void Save(const std::vector<uint32_t>& px, int w, int h, const std::string& path) {
    std::ofstream out(path, std::ios::binary);
    out << "P6\n" << w << " " << h << "\n255\n";
    for (const uint32_t c : px) out.put(char(c)), out.put(char(c >> 8)), out.put(char(c >> 16));
}
static size_t Different(const std::vector<uint32_t>& a, const std::vector<uint32_t>& b, int x0, int y0, int x1, int y1) { // in the box, and none outside it above the foot
    size_t in = 0, out = 0;
    for (int y = 0; y < SwitchPanel::kRadioH + 440 * 9 / 8; y++) for (int x = 0; x < SwitchPanel::W; x++) if (const size_t i = size_t(y) * SwitchPanel::W + size_t(x); a[i] != b[i]) (x >= x0 && x < x1 && y >= y0 + SwitchPanel::kRadioH && y < y1 + SwitchPanel::kRadioH ? in : out)++;
    return out ? 0 : in;
}
int main(int argc, char** argv) {
    using namespace gt2view::period;
    TrimSetup setup;
    setup.has[kTrimLights] = setup.has[kTrimMap] = setup.has[kTrimTcs] = true, setup.oneMap = "Factory ECU", setup.tcsGains = std::vector<uint8_t>(50, 1), setup.tcs = 5;
    Check(!OnPanel(setup, kTrimMap), "a car with one map has a cover there");
    Check(NextOnPanel(setup, kTrimMap, 0) == kTrimLights && NextOnPanel(setup, kTrimLights, 1) == kTrimTcs && NextOnPanel(setup, kTrimTcs, 1) == kTrimLights && NextOnPanel(setup, kTrimLights, -1) == kTrimTcs, "covers are passed over");
    setup.oneMap = nullptr, setup.has.fill(true);
    Check(!OnPanel(setup, kPanelGauges) && !OnPanel(setup, kPanelSize), "no gauges to choose: covers");
    setup.gaugeSet = 3, setup.gaugeSize = 80;
    Check(SwitchStateOf(setup, nullptr, {}, kPanelGauges, k90s).says.starts_with("GAUGES OF THE CAR, 2ND SET ") && SwitchStateOf(setup, nullptr, {}, kPanelSize, k90s).says.starts_with("GAUGE SIZE 80% "), "they say what is set");
    Check(!OnPanel(setup, kPanelLine), "no racing line, no key");
    setup.line = 1;
    Check(OnPanel(setup, kPanelLine) && SwitchStateOf(setup, nullptr, {}, kPanelLine, k90s).says.starts_with("RACING LINE: BRAKING ONLY "), "the racing line says what it shows");
    Check(!OnPanel(setup, kPanelVolume) && !OnPanel(setup, kPanelSong), "no music, no radio");
    setup.musicVolume = 0, setup.song = "GT2  3/6";
    Check(SwitchStateOf(setup, nullptr, {}, kPanelVolume, k90s).says.starts_with("MUSIC OFF ") && SwitchStateOf(setup, nullptr, {}, kPanelVolume, k90s).loud == "OFF", "volume zero is off");
    setup.musicVolume = 9;
    Check(SwitchStateOf(setup, nullptr, {}, kPanelVolume, k90s).loud == "VOL 9" && SwitchStateOf(setup, nullptr, {}, kPanelSong, k90s).says.starts_with("SONG GT2  3/6 "), "the radio says what it plays");
    int item = kPanelVolume;
    for (size_t i = 0; i < kPanelOrder.size(); i++) Check(item == kPanelOrder[size_t(i)], "the order on the panel"), item = NextOnPanel(setup, item, 1);
    Check(item == kPanelVolume, "round to the first");
    Check(SwitchDecade(k60s) == 0 && SwitchDecade(k90sVag) == 3 && SwitchDecade(kNone) == 4, "the decades");
    for (int d = 0; d < 5; d++) {
        SwitchPanel panel;
        SwitchState s;
        s.decade = d, s.has.fill(true), s.item = d == 0 ? int(kTrimMap) : d == 1 ? int(kTrimColour) : d == 2 ? int(kTrimAntilag) : d == 3 ? int(kPanelSize) : int(kPanelGauges);
        s.map = d % 4, s.antilag = d % 3, s.overrun = .2 * d, s.tcs = 1 - .2 * d, s.colour = d, s.valve = d % 2, s.lights = d != 1, s.diesel = d == 3, s.size = .125, s.says = "GAUGE SIZE 80%     This car remembers it";
        Check(panel.Step(s), "the first picture");
        Check(!panel.Step(s), "nothing to do while nothing changes");
        if (argc > 1) Save(panel.Picture(), SwitchPanel::W, SwitchPanel::H, std::string(argv[1]) + "/panel" + std::to_string(d) + ".ppm");
        const auto was = panel.Picture();
        s.colour = (s.colour + 1) % kGaugeColours, panel.Step(s);
        Check(Different(was, panel.Picture(), 666, 18, 824, 171) > 100, "a click changes the colour of the gauges' button only");
        const auto then = panel.Picture();
        s.map = (s.map + 1) % 4, panel.Step(s);
        Check(Different(then, panel.Picture(), 36, 18, 194, 171) > 100, "the name of the map on its button only");
        const auto narrow = panel.Picture();
        for (s.size = 1; panel.Step(s);) {}
        Check(Different(narrow, panel.Picture(), 315, 322, 702, 477) > 100, "the slider of the size runs in its slot only");
        const auto quiet = panel.Picture();
        for (s.volume = .8; panel.Step(s);) {}
        Check(Different(quiet, panel.Picture(), 44, 10 - SwitchPanel::kRadioH, 154, 120 - SwitchPanel::kRadioH) > 50, "the knob of the radio turns");
        s.song = "GT4  12/65", s.loud = "VOL 13", s.item = d % 2 ? int(kPanelSong) : int(kPanelVolume), panel.Step(s);
        if (argc > 1) Save(panel.Picture(), SwitchPanel::W, SwitchPanel::H, std::string(argv[1]) + "/radio" + std::to_string(d) + ".ppm");
        s.item = kTrimLights, panel.Step(s);
        const auto off = panel.Picture();
        s.abs = true, panel.Step(s);
        Check(Different(off, panel.Picture(), 729, 396, 828, 477) > 50, "the lamp of ABS on its key only");
        const auto one = panel.Picture();
        s.esp = true, s.item = d % 2 ? int(kTrimEsp) : int(kTrimAbs), panel.Step(s);
        if (argc > 1) Save(panel.Picture(), SwitchPanel::W, SwitchPanel::H, std::string(argv[1]) + "/aids" + std::to_string(d) + ".ppm");
        s.item = kTrimLights, panel.Step(s);
        Check(Different(one, panel.Picture(), 873, 396, 972, 477) > 50, "the lamp of ESP on its key only");
        s.tcs = .5;
        int steps = 0;
        while (panel.Step(s) && steps < 100) steps++;
        Check(steps > 4 && steps < 40, "the knob turns there and stops");
        const auto noLine = panel.Picture();
        s.line = (d + 1) % 2 + 1, panel.Step(s);
        Check(Different(noLine, panel.Picture(), 220, 396, 320, 477) > 30, "the lamps of the racing line on its key only");
        s.item = kPanelLine, panel.Step(s);
        if (argc > 1) Save(panel.Picture(), SwitchPanel::W, SwitchPanel::H, std::string(argv[1]) + "/line" + std::to_string(d) + ".ppm");
        s.item = kTrimLights, s.line = 0, panel.Step(s);
        const auto toMenu = panel.Picture();
        s.direct = true, panel.Step(s);
        Check(toMenu != panel.Picture(), "from the wheel it says that A goes back to the race");
        const auto see = [&](int x, int y) { return panel.Picture()[size_t(y) * SwitchPanel::W + size_t(x)] >> 24; };
        Check(!see(0, 0) && !see(SwitchPanel::W - 1, SwitchPanel::H - 1) && see(SwitchPanel::W / 2, SwitchPanel::H - 2) < 255 && see(SwitchPanel::W / 2, SwitchPanel::H - 2) > 225, "all corners are round and the race shows through a little");
        s.direct = false;
        s.has.fill(false), s.has[kTrimLights] = true, s.item = kTrimLights, s.says = "LIGHTS ON     Headlights", panel.Step(s);
        if (argc > 1) Save(panel.Picture(), SwitchPanel::W, SwitchPanel::H, std::string(argv[1]) + "/plates" + std::to_string(d) + ".ppm");
        for (int i = 0; i < 20; i++) panel.Slide(true);
        Check(panel.Shown() == 1, "out");
        for (int i = 0; i < 20; i++) panel.Slide(false);
        Check(panel.Shown() == 0, "and in");
    }
    if (argc > 1) Save(SwitchPanel::Tab(), SwitchPanel::kTabW, SwitchPanel::kTabH, std::string(argv[1]) + "/tab.ppm");
    std::printf("switch panel: %d passed, %d failed\n", passed, failed);
    return failed != 0;
}

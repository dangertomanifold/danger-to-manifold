#include <tuple>
// The race HUD's own gauges: the layout, and one frame through the real renderer. argv[1] = a picture for the background
// (optional), argv[2] = a folder for the pictures (optional). Without a Vulkan device only the layout is checked.
#include "offscreen_car_audit.h"
#include "gt2formats/png_reader.h"
#include "gt2view/hud.h"
#include "gt2view/period_gauges.h"
#include "gt2view/vk_scene_renderer.h"
#include <cstdio>
#include <filesystem>
#include <memory>
#include <string>
using namespace gt2view;
static void Require(bool ok, const char* what) { if (!ok) throw std::runtime_error(what); }

static std::vector<DrawItem> Frame(VkSceneRenderer& r, const GaugeFace& face, const GaugeState& state, float aspect, bool picture, uint32_t size) {
    constexpr uint32_t base = Hud::kVertexBase;
    std::vector<SceneVertex> v;
    auto corner = [&](float x, float y, float u, float w, uint32_t page, uint32_t clut, uint32_t flags, const std::array<uint8_t, 3>& c) {
        SceneVertex s{};
        s.pos[0] = x, s.pos[1] = y, s.pos[2] = 1, s.texel[0] = u, s.texel[1] = w, s.page = page, s.clut = clut, s.flags = flags;
        for (size_t k = 0; k < 3; k++) s.color[k] = c[k] / 255.f;
        v.push_back(s);
    };
    const float w = float(size & 0xFFFF), h = float(size >> 16);
    for (int i : {0, 1, 2, 0, 2, 3}) {
        const bool right = i == 1 || i == 2, bottom = i >= 2;
        corner(right ? 1.f : -1.f, bottom ? 1.f : -1.f, right ? w : 0, bottom ? h : 0, SceneRenderer::kMovieTexelBase, size, picture ? kTextured | kExternalTexture : 0, picture ? std::array<uint8_t, 3>{255, 255, 255} : std::array<uint8_t, 3>{100, 100, 100});
    }
    for (const GaugeQuad& q : BuildGauges(face, state, true, true))
        for (size_t i : {0, 1, 2, 0, 2, 3}) corner((aspect - (320 - q.x[i]) / 240) / aspect * 2 - 1, q.y[i] / 120 - 1, q.u[i], q.v[i], Hud::kGaugeTexelBase, uint32_t(kGaugeAtlas) | uint32_t(kGaugeAtlasH) << 16, Hud::kGaugeFlags, q.color);
    r.SetVertices(base, v);
    DrawItem back, gauges;
    back.firstVertex = base, back.vertexCount = 6, gauges.firstVertex = base + 6, gauges.vertexCount = uint32_t(v.size()) - 6, gauges.blend = kBlendAlpha;
    for (DrawItem* d : {&back, &gauges}) d->mvp[0] = d->mvp[5] = d->mvp[10] = d->mvp[15] = 1, d->cabinDepth = 3;
    return {back, gauges};
}

int main(int argc, char** argv) try {
    const GaugeFace face = GaugeFaceOf(7300, 6800, 0x1400, true);
    Require(face.thousands == 8 && face.redRpm == 6800 && face.boostTop == 2, "the faces' scales");
    Require(GaugeFaceOf(7000, 6000, 0, false) == GaugeFace{8, 6500, 0, false}, "a car without a turbo and a map");
    Require(GaugeFaceOf(7000, 6000, 0, false, false, true, true) == GaugeFace{8, 6500, 0, false}, "gauges with nothing to show");
    const auto leds = [&](double boost, double afr) { return BuildGauges(GaugeFaceOf(7300, 6800, 0x1400, true, false, true, true), {900, 6800, 1, 0, true, true, boost, afr}, false, true).size(); };
    Require(leds(1, 12) > leds(.4, 12) && leds(.4, 13.5) > leds(.4, 12) && leds(.4, 16.4) < leds(.4, 10), "the LEDs follow the values, none beyond the sensor's range");
    const auto lamp = [&](int on) { GaugeState s; s.engineLamp = on; return BuildGauges(face, s, true, true).size(); };
    Require(lamp(1) == lamp(0) + 4 && lamp(2) == lamp(1), "the engine's lamp");
    for (int on = 0; on < 3; on++) for (int fuel = 0; fuel < 3; fuel++) for (const bool misfire : {false, true}) {
        GaugeState s; s.engineLamp = on, s.fuelShort = fuel, s.misfire = misfire;
        const auto quads = BuildGauges(face, s, true, true);
        Require(quads.size() == lamp(0) + (on ? 4 : 0) + (fuel ? 2 : 0) + (misfire ? 2 : 0), "the lamps of the parts");
        for (const auto& q : quads) for (size_t i = 0; i < 4; i++) Require(q.y[i] > 115 || s.litres >= 0, "the lamps climb too high");
    }
    for (int lit = 0; lit < 27; lit++) { // ABS, TC, ESP: a lamp each, in its own place
        GaugeState s; s.aids = {lit % 3, lit / 3 % 3, lit / 9};
        size_t more = lit ? 1 : 0;
        for (int a : s.aids) more += size_t(a);
        const auto quads = BuildGauges(face, s, true, true);
        Require(quads.size() == lamp(0) + more || quads.size() == lamp(0) + more + size_t(lit != 0) + size_t(std::ranges::count(s.aids, 2)), "the lamps of the driver's aids");
        for (const auto& q : quads) for (size_t i = 0; i < 4; i++) Require(q.y[i] > 115, "they climb too high");
    }
    for (int map = 0; map <= 4; map++) { // the ECU's map
        GaugeState s; s.engineMap = map;
        Require(BuildGauges(face, s, true, true).size() == lamp(0) + (map ? 4 : 0) && BuildGauges(face, s, false, true).size() == BuildGauges(face, {}, false, true).size(), "the map's plate");
    }
    { // the tank, the consumption and every lamp at once: none covers another
        const auto near = [](double a, double b) { return std::abs(a - b) < .06; };
        Require(ConsumptionText(10, 1) == "10.0" && near(std::stod(ConsumptionText(10, 2)), 28.2) && near(std::stod(ConsumptionText(10, 3)), 23.5), "the units");
        Require(ConsumptionText(-1, 1) == "--" && ConsumptionText(400, 1) == "299" && ConsumptionText(.5, 2) == "199" && ConsumptionText(400, 3) == "0.6", "the ends of the scale");
        const auto colour = [](double l) { return ConsumptionColour(l, 50, .3, 1.2); };
        Require(colour(5) == colour(15) && colour(60) == colour(200) && colour(15)[1] > colour(15)[0] && colour(30)[1] > 220 && colour(30)[0] == 255 && colour(45)[1] == 154 && colour(60)[1] < 80, "green, yellow, orange, red");
        for (int unit = 0; unit <= 3; unit++) for (const bool tank : {false, true}) for (const double litres : {-1., .4, 48., 300.}) {
            GaugeState s; s.engineMap = unit + 1, s.engineLamp = 1, s.aids = {1, 2, 2}, s.misfire = true, s.fuelShort = 1, s.litres = tank ? 41.5 : -1, s.consumption = {unit, litres, litres, 50};
            std::vector<std::array<float, 2>> plates;
            for (const auto& q : BuildGauges(face, s, true, true)) {
                for (size_t i = 0; i < 4; i++) Require(q.x[i] > 185 && q.y[i] > 61, "a plate leaves its place");
                if (q.x[0] < 205 && q.y[0] < 165 && q.x[1] - q.x[0] > 40 && q.u[0] == 590) plates.push_back({q.y[0], q.y[2]});
            }
            Require(plates.size() == size_t(5 + tank + (unit > 0) - (tank && unit > 0)), "the plates");
            for (size_t i = 0; i < plates.size(); i++) for (size_t j = 0; j < i; j++) Require(plates[i][1] <= plates[j][0] + .01 || plates[j][1] <= plates[i][0] + .01, "a plate covers another");
        }
    }
    { // the split screen: every cluster stays in its half, clear of the tyres above it, with the texels of its small atlas
        for (int style = 0; style < period::kStyles; style++) for (const int surround : {0, 1, 2}) for (const int view : {0, 1}) {
            GaugeFace car = GaugeFaceOf(7300, 6800, 0x1400, false, false, style % 2);
            car = style ? PeriodFaceOf(car, style, true, 250, {}) : surround ? E46FaceOf(car, true, 250, {}) : car;
            if (period::OfModel(car.period)) car.surround = surround;
            GaugeState s{7000, 6800, 3, 128};
            s.size = .8 * HalfGaugeSize(car);
            const double foot = view ? 240 : 119, tyres = (view ? 0x8C : 0x1C) + 20;
            for (const auto& q : HalfGauges(BuildGauges(car, s, true, true), view)) for (size_t i = 0; i < 4; i++) {
                if (!(q.x[i] >= 0 && q.x[i] <= 320 && q.y[i] <= foot && (q.y[i] >= tyres || q.x[i] < 270))) throw std::runtime_error("split screen: style " + std::to_string(style) + " at " + std::to_string(q.x[i]) + " " + std::to_string(q.y[i]) + ", view " + std::to_string(view));
                Require(q.x[i] < 130 || q.x[i] > 190, "a split screen's gauge in the middle");
                Require(q.u[i] >= 0 && q.u[i] <= kHalfGaugeAtlas && q.v[i] >= 0 && q.v[i] <= kHalfGaugeAtlasH, "a texel beyond the small atlas");
            }
        }
        const auto atlas = HalfGaugeAtlas(std::vector<uint32_t>(size_t(kGaugeAtlas) * kGaugeAtlasH, 0x80FF4020u));
        Require(atlas.size() == size_t(kHalfGaugeAtlas) * kHalfGaugeAtlasH && atlas.front() == 0x80FF4020u && atlas[atlas.size() / 2] == 0x80FF4020u, "the small atlas keeps the colours");
    }
    const GaugeState cruise{5200, 6800, 3, 128, true, true, 1.1, 12.3, false, false, 91, true, -.34}, limit{7300, 6800, 4, 196, true, true, 1.4, 13.6, true, false, 117, true, 12.38};
    for (int digital = 0; digital < 4; digital++) for (int limitRpm = 3000; limitRpm <= 14000; limitRpm += 500)
        for (int rpm = 0; rpm <= limitRpm + 500; rpm += 50) {
            const auto quads = BuildGauges(GaugeFaceOf(limitRpm, limitRpm - 500, 0x1000, true, false, digital & 1, digital & 2), {rpm, limitRpm - 500, rpm / 1000 % 8 - 1, rpm / 10, rpm % 100 == 0, true, rpm / 1000.0 - 2, rpm / 500.0, rpm % 400 == 0, rpm % 700 == 0, rpm / 100, true, (rpm - 3000) / 37.0}, true, true);
            Require(quads.size() * 6 < 1200, "a frame's vertices");
            for (const auto& q : quads) for (size_t i = 0; i < 4; i++)
                Require(q.x[i] > 185 && q.x[i] < 322 && q.y[i] > 141 && q.y[i] < 243 && q.u[i] >= 0 && q.u[i] <= kGaugeAtlas && q.v[i] >= 0 && q.v[i] <= kGaugeAtlasH, "a quad leaves its place");
        }
    { // the course from above: a long, a deep and an open one, the cars on the road, clear of the gauges below and the times above
        for (const auto& [wide, deep, ring] : {std::tuple{3000., 900., true}, std::tuple{400., 2500., true}, std::tuple{5000., 5000., false}}) {
            std::vector<std::array<float, 2>> line;
            for (int i = 0; i < 200; i++) line.push_back({float(700 + wide / 2 * std::cos(i * .0314)), float(-900 + deep / 2 * std::sin(i * .0314))});
            const auto map = PaintCourseMap(line, ring);
            Require(map.px.size() == size_t(kMapTexelsW) * kMapTexelsH && map.w <= kMapTexelsW && map.h <= kMapTexelsH - 64, "the course's picture");
            for (const auto& p : line) Require(map.px[size_t(map.h / 2 + (p[1] - map.centreZ) * map.scale) * kMapTexelsW + size_t(map.w / 2 + (p[0] - map.centreX) * map.scale)] >> 24 > 240, "a car beside the road");
            for (const size_t mark : {size_t(0), size_t(37), size_t(120), line.size() - 1}) { // the red line lies where it was told, and nowhere else
                const auto marked = PaintCourseMap(line, ring, mark);
                const auto red = [&](size_t i) {
                    const uint32_t p = marked.px[size_t(marked.h / 2 + (line[i][1] - marked.centreZ) * marked.scale) * kMapTexelsW + size_t(marked.w / 2 + (line[i][0] - marked.centreX) * marked.scale)];
                    return (p & 255) > 150 && (p >> 8 & 255) < 120;
                };
                Require(red(mark), "the line is not at its place");
                for (size_t i = 0; i < line.size(); i++) if (std::hypot(line[i][0] - line[mark][0], line[i][1] - line[mark][1]) * marked.scale > 30) Require(!red(i), "a second line");
            }
            for (const bool over : {false, true}) {
                const auto quads = BuildCourseMap(map, {{line[0][0], line[0][1], true}, {line[90][0], line[90][1]}}, over);
                Require(quads.size() == 6, "the map and two cars");
                for (const auto& q : quads) for (size_t i = 0; i < 4; i++) Require(q.left && q.x[i] > 8 && q.x[i] < 102 && q.y[i] > 118 && q.y[i] < (over ? 198 : 238), "the map leaves its place");
            }
        }
        for (const int width : {120, kPadTagW}) for (const bool over : {false, true}) {
            const auto tag = PadTagQuad(width, kPadTagH, over, false);
            Require(tag.left && tag.x[0] >= (over ? 83 : 13) && tag.x[1] < 200 && tag.y[0] > 220 && tag.y[2] < 238, "the D-pad's sign leaves its place");
        }
        Require(BuildCourseMap(PaintCourseMap({}, true), {{0, 0, true}}, false).empty(), "no course, no map");
    }
    { // the E46 dials
        const GaugeFace slow = E46FaceOf(face, true, 185, {}), fast = E46FaceOf(face, true, 330, {1, 40, 40, 90});
        Require(slow.speedTop == 200 && slow.economyUnit == 0 && fast.speedTop == 260 && fast.economyUnit == 1 && E46FaceOf(face, false, 200, {}).speedTop == 140 && E46FaceOf(face, false, 400, {}).speedTop == 160 && E46FaceOf(face, true, 90, {}).speedTop == 120, "the E46 scales");
        for (int gauges = 0; gauges < 8; gauges++) for (int unit = 0; unit <= 3; unit++) for (int fuel = -1; fuel <= 2; fuel++) for (int speed = 0; speed <= 400; speed += 16) {
            GaugeState s{speed * 25, 6800, speed % 9 - 1, speed, true, speed % 3 > 0, .5, 12.5, speed % 5 == 0, speed % 7 == 0, 60 + speed / 6, true, speed / 9. - 20};
            s.engineLamp = speed % 3, s.engineMap = speed / 16 % 5, s.fuelShort = speed % 3, s.aids = {speed % 3, 2, speed / 4 % 3}, s.misfire = speed % 2, s.litres = fuel < 0 ? -1 : 99.9, s.fuelLow = std::max(fuel, 0), s.consumption = {unit, speed - 1., speed * 1., 50};
            const auto quads = BuildGauges(E46FaceOf(GaugeFaceOf(7300, 6800, gauges & 1 ? 0x1400 : 0, gauges & 2, false, gauges & 4, gauges & 4), unit != 2, 290, s.consumption), s, true, true);
            Require(quads.size() * 6 < 1200, "a frame's vertices");
            for (const auto& q : quads) for (size_t i = 0; i < 4; i++)
                Require((q.left ? q.x[i] > 8 && q.x[i] < 90 && q.y[i] > 194 && q.y[i] < 240 : q.x[i] > 176 && q.x[i] < 322 && q.y[i] > 80) && q.y[i] < 240 && q.u[i] >= 0 && q.u[i] <= kGaugeAtlas && q.v[i] >= 0 && q.v[i] <= kGaugeAtlasH, "an E46 quad leaves its place");
        }
    }
    { // the gauges of the decades
        using namespace period;
        Require(StyleOf(0, false) == kNone && StyleOf(2000, true) == kNone && StyleOf(1969, false) == k60s && StyleOf(1970, false) == k70s && StyleOf(1989, true) == k80s && StyleOf(1990, false) == k90s && StyleOf(1999, true) == k90sVag, "the decades");
        for (int style = k60s; style < kStyles; style++) for (int gauges = 0; gauges < 8; gauges++) for (int unit = 0; unit <= 3; unit++) for (int speed = 0; speed <= 400; speed += 16) for (const bool tampered : {false, true}) {
            GaugeState s{speed * 25, 6800, speed % 9 - 1, speed, true, speed % 3 > 0, .5, 12.5, speed % 5 == 0, speed % 7 == 0, 60 + speed / 6, true, speed / 9. - 20};
            s.engineLamp = speed % 3, s.engineMap = speed / 16 % 5, s.fuelShort = speed % 3, s.aids = {speed % 3, 2, speed / 4 % 3}, s.misfire = speed % 2, s.litres = 9.9, s.fuelLow = speed % 3, s.consumption = {unit, speed - 1., speed * 1., 50};
            s.tankShare = speed / 400., s.odometer = speed * 2499.77, s.tampered = tampered;
            GaugeFace f = PeriodFaceOf(GaugeFaceOf(7300, 6800, gauges & 1 ? 0x1400 : 0, gauges & 2, false, gauges & 4, gauges & 4), style, unit != 2, 290, s.consumption);
            f.automatic = speed / 16 % 2 && HasSelector(style);
            const auto quads = BuildGauges(f, s, true, true);
            Require(quads.size() * 6 < 1200, "a frame's vertices");
            for (const auto& q : quads) for (size_t i = 0; i < 4; i++)
                Require((q.left ? q.x[i] > 8 && q.x[i] < 90 && q.y[i] > 194 && q.y[i] < 240 : q.x[i] > (OfModel(style) ? 155 : 176) && q.x[i] < 322 && q.y[i] > (OfModel(style) ? 40 : 80)) && q.y[i] < 243 && q.u[i] >= 0 && q.u[i] <= kGaugeAtlas && q.v[i] >= 0 && q.v[i] <= kGaugeAtlasH, "a decade's quad leaves its place");
        }
    }
    std::unique_ptr<Device> device;
    try { device = std::make_unique<Device>(); } catch (const std::exception& e) { std::printf("race gauges: layout passed, no picture (%s)\n", e.what()); return 0; }
    const std::filesystem::path folder = argc > 2 ? argv[2] : std::filesystem::temp_directory_path();
    VkContext context(device->existing);
    const VkExtent2D extent{1920, 1080};
    VkSceneRenderer renderer(context, extent, VK_FORMAT_R8G8B8A8_UNORM);
    uint32_t size = 1 | 1 << 16;
    if (argc > 1) {
        const auto png = gt2::ReadPngFile(argv[1]);
        std::vector<uint32_t> px(size_t(png.width) * size_t(png.height));
        std::memcpy(px.data(), png.rgba.data(), px.size() * 4);
        renderer.UploadExternalTexture(SceneRenderer::kMovieTexelBase, uint32_t(px.size()), px.data());
        size = uint32_t(png.width) | uint32_t(png.height) << 16;
    }
    const auto upload = [&](const GaugeFace& f) {
        const auto atlas = PaintGaugeAtlas(f);
        renderer.UploadExternalTexture(Hud::kGaugeTexelBase, uint32_t(atlas.size()), atlas.data());
    };
    { // the Tuning Shop's gauges
        const GaugeFace digital = GaugeFaceOf(7300, 6800, 0x1400, true, false, true, true);
        upload(digital);
        const std::pair<const char*, GaugeState> frames[] = {{"digital-cruise.png", cruise}, {"digital-knock.png", limit}, {"digital-lift.png", {4100, 6800, 3, 101, true, true, -.62, 16.5}}, {"digital-boost.png", {6400, 6800, 3, 151, true, true, 1.4, 12.1}}};
        for (int colour = 1; colour <= 4; colour++) for (const bool harm : {false, true}) { // the player's one colour; the warnings keep theirs
            GaugeState s = harm ? limit : cruise;
            s.colour = colour;
            renderer.Draw(Frame(renderer, digital, s, 16.f / 9, argc > 1, size), (folder / ("colour-" + std::to_string(colour) + (harm ? "-knock.png" : ".png"))).string(), 0);
            renderer.WaitFrame();
        }
        for (const auto& [name, state] : frames) {
            renderer.Draw(Frame(renderer, digital, state, 16.f / 9, argc > 1, size), (folder / name).string(), 0);
            renderer.WaitFrame();
        }
    }
    upload(face);
    for (const bool warning : {false, true}) {
        const std::string path = (folder / (warning ? "gauges-limit.png" : "gauges-cruise.png")).string();
        renderer.Draw(Frame(renderer, face, warning ? limit : cruise, 16.f / 9, argc > 1, size), path, 0);
        renderer.WaitFrame();
        if (argc > 1) continue;
        const auto png = gt2::ReadPngFile(path);
        auto at = [&](double x, double y, int c) { // in the full-size layout
            if (x > 150) x = 312 + (x - 312) * .8, y = 234 + (y - 234) * .8;
            return int(png.rgba[(size_t(y * 4.5) * 1920 + size_t(1920 - (320 - x) * 4.5)) * 4 + size_t(c)]); };
        Require(std::abs(at(100, 100, 0) - 100) <= 1, "the picture behind the gauges changed");
        Require(at(292, 172, 0) < 60 && at(292, 172, 0) > 20, "the face does not darken the picture through");
        Require(at(223, 188, 0) > 200, "the lit ring");
        Require(warning == (at(266, 141.2, 0) > at(266, 141.2, 2) + 40), "the shift glow");
    }
    for (const int on : {1, 2}) {
        GaugeState s = cruise;
        s.engineLamp = on;
        renderer.Draw(Frame(renderer, face, s, 16.f / 9, argc > 1, size), (folder / (on == 1 ? "lamp-check.png" : "lamp-stop.png")).string(), 0);
        renderer.WaitFrame();
    }
    for (const bool all : {false, true}) {
        GaugeState s = cruise;
        s.aids = {2, all ? 2 : 0, all ? 1 : 0};
        if (all) s.engineMap = 2, s.engineLamp = 1, s.misfire = true, s.litres = 41.5;
        renderer.Draw(Frame(renderer, face, s, 16.f / 9, argc > 1, size), (folder / (all ? "aids-all.png" : "aids-abs.png")).string(), 0);
        renderer.WaitFrame();
    }
    {
        GaugeState s = cruise;
        s.engineLamp = 1, s.misfire = true, s.fuelShort = 1;
        renderer.Draw(Frame(renderer, face, s, 16.f / 9, argc > 1, size), (folder / "lamp-parts.png").string(), 0);
        renderer.WaitFrame();
    }
    for (int map = 1; map <= 4; map++) for (const bool e46 : {false, true}) {
        GaugeState s = cruise;
        s.engineMap = map, s.litres = 41.5, s.consumption = {1, 34, 41, 50}, s.engineLamp = map == 4;
        const GaugeFace shown = e46 ? E46FaceOf(face, true, 240, s.consumption) : face;
        upload(shown);
        renderer.Draw(Frame(renderer, shown, s, 16.f / 9, argc > 1, size), (folder / ("map-" + std::to_string(map) + (e46 ? "-e46.png" : ".png"))).string(), 0);
        renderer.WaitFrame();
    }
    upload(face);
    for (int unit = 1; unit <= 3; unit++) {
        GaugeState s = cruise;
        s.litres = 41.5, s.consumption = {unit, std::array{8., 34., 62.}[size_t(unit - 1)], std::array{26., 37., 41.}[size_t(unit - 1)], 50}, s.engineLamp = unit == 3;
        renderer.Draw(Frame(renderer, face, s, 16.f / 9, argc > 1, size), (folder / ("consumption-" + std::to_string(unit) + ".png")).string(), 0);
        renderer.WaitFrame();
    }
    { // the E46 dials
        GaugeState s = cruise;
        s.litres = 41.5, s.consumption = {1, 34, 41, 50};
        const GaugeFace e46 = E46FaceOf(face, true, 240, s.consumption);
        upload(e46);
        renderer.Draw(Frame(renderer, e46, s, 16.f / 9, argc > 1, size), (folder / "e46.png").string(), 0);
        renderer.WaitFrame();
    }
    std::printf("race gauges passed\n");
    return 0;
} catch (const std::exception& e) { std::fprintf(stderr, "race gauges FAILED: %s\n", e.what()); return 1; }

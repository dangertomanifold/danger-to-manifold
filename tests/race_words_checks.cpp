// The words of the race HUD: the letters they need, the atlas at every size of a screen, where they stand, and one frame through the
// real renderer. argv[1] = a picture for the background (optional), argv[2] = a file for the frame (optional). Without a Vulkan device only the layout is checked.
#include <tuple>
#include "offscreen_car_audit.h"
#include "gt2formats/png_reader.h"
#include "gt2view/vk_scene_renderer.h"
#include "gt2formats/translate.h"
#include "gt2view/hud.h"
#include "gt2view/race_words_layout.h"
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
using namespace gt2view;
static void Require(bool ok, const std::string& what) { if (!ok) throw std::runtime_error(what); }

static void Inside(const RaceWords& w, double left, double right, double bottom, const std::string& what) {
    Require(!w.quads.empty(), what + ": nothing drawn");
    for (const auto& q : w.quads) for (size_t k = 0; k < 4; k++) {
        Require(q.x[k] >= left && q.x[k] <= right && q.y[k] >= 0 && q.y[k] <= bottom, what + ": out of its column, " + std::to_string(q.x[k]) + " " + std::to_string(q.y[k]));
        Require(q.u[k] >= 0 && q.u[k] <= kWordAtlasW && q.v[k] >= 0 && q.v[k] <= kWordAtlasH, what + ": out of the atlas");
    }
}

int main(int argc, char** argv) try {
    std::set<char32_t> known;
    for (int i = 0; i < word_font::kWord.count; i++) known.insert(word_font::kWord.glyphs[i].code);
    for (const char32_t c : RaceWords::Decode("ABCXYZabcxyz0123456789:./-+±ĄĆĘŁŃÓŚŹŻąćęłńóśźż")) Require(known.count(c), "a letter is missing: " + std::to_string(uint32_t(c)));
    RaceWords w;
    for (const int lines : {480, 720, 768, 900, 1080, 1200, 1440, 1600, 2160, 2880}) {
        Require(w.Fit(lines / 240.), "a new size paints the atlas");
        Require(!w.Fit(lines / 240.), "the same size does not");
        Require(w.Atlas().size() == size_t(kWordAtlasW) * kWordAtlasH, "the atlas");
    }
    HudFrame f;
    f.lapCount = 99, f.lap = 88, f.position = 6, f.totalMs = 5999999, f.lapMs = 599999;
    f.mapCars.resize(6);
    f.laps = {754321, 754321, 754321, 754321, 754321, 754321}, f.resultsLapNumber = 88;
    f.recordMs = f.bestLapMs = f.licenseRecordMs = 754321, f.recordSpeed = f.bestLapSpeed = f.licenseRecordSpeed = 30000;
    for (int m = 0; m < 3; m++) f.medalMs[size_t(m)] = 754321;
    for (const auto language : {gt2::lang::Language::kEnglish, gt2::lang::Language::kPolish}) {
        gt2::lang::Use(language);
        for (const int mode : {1, 2, 3, 6, 7, 8, 9, 10}) {
            f.gameMode = mode;
            const std::string name = "mode " + std::to_string(mode);
            w.Clear(), words::Lap(w, f, 4), Inside(w, 0, 125, 125, name + ", left");
            w.Clear(), words::Records(w, f, 4), Inside(w, 200, 320, 125, name + ", right");
        }
    }
    // A note lets the road through: nothing of its plate lies on another part of it, and its letters are solid.
    w.Fit(4.5), w.Clear(), words::Note(w, 160, 90, {{RaceWords::kMessage, "1", RaceWords::kDark}}, RaceWords::kWhite, RaceWords::kTeal);
    Require(std::abs(int(w.Atlas()[8 * kWordAtlasW + 136] >> 24) - int(std::lround(255 * kSeeThrough))) < 2 && w.Atlas()[8 * kWordAtlasW + 8] >> 24 == 255, "the two kinds of plates");
    int once = 0, letters = 0;
    for (double y = 85; y < 115; y += .13) for (double x = 140; x < 185; x += .13) {
        int plates = 0;
        for (const auto& q : w.quads) {
            if (q.v[0] != 8 || q.v[2] != 8 || q.u[0] < 128 || q.u[1] > 144 || y < q.y[0] || y >= q.y[2]) continue; // without the smoothed edges
            const double t = (y - q.y[0]) / (q.y[2] - q.y[0]), left = q.x[0] + (q.x[3] - q.x[0]) * t, right = q.x[1] + (q.x[2] - q.x[1]) * t;
            plates += x >= left && x < right;
        }
        Require(plates <= 1, "a plate on a plate"), once += plates;
    }
    for (const auto& q : w.quads) letters += q.v[0] != 8;
    Require(once > 2000 && letters == 1, "the note");
    Require(SeeThrough(0xFF0000FFu, 0xFFFFFFFFu) == 0xFF0000FFu && SeeThrough(0xFFFFFFFFu, 0xFFFFFFFFu) >> 24 == 194, "the letters and the plate of a picture");
    std::unique_ptr<Device> device;
    try { device = std::make_unique<Device>(); } catch (const std::exception& e) { std::printf("race words: layout passed, no picture (%s)\n", e.what()); return 0; }
    VkContext context(device->existing);
    VkSceneRenderer renderer(context, VkExtent2D{1920, 1080}, VK_FORMAT_R8G8B8A8_UNORM);
    uint32_t size = 1 | 1 << 16;
    if (argc > 1) {
        const auto png = gt2::ReadPngFile(argv[1]);
        std::vector<uint32_t> px(size_t(png.width) * size_t(png.height));
        std::memcpy(px.data(), png.rgba.data(), px.size() * 4);
        renderer.UploadExternalTexture(SceneRenderer::kMovieTexelBase, uint32_t(px.size()), px.data()), size = uint32_t(png.width) | uint32_t(png.height) << 16;
    }
    f.gameMode = 2, f.lapCount = 5, f.lap = 3, f.totalMs = 231455, f.lapMs = 42264, f.laps = {95321, 93870}, f.resultsLapNumber = 2, f.recordMs = 83412, f.bestLapMs = 93870, f.startTimer = 200;
    w.Fit(4.5), w.Clear(), words::Lap(w, f, 10), words::Records(w, f, 10), words::Start(w, f, 110);
    renderer.UploadExternalTexture(Hud::kWordTexelBase, uint32_t(w.Atlas().size()), w.Atlas().data());
    std::vector<SceneVertex> v;
    const auto corner = [&](float x, float y, float u, float t, uint32_t page, uint32_t clut, uint32_t flags, std::array<uint8_t, 3> c) {
        SceneVertex s{};
        s.pos[0] = x, s.pos[1] = y, s.pos[2] = 1, s.texel[0] = u, s.texel[1] = t, s.page = page, s.clut = clut, s.flags = flags;
        for (size_t k = 0; k < 3; k++) s.color[k] = c[k] / 255.f;
        v.push_back(s);
    };
    for (int i : {0, 1, 2, 0, 2, 3}) {
        const bool right = i == 1 || i == 2, bottom = i >= 2;
        corner(right ? 1.f : -1.f, bottom ? 1.f : -1.f, right ? float(size & 0xFFFF) : 0, bottom ? float(size >> 16) : 0, SceneRenderer::kMovieTexelBase, size, argc > 1 ? kTextured | kExternalTexture : 0, argc > 1 ? std::array<uint8_t, 3>{255, 255, 255} : std::array<uint8_t, 3>{100, 100, 100});
    }
    for (const auto& q : w.quads) for (size_t i : {0, 1, 2, 0, 2, 3}) {
        const float x = q.edge == RaceWords::kLeft ? q.x[i] * 4.5f : q.edge == RaceWords::kRight ? 1920 - (320 - q.x[i]) * 4.5f : 960 + (q.x[i] - 160) * 4.5f;
        corner(x / 960 - 1, q.y[i] / 120 - 1, q.u[i], q.v[i], Hud::kWordTexelBase, uint32_t(kWordAtlasW) | uint32_t(kWordAtlasH) << 16, Hud::kGaugeFlags, q.color);
    }
    renderer.SetVertices(Hud::kVertexBase, v);
    DrawItem back, front;
    back.firstVertex = Hud::kVertexBase, back.vertexCount = 6, front.firstVertex = Hud::kVertexBase + 6, front.vertexCount = uint32_t(v.size()) - 6, front.blend = kBlendAlpha;
    for (DrawItem* d : {&back, &front}) d->mvp[0] = d->mvp[5] = d->mvp[10] = d->mvp[15] = 1, d->cabinDepth = 3;
    const std::string path = argc > 2 ? argv[2] : (std::filesystem::temp_directory_path() / "race-words.png").string();
    renderer.Draw({back, front}, path, 0);
    renderer.WaitFrame();
    const auto png = gt2::ReadPngFile(path);
    int white = 0, red = 0;
    for (size_t i = 0; i + 3 < png.rgba.size(); i += 4) {
        const int r = png.rgba[i], g = png.rgba[i + 1], b = png.rgba[i + 2];
        white += r > 250 && g > 250 && b > 250, red += std::abs(r - 236) < 4 && std::abs(g - 42) < 4 && std::abs(b - 48) < 4;
    }
    Require(white > 60000 && red > 10000, "the plates and the letters are not in the picture: " + std::to_string(white) + " " + std::to_string(red));
    std::puts("race words: ok");
    return 0;
} catch (const std::exception& e) { std::fprintf(stderr, "race words: %s\n", e.what()); return 1; }

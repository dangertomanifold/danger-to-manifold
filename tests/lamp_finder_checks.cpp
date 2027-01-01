// The headlamps' light comes from the bodywork, never from the air above a low bonnet (src/gt2view/lamp_finder.h).
// With a disc image as argv[1]: also every car on it.
#include <cmath>
#include <iostream>
#include <stdexcept>

#include "gt2vfs/disc_image.h"
#include "gt2vfs/gtfs.h"
#include "gt2view/lamp_finder.h"
using namespace gt2;
using namespace gt2view;
static void Check(bool ok, const std::string& what) { if (!ok) throw std::runtime_error(what); }
static void Quad(std::vector<SceneVertex>& out, std::array<std::array<float, 3>, 4> p) {
    for (int k : {0, 1, 2, 0, 2, 3}) { SceneVertex v{}; std::copy(p[size_t(k)].begin(), p[size_t(k)].end(), v.pos); out.push_back(v); }
}
static float Gap(const LampFit& fit, std::span<const SceneVertex> body) { return fit.nose - .008f - NoseAt(body, fit.offset, fit.height); }

int main(int argc, char** argv) try {
    std::vector<SceneVertex> low; // a bumper up to 0.45 m, a flat bonnet, a windscreen up to 1.3 m
    Quad(low, {{{-.9f, .2f, -2.3f}, {.9f, .2f, -2.3f}, {.9f, .45f, -2.3f}, {-.9f, .45f, -2.3f}}});
    Quad(low, {{{-.9f, .45f, -2.3f}, {.9f, .45f, -2.3f}, {.9f, .7f, -.8f}, {-.9f, .7f, -.8f}}});
    Quad(low, {{{-.9f, .7f, -.8f}, {.9f, .7f, -.8f}, {.9f, 1.3f, 0}, {-.9f, 1.3f, 0}}});
    const LampFit hanging{.66f, .8f, 2.3f}, seated = SeatLamps(hanging, low, 2.3f - .15f);
    Check(Gap(hanging, low) > 1.f, "the guess hangs in the air");
    Check(std::abs(Gap(seated, low)) < .11f && seated.height < .5f && seated.nose > 2.1f, "the lamps sit on the nose");
    const LampFit good{.6f, .4f, 2.3f}, kept = SeatLamps(good, low, 2.2f);
    Check(kept.height == good.height && std::abs(Gap(kept, low)) < .01f && std::abs(kept.lean[0]) < .01f, "a good guess stays");
    std::vector<SceneVertex> slanted;
    Quad(slanted, {{{0, .2f, -2.3f}, {.9f, .2f, -1.85f}, {.9f, .8f, -1.85f}, {0, .8f, -2.3f}}});
    const LampFit along = SeatLamps(good, slanted, 1.8f);
    Check(std::abs(along.lean[0] + .5f) < .02f && std::abs(along.lean[1]) < .02f && std::abs(Gap(along, slanted)) < .01f, "the light lies along a slanted lamp");

    if (argc > 1) {
        const DiscImage disc(argv[1]);
        const GtfsVolume vol(disc, GtfsVolume::Source::DiscOnly);
        int cars = 0, lit = 0;
        for (const auto& file : vol.Files()) {
            const auto end = file.path.find(".cno");
            if (file.path.rfind("carobj/", 0) || end == std::string::npos) continue;
            const std::string path = file.path.substr(0, end), id = path.substr(7);
            CarMeshOptions options;
            options.wheels = false;
            std::vector<SceneVertex> body;
            for (const auto& v : BuildCarMesh(ParseCarModel(vol.Read(path + ".cdo")), options)) { SceneVertex s{}; std::copy(v.pos, v.pos + 3, s.pos); body.push_back(s); }
            const auto found = FindLamps(ParseCarTexture(vol.Read(path + ".cdp")), ParseCarModel(vol.Read(path + ".cno")), ParseCarTexture(vol.Read(path + ".cnp")), body);
            cars++;
            if (!found) continue;
            lit++;
            Check(Gap(*found, body) > -.01f && Gap(*found, body) < .11f, id + ": the lamps are off the body");
            if (id == "acoen") Check(std::abs(found->height - .43f) < .04f && std::abs(found->offset - .51f) < .06f, "the Cosmo's lamps");
        }
        Check(lit > cars * 9 / 10, "lamps of most cars");
        std::cout << lit << " of " << cars << " cars\n";
    }
    std::cout << "lamp finder: OK\n";
} catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }

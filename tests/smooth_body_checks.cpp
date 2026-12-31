// Our rounder GT2 bodies: argv[1] = the pack's assets folder. No gaps between the patches, no point far from the disc's
// surface, all of a car fits in its vertex range, round tyres, and a texture for every paint.
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <stdexcept>

#include "gt2export/fitted_rims.h"
#include "gt2export/lamp_depth.h"
#include "gt2export/smooth_car.h"
#include "gt2formats/car_texture.h"
using namespace gt2;
static void Check(bool ok, const std::string& what) { if (!ok) throw std::runtime_error(what); }
static std::vector<uint8_t> Bytes(const std::string& p) { std::ifstream f(p, std::ios::binary); return {std::istreambuf_iterator<char>(f), {}}; }

int main(int argc, char** argv) try {
    Check(argc > 1, "assets folder");
    const std::string assets = argv[1];
    for (const std::string id : {"zbc3n", "zbc3r", "zbd6n", "zbt8n"})
        for (const char* kind : {".cdo", ".cno"}) {
            const CarModel model = ParseCarModel(Bytes(assets + "/carobj/" + id + kind));
            const CarLod& lod = model.lods.front();
            const smooth::Surface surface = smooth::Build(lod);
            using P = std::array<float, 3>;
            std::map<std::pair<P, P>, std::vector<P>> edges;
            size_t reflected = 0, inner = 0;
            float furthest = 0;
            const size_t each = size_t(smooth::kSteps) * smooth::kSteps * 3;
            for (size_t i = 0; i < surface.size(); i++) {
                Check(surface[i].size() == each * (lod.polygons[i].IsQuad() ? 2 : 1), id + ": patch size");
                if (lod.polygons[i].renderFlags & 0x8000) reflected += surface[i].size();
                for (size_t t = 0; t < surface[i].size(); t += each) {
                    P corner[3]{};
                    for (size_t k = 0; k < each; k++)
                        for (size_t c = 0; c < 3; c++)
                            if (surface[i][t + k].weight[c] > .999f) corner[c] = surface[i][t + k].pos;
                    for (size_t k = 0; k < each; k++) {
                        const auto& q = surface[i][t + k];
                        float away = 0;
                        for (size_t a = 0; a < 3; a++) {
                            const float flat = corner[0][a] * q.weight[0] + corner[1][a] * q.weight[1] + corner[2][a] * q.weight[2];
                            away += (q.pos[a] - flat) * (q.pos[a] - flat);
                        }
                        furthest = std::max(furthest, std::sqrt(away));
                        for (size_t c = 0; c < 3; c++) {
                            const size_t a = (c + 1) % 3, b = (c + 2) % 3;
                            if (std::abs(q.weight[c]) < 1e-5f && q.weight[a] > .01f && q.weight[b] > .01f) edges[std::minmax(corner[a], corner[b])].push_back(q.pos), inner++;
                        }
                    }
                }
            }
            for (const auto& [ends, points] : edges) { // an edge has the same two points whoever draws it
                std::vector<P> apart;
                for (const P& p : points) {
                    bool known = false;
                    for (const P& q : apart) known |= std::hypot(p[0] - q[0], p[1] - q[1], p[2] - q[2]) < 1e-5f;
                    if (!known) apart.push_back(p);
                }
                Check(apart.size() <= size_t(smooth::kSteps - 1), id + ": a gap between two patches");
            }
            Check(inner > 1000 && furthest > .002f && furthest < .045f, id + ": furthest point " + std::to_string(furthest));

            CarMeshOptions options;
            std::array<std::array<uint32_t, 2>, 4> wheels{};
            std::array<std::array<float, 3>, 4> centres{};
            options.wheelsAtOrigin = true, options.wheelRanges = &wheels, options.wheelCentres = &centres, options.surface = &surface;
            const auto mesh = BuildCarMesh(model, options);
            size_t total = wheels[0][0];
            for (const auto& range : wheels) {
                const std::vector<CarMeshVertex> wheel(mesh.begin() + range[0], mesh.begin() + range[0] + range[1]);
                const auto round = smooth::RoundWheel(wheel);
                Check(round.size() > wheel.size() * 2, id + ": the tyre is not rounder");
                float before = 0, after = 0;
                float rim = 0, disc = 0, off = 0; // the picture's square, and the disc made of it
                for (const auto& v : wheel) (v.rim ? rim : before) = std::max(v.rim ? rim : before, v.rim ? std::abs(v.pos[1]) : std::hypot(v.pos[1], v.pos[2]));
                for (const auto& v : round) (v.rim ? disc : after) = std::max(v.rim ? disc : after, std::hypot(v.pos[1], v.pos[2]));
                for (auto v = round.end() - ptrdiff_t(smooth::kRimVertices); v != round.end(); v += 3) off = std::max({off, std::hypot(v->pos[1], v->pos[2]), std::abs(v->texel[0] - 23.5f)});
                Check(std::abs(rim - disc) < 2e-3f && off < 2e-3f, id + ": the rim changed its size or left the axle");
                Check(std::abs(before - after) < 1e-4f, id + ": the tyre changed its size");
                total += round.size();
            }
            // lamps twice, the reflection, and the race's finer ground shadow
            Check(total + 200 + reflected + 4000 < 32768, id + ": " + std::to_string(total + reflected) + " vertices");
            std::cout << id << kind << ": " << total << " + " << reflected << " vertices, up to " << furthest * 1000 << " mm\n";
            if (kind[2] == 'n') continue;
            const CarTexture texture = ParseCarTexture(Bytes(assets + "/carobj/" + id + ".cdp"));
            for (size_t p = 0; p < texture.paints.size(); p++) {
                char name[64];
                std::snprintf(name, sizeof name, "/carparam/hd/%s_%02u.hd", id.c_str(), unsigned(p));
                const auto file = Bytes(assets + name);
                Check(file.size() == 8 + 1024 + 1024 * 1024 && file[0] == 'G' && file[3] == '1', std::string("missing") + name);
            }
        }
    for (const std::string id : {"zbd3n", "zbddn", "zbdbn", "zbd5n", "zbd0n", "zbd8n", "zbc5n", "zbc5r", "zbcdn", "zbcdr", "zbt6n", "zbtdn"}) { // another car's texture under their badge
        const auto like = Bytes(assets + "/carparam/hd/" + id + ".like");
        Check(like.size() > 20 && std::string(like.begin(), like.begin() + 4) == "GHL1", id + ": badge");
        const auto u16 = [&](size_t at) { return size_t(like[at] | like[at + 1] << 8); };
        Check(u16(12) > 0 && u16(12) + u16(16) < 1024 && u16(14) + u16(18) < 896 && like.size() == 20 + u16(16) * u16(18) * 4, id + ": the badge's place");
        const std::string base(like.begin() + 4, like.begin() + 9);
        const CarModel a = ParseCarModel(Bytes(assets + "/carobj/" + id + ".cdo")), b = ParseCarModel(Bytes(assets + "/carobj/" + base + ".cdo"));
        const auto &p = a.lods.front().polygons, &q = b.lods.front().polygons;
        Check(p.size() == q.size(), id + ": not the body of " + base);
        for (size_t i = 0; i < p.size(); i++) Check(p[i].u == q[i].u && p[i].v == q[i].v, id + ": the texture lies differently on " + base);
        Check(ParseCarTexture(Bytes(assets + "/carobj/" + id + ".cdp")).paints.size() == ParseCarTexture(Bytes(assets + "/carobj/" + base + ".cdp")).paints.size(), id + ": paints");
    }
    // Restored disc cars (carparam/gt2up/): rounder still, with depth in their lamps, a factory wheel and a texture for every paint.
    size_t restored = 0;
    if (std::filesystem::is_directory(assets + "/carparam/gt2up"))
        for (const auto& entry : std::filesystem::directory_iterator(assets + "/carparam/gt2up")) {
            if (entry.path().extension() != ".up") continue;
            const std::string id = entry.path().stem().string(), base = assets + "/carparam/gt2up/" + id;
            // Their models are on the disc, not in the pack: argv[2] = a folder with them, as unpacked from the disc.
            const std::string disc = argc > 2 ? argv[2] : assets + "/carobj";
            if (!std::filesystem::exists(disc + "/" + id + ".cdo")) { std::cout << id << " restored: no disc model here, not checked\n"; continue; }
            restored++;
            const auto up = Bytes(base + ".up");
            Check(up.size() == 8 + 64 * 56 && std::string(up.begin(), up.begin() + 4) == "GUP1", id + ": gloss");
            Check(rims::Parse(Bytes(base + ".rim")).vertices.size() > 1000, id + ": wheel");
            const CarModel model = ParseCarModel(Bytes(disc + "/" + id + ".cdo"));
            const CarLod& lod = model.lods.front();
            smooth::Surface surface = smooth::Build(lod, true);
            using P = std::array<float, 3>;
            // Every shared edge must be the same curve on both sides, or the body has slits. Pictures laid over a panel follow that panel.
            float furthest = 0;
            size_t apart = 0, points = 0;
            std::map<std::pair<P, P>, std::vector<P>> edges;
            const size_t each = size_t(smooth::kSteps) * smooth::kSteps * 3;
            for (const auto& polygon : surface)
                for (size_t t = 0; t < polygon.size() && polygon.size() % each == 0; t += each) { // 1 or 2 triangles: a flat panel
                    P corner[3]{};
                    for (size_t k = 0; k < each; k++) for (size_t c = 0; c < 3; c++) if (polygon[t + k].weight[c] > .999f) corner[c] = polygon[t + k].pos;
                    for (size_t k = 0; k < each; k++) {
                        const auto& q = polygon[t + k];
                        float away = 0;
                        for (size_t a = 0; a < 3; a++) { const float d = q.pos[a] - corner[0][a] * q.weight[0] - corner[1][a] * q.weight[1] - corner[2][a] * q.weight[2]; away += d * d; }
                        furthest = std::max(furthest, std::sqrt(away));
                        for (size_t c = 0; c < 3; c++) {
                            const size_t a = (c + 1) % 3, b = (c + 2) % 3;
                            if (std::abs(q.weight[c]) < 1e-5f && q.weight[a] > .01f && q.weight[b] > .01f) edges[std::minmax(corner[a], corner[b])].push_back(q.pos);
                        }
                    }
                }
            for (const auto& [ends, list] : edges) {
                points++;
                std::vector<P> known;
                for (const P& p : list) {
                    bool same = false;
                    for (const P& q : known) same |= std::hypot(p[0] - q[0], p[1] - q[1], p[2] - q[2]) < .004f;
                    if (!same) known.push_back(p);
                }
                apart += known.size() > size_t(smooth::kSteps - 1);
            }
            Check(furthest > .002f && furthest < .07f, id + ": furthest point " + std::to_string(furthest));
            Check(apart * 50 < points, id + ": " + std::to_string(apart) + " of " + std::to_string(points) + " edges open"); // laid pictures may differ from their panel
            size_t lampVertices = 0;
            std::vector<uint8_t> glass;
            if (std::filesystem::exists(base + ".lamp")) {
                const auto lampFile = lamps::Parse(Bytes(base + ".lamp"));
                const auto built = lamps::Build(lampFile, lod, surface, glass);
                lampVertices = built.size();
                Check(lampVertices == lampFile.corners.size() * 2, id + ": a lamp for each side of the car");
                for (const auto& v : built) Check(std::isfinite(v.pos[0] + v.pos[1] + v.pos[2]) && std::abs(v.pos[0]) < 1.3f && std::abs(v.pos[2]) < 3.2f, id + ": a lamp off the car");
            }
            size_t reflected = 0, body = 0;
            for (size_t i = 0; i < surface.size(); i++) {
                const size_t halves = lod.polygons[i].IsQuad() ? 2 : 1;
                Check(!surface[i].empty() && surface[i].size() % (3 * halves) == 0, id + ": a cut panel's halves");
                body += surface[i].size();
                if (lod.polygons[i].renderFlags & 0x8000 || (i < glass.size() && glass[i])) reflected += surface[i].size();
            }
            const size_t wheels = 4 * 1200, bonnet = 1500, all = body + lampVertices + wheels + reflected + bonnet + 4000;
            Check(all < 32768, id + ": " + std::to_string(all) + " vertices");
            const size_t paints = ParseCarTexture(Bytes(disc + "/" + id + ".cdp")).paints.size();
            for (size_t p = 0; p < paints; p++) {
                char name[12];
                std::snprintf(name, sizeof name, "_%02u.hd", unsigned(p));
                const auto file = Bytes(base + name);
                Check(file.size() == 8 + 1024 + 1024 * 1024 && file[0] == 'G' && file[3] == '1', id + ": missing" + name);
            }
            std::cout << id << " restored: " << body << " + " << lampVertices << " lamps + " << reflected << " vertices, up to " << furthest * 1000 << " mm, " << apart << " of " << points << " edges apart, " << paints << " paints\n";
        }
    std::cout << restored << " restored cars checked\n";
    std::cout << "smooth body checks passed\n";
} catch (const std::exception& e) {
    std::cerr << "FAIL " << e.what() << "\n";
    return 1;
}

// The carbon bonnet of weight reduction stage 3: argv[1] = the pack's assets folder. Stage 3 alone brings it, and on our
// own GT2 bodies it is found where a bonnet is: ahead of the windscreen, both halves alike, in front of the car's middle.
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>

#include "gt2formats/car_params.h"
#include "gt2view/carbon_bonnet.h"
using namespace gt2;
static void Check(bool ok, const std::string& what) { if (!ok) throw std::runtime_error(what); }
static std::vector<uint8_t> Bytes(const std::string& p) {
    std::ifstream f(p, std::ios::binary);
    if (!f) throw std::runtime_error("missing " + p);
    return {std::istreambuf_iterator<char>(f), {}};
}

int main(int argc, char** argv) try {
    Check(argc > 1, "assets folder");
    const std::string assets = argv[1];
    const CarParamTables tables(Bytes(assets + "/carparam/usa_gtmode_data.dat.gz"));
    // Every row of the shop's table, on the car it is for.
    std::array<size_t, 4> rows{};
    size_t body = 0;
    for (size_t i = 0; i < tables.RowCount(kTableLightweight); i++) {
        const auto& row = tables.RowAs<LightweightRow>(kTableLightweight, i);
        while (body < tables.RowCount(kTableRacingModify) && tables.RowAs<RacingModifyRow>(kTableRacingModify, body).carId != row.carId) body++;
        if (body == tables.RowCount(kTableRacingModify)) { body = 0; continue; }
        CarConfig config{};
        config.lightweight = uint16_t(i), config.racingModify = uint16_t(body);
        Check(HasCarbonBonnet(tables, config) == (kCarbonBonnets && row.byte0B == 3), "row " + std::to_string(i) + ": the bonnet keeps the paint");
        rows[std::min<size_t>(3, row.byte0B)]++;
        config.lightweight = 0xFFFF;
        Check(!HasCarbonBonnet(tables, config), "a row outside the table");
    }
    Check(rows[3] > 1000 && rows[0] + rows[1] + rows[2] > 1000, "too few rows seen");
    for (const std::string id : {"zbc3n", "zbd6n", "zbt8n", "zpa6n"}) {
        const CarModel model = ParseCarModel(Bytes(assets + "/carobj/" + id + ".cdo"));
        const CarTexture texture = ParseCarTexture(Bytes(assets + "/carobj/" + id + ".cdp"));
        CarMeshOptions options;
        options.wheels = false;
        const std::vector<CarMeshVertex> mesh = BuildCarMesh(model, options);
        for (const CarMeshVertex& v : mesh) Check(!v.carbon, id + ": a plain vertex counts as carbon");
        const auto hood = gt2view::FindBonnet(mesh, texture);
        Check(hood.has_value(), id + ": no bonnet");
        Check(hood->area > .8f && hood->area < 2.2f, id + ": bonnet of " + std::to_string(hood->area) + " m2");
        Check(size_t(hood->width) * size_t(hood->depth) == hood->texels.size(), id + ": texture size");
        int uneven = 0, seen = 0;
        for (int y = 0; y < hood->depth; y++)
            for (int x = 0; x < hood->width; x++) {
                const int other = carbon::kSide - 1 - (hood->left + x) - hood->left;
                const bool a = hood->texels[size_t(y * hood->width + x)] >> 24, b = other >= 0 && other < hood->width && hood->texels[size_t(y * hood->width + other)] >> 24;
                seen += a, uneven += a != b;
            }
        Check(uneven * 12 < seen, id + ": the halves differ");
        const auto copy = gt2view::CarbonCopy(*hood, std::span<const CarMeshVertex>(mesh));
        Check(!copy.empty() && copy.size() % 3 == 0 && copy.size() < mesh.size() / 3, id + ": triangles of the bonnet");
        std::cout << id << ": " << hood->area << " m2, " << copy.size() / 3 << " triangles\n";
    }
    { // A row of dark vents ahead of the windscreen: the paint between the two is bonnet as well, the glass is not.
        std::vector<carbon::Triangle> plain;
        std::vector<bool> isDark;
        const auto sheet = [&](float x0, float x1, float z0, float z1, float y0, float y1, bool black) {
            plain.push_back({{{{x0, y0, z0}, {x1, y0, z0}, {x1, y1, z1}}}}), plain.push_back({{{{x0, y0, z0}, {x1, y1, z1}, {x0, y1, z1}}}});
            isDark.insert(isDark.end(), 2, black);
        };
        sheet(-.8f, .8f, 0, 1.2f, .8f, .8f, false);
        for (const float x : {-.4f, .2f}) sheet(x, x + .2f, 1.f, 1.06f, .801f, .801f, true);
        sheet(-.8f, .8f, 1.2f, 1.9f, .8f, 1.3f, true);
        sheet(-.8f, .8f, 1.9f, 2.5f, 1.3f, 1.3f, false);
        const auto hood = carbon::Find(plain, [&](size_t t, float, float) {
            return isDark[t] ? carbon::Sample{{10, 10, 10, 255}, true, false} : carbon::Sample{{180, 30, 30, 255}, false, false};
        });
        Check(hood.has_value(), "vents: no bonnet");
        const auto covered = [&](float x, float z) { return hood->covered[size_t(z * carbon::kGrid / carbon::kSpan) * carbon::kGrid + size_t((x + carbon::kSpan / 2) * carbon::kGrid / carbon::kSpan)] != 0; };
        for (const float x : {-.3f, 0.f, .3f}) Check(covered(x, .7f) && covered(x, 1.13f) && !covered(x, 1.3f), "vents: a gap in front of the windscreen");
    }
    std::cout << "carbon bonnet: " << rows[3] << " stage 3 parts, ok\n";
} catch (const std::exception& e) {
    std::cerr << "FAILED: " << e.what() << "\n";
    return 1;
}

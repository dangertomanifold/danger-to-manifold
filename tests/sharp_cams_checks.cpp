// The sharp cams of the player's cars, on every NA tune and turbo kit of the tables: the bottom goes, the peak power stays, a small turbo fills the
// bottom in and a big one does not. Cars without the mark (rivals, old replays, the catalogue) keep the disc's curve.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "game/career/garage.h"
#include "game/career/tuning.h"
#include "gt2formats/car_info.h"
#include "gt2formats/dyno_tune.h"
#include "gt2formats/fuel_parts.h"

using namespace gt2;

namespace {
void Check(bool ok, const std::string& what) {
    if (!ok) throw std::runtime_error(what);
}
struct Curve {
    int power = 0, limit = 0;
    std::vector<double> rpm, torque;
    double At(double r) const {
        if (r <= rpm[0]) return torque[0];
        for (size_t i = 1; i < rpm.size(); i++)
            if (r <= rpm[i]) return torque[i - 1] + (torque[i] - torque[i - 1]) * (r - rpm[i - 1]) / (rpm[i] - rpm[i - 1]);
        return torque.back();
    }
};
double Median(std::vector<double>& v) {
    std::sort(v.begin(), v.end());
    return v[v.size() / 2];
}
} // namespace

int main(int count, char** args) try {
    Check(count > 1, "sharp_cams_checks <assets>");
    std::ifstream file(std::string(args[1]) + "/carparam/usa_gtmode_data.dat.gz", std::ios::binary);
    const CarParamTables t(std::vector<uint8_t>{std::istreambuf_iterator<char>(file), {}});
    const auto curve = [&](CarConfig c, bool mapped) {
        sim::CarParams record{};
        uint8_t out[0x200]{};
        const auto run = [&] { career::BuildMenuRecord(t, c, record), career::CarPowerFigures(record, out); };
        if (mapped) {
            const dyno::Preview perfect(&dyno::BestMap(DynoPartsOf(t, c), 0), 1);
            run();
        } else run();
        const auto at = [&](int o) { return out[o] | out[o + 1] << 8; };
        Curve r{at(0), at(8), {}, {}};
        for (int i = 0; i < at(10); i++) r.rpm.push_back(at(0x0C + i * 2)), r.torque.push_back(at(0x4C + i * 2));
        return r;
    };
    std::map<std::pair<int, int>, std::vector<double>> low; // {turbo stage, cam stage}: the change of the torque at 35 % of the red line, on a perfect map
    int builds = 0;
    for (uint32_t i = 0; i < t.RowCount(kTableNaTune); i++) {
        const auto& cams = t.RowAs<EngineTuneRow>(kTableNaTune, i);
        if (!cams.stage || !cams.carId || cams.carId & 0x80000000) continue;
        const auto sold = CatalogueCarConfig(t, cams.carId);
        if (!sold) continue;
        std::vector<int> kits{-1};
        for (uint32_t k = 0; k < t.RowCount(kTableTurboKit); k++)
            if (const auto& kit = t.RowAs<TurboKitRow>(kTableTurboKit, k); kit.carId == cams.carId && kit.stage) kits.push_back(int(k));
        for (int kit : kits) {
            const std::string name = UnpackCarId(cams.carId) + " cams " + std::to_string(cams.stage) + " kit " + std::to_string(kit);
            CarConfig before = *sold;
            if (kit >= 0) before.turboKit = uint16_t(kit);
            before.pad82 = dyno::Tunable(cams.carId) ? 0 : dyno::kNoMap;
            for (uint32_t k = 0; k < t.RowCount(kTableComputer); k++)
                if (const auto& ecu = t.RowAs<PowerPartRow>(kTableComputer, k); ecu.carId == cams.carId && ecu.byte08) before.computer = uint16_t(k);
            CarConfig marked = before;
            fuel::MarkSharpCams(marked);
            { // without cams the mark changes nothing
                CarConfig a = before, b = marked;
                sim::CarParams x{}, y{};
                career::BuildMenuRecord(t, a, x), career::BuildMenuRecord(t, b, y);
                if (!t.RowAs<EngineTuneRow>(kTableNaTune, before.naTune).stage) Check(!std::memcmp(&x, &y, sizeof(x)), name + ": the mark alone changes the car");
            }
            CarConfig plain = before;
            before.naTune = marked.naTune = uint16_t(i);
            const auto& turbo = t.RowAs<TurboKitRow>(kTableTurboKit, before.turboKit);
            for (bool mapped : {false, true}) {
                if (mapped && !dyno::Active(cams.carId, before)) continue;
                const Curve disc = curve(before, mapped), sharp = curve(marked, mapped), stock = curve(plain, mapped);
                Check(std::abs(disc.power - sharp.power) <= 1 && disc.limit == sharp.limit, name + ": the peak power moved " + std::to_string(disc.power) + " -> " + std::to_string(sharp.power));
                for (size_t k = 0; k < sharp.rpm.size(); k++) Check(sharp.torque[k] <= disc.torque[k] + 1 && sharp.torque[k] >= std::min(disc.torque[k], stock.At(sharp.rpm[k]) * (mapped ? .78 : .6)) - 1, name + ": a torque out of range");
                if (mapped && (turbo.stage || !turbo.turboBoostCap10)) low[{turbo.stage, cams.stage}].push_back(sharp.At(stock.limit * .35) / stock.At(stock.limit * .35) - 1);
                builds++;
            }
        }
    }
    for (auto& [key, v] : low) std::printf("  turbo %d, cams %d: %+.1f %% at low revs (%zu cars)\n", key.first, key.second, 100 * Median(v), v.size());
    for (int stage : {1, 2, 3}) {
        const double none = Median(low[{0, stage}]), small = Median(low[{1, stage}]), big = Median(low[{4, stage}]);
        Check(none < -.03 * stage && small > none + .03 && big < small - .03, "the bottom with cams " + std::to_string(stage));
    }

    // The garage marks its cars once, and a car with cams gets its new figures; a rival's configuration cannot be marked.
    auto garage = std::make_unique<career::GarageBlock>();
    const uint32_t id = PackCarId("h2ign");
    CarConfig config = *CatalogueCarConfig(t, id);
    for (uint32_t i = 0; i < t.RowCount(kTableNaTune); i++)
        if (const auto& r = t.RowAs<EngineTuneRow>(kTableNaTune, i); r.carId == id && r.stage == 3) config.naTune = uint16_t(i);
    std::vector<uint8_t> scratch(0x400);
    const std::array<uint8_t, 7> none{};
    Check(career::AppendGarageCar(*garage, id, 0, config, 0, false, false, none.data(), t, career::BuildScratch{scratch.data()}), "no car");
    career::MarkGarageForDyno(*garage, t);
    const auto once = *garage;
    Check(fuel::SharpCams(career::GarageCarAt(*garage, 0).config), "the garage did not mark the car");
    career::MarkGarageForDyno(*garage, t);
    Check(!std::memcmp(&once, garage.get(), sizeof(once)), "marked twice");
    CarConfig rival = config;
    rival.flags |= 1, rival.torqueMultiplier100 = 100;
    fuel::MarkSharpCams(rival);
    Check(rival.torqueMultiplier100 == 100 && !fuel::SharpCams(rival), "a rival with sharp cams");
    std::printf("sharp cams: %d builds passed\n", builds);
} catch (const std::exception& e) {
    std::printf("FAILED: %s\n", e.what());
    return 1;
}

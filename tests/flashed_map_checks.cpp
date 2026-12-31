// The ECU keeps the map that was flashed into it when other parts go on. argv[1] = the pack's assets folder, argv[2] = a folder for pictures.
#include "../tools/gt2game/dyno_page.h"
#include "game/career/garage.h"
#include "game/career/tuning.h"
#include "gt2export/png_writer.h"
#include "gt2formats/car_info.h"
#include "gt2formats/car_wear.h"
#include "gt2formats/fuel_parts.h"
#include <cmath>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <random>
using namespace gt2;
using gt2game::DynoVisit;
static void Check(bool ok, const std::string& what) { if (!ok) throw std::runtime_error(what); }
int main(int argc, char** argv) { try {
    Check(argc > 2, "assets folder, picture folder");
    std::ifstream f(std::string(argv[1]) + "/carparam/usa_gtmode_data.dat.gz", std::ios::binary);
    CarParamTables t(std::vector<uint8_t>{std::istreambuf_iterator<char>(f), {}});
    const std::string store = std::string(argv[2]) + "/flashed-maps.txt";
    std::remove(store.c_str()), dyno::SetStore(store);
    std::mt19937 rng(5);
    const std::function<double()> dice = [&] { return std::uniform_real_distribution<double>(0, 1)(rng); };
    const auto picture = [&](const DynoVisit& v, const char* name, gt2game::DynoFrame frame = {}) {
        const auto px = v.Draw(50000, frame);
        std::vector<uint8_t> b(px.size() * 4);
        std::memcpy(b.data(), px.data(), b.size()), WritePngRgba(std::string(argv[2]) + "/" + name, 1280, 720, b);
    };
    struct Seen { double knock = 0, afr = 0, egt = 0, power = 0; };
    const auto see = [&](const dyno::Map& map, const dyno::Parts& p) {
        Seen s;
        const auto m = dyno::Raced(map, p);
        for (int z = 1; z < dyno::kZones; z++) { const auto r = dyno::Read(p, m, p.ZoneRpm(z), dyno::RaceHeat(m)); s.knock = std::max(s.knock, dyno::RaceKnock(p, m, z)), s.afr = std::max(s.afr, r.afr), s.egt = std::max(s.egt, r.exhaustTemp), s.power += r.multiplier; }
        return s;
    };
    const auto worn = [&](const dyno::Map& m, const dyno::Parts& p) { return wear::After({}, p, &m, {100, 0}).engine; };
    int risky = 0, all = 0;
    for (const char* id : {"zbc3n", "zbd3n", "zse1n", "zbcdn", "nr34n", "h2s2n", "zsu1n", "ttr1n"}) {
        const auto car = PackCarId(id);
        const auto stock = CatalogueCarConfig(t, car);
        if (!stock) continue;
        const auto fit = [&](CarConfig& c, uint16_t CarConfig::*slot, int kind) { if (const int row = career::PartRow(t, kind, car); row >= 0) c.*slot = uint16_t(row); };
        const auto kit = [&](CarConfig& c, int stage) {
            const int row = career::PartRow(t, 0x2D + stage, car);
            if (row < 0) return;
            c.turboKit = uint16_t(row);
            const auto r = t.Row(kTableTurboKit, c.turboKit);
            c.turboBoost10 = r[10], c.turboSpoolRpm100 = r[11], c.turboSpoolRate10 = r[12];
        };
        auto own = *stock;
        fit(own, &CarConfig::computer, 6), own.pad82 = dyno::kNoMap;
        const auto before = DynoPartsOf(t, own);
        if (!dyno::ModesFit(before)) continue;
        // Tuned as it is, by hand in both pages, and flashed.
        DynoVisit v(t, car, own, id, dice);
        v.LoadBaseMap();
        std::printf("%s: base %.0f %% (%.0f HP), ", id, v.Last().percent, v.Last().peakPower);
        Check(dyno::Warnings(before, v.Map()) < .05, std::string(id) + ": the base map is not safe");
        while (v.HireTuner(99999)) {}
        v.AskMode(), v.Move(1, 0), v.EnterMode(), v.AutoAfr();
        for (const bool advanced : {false, true}) {
            v.AskMode(), v.Move(advanced ? 1 : -1, 0), v.EnterMode();
            auto car1 = own;
            car1.pad82 = v.Store();
            const auto flashed = *dyno::Find(car1.pad82);
            Check(flashed == dyno::CurrentMap(car1.pad82, before), std::string(id) + ": the same parts change the map");
            for (int stage : {0, 1, 3}) {
                auto car2 = car1;
                fit(car2, &CarConfig::muffler, 0x1C), fit(car2, &CarConfig::portPolish, 0x20);
                if (stage) kit(car2, stage), fit(car2, &CarConfig::engineBalance, 9), fuel::Fit(car2, fuel::kFuel, 2), fuel::Fit(car2, fuel::kIgnition, 2);
                const auto p = DynoPartsOf(t, car2);
                bool saved = false;
                const auto now = dyno::CurrentMap(car2.pad82, p, 0, &saved);
                Check(saved && bool(now.tables) == advanced && now.mode == flashed.mode, std::string(id) + ": the map is gone");
                Check(now.ignition == flashed.ignition || advanced, "the timing has moved");
                if (!advanced) Check(now.fuel == flashed.fuel && (now.boost10 == flashed.boost10 || !dyno::PeakBoost10(flashed)), "the fuel or the boost has moved");
                const auto a = see(flashed, before), b = see(now, p), best = see(dyno::BestCleanMap(p, now.seed), p), safe = see(dyno::BaseMap(p, now.seed), p);
                std::printf("\n   %s stage %d: AFR %.1f > %.1f, knock %.1f > %.1f, EGT %.0f > %.0f, power %.2f (base %.2f, best %.2f), wear x%.1f", advanced ? "tables" : "zones ", stage, a.afr, b.afr, a.knock, b.knock, a.egt, b.egt, b.power, safe.power, best.power, worn(now, p) / worn(dyno::BaseMap(p, now.seed), p));
                Check(b.power > .2 && b.power < best.power * 1.02, "the engine on its old map");
                if (stage && p.Turbo() && !p.diesel) all++, risky += worn(now, p) > 2 * worn(dyno::BaseMap(p, now.seed), p);
                DynoVisit w(t, car, car2, id, dice);
                Check(w.Map().sets && !w.Dirty() && w.Advanced() == advanced && (p.Key() == before.Key() || w.Message().find("old map") != std::string::npos), std::string(id) + ": the visit with new parts: " + w.Message());
                if (std::string(id) == "zbc3n" && stage == 1) picture(w, advanced ? "flashed-tables.png" : "flashed-zones.png");
                w.LoadBaseMap();
                std::printf(" | base map: %.0f %%, warnings %.3f", w.Last().percent, dyno::Warnings(p, w.Map()));
                Check(dyno::Warnings(p, w.Map()) < .05 && w.Last().percent < 75 && w.Dirty(), std::string(id) + ": the base map for the new parts: " + w.Message());
                if (std::string(id) == "zbc3n" && stage == 3 && !advanced) for (double at : {.05, .3, .5, .75, .97}) { gt2game::DynoFrame load; load.load = at; picture(w, ("load-" + std::to_string(int(at * 100)) + ".png").c_str(), load); }
                car2.pad82 = w.Store();
                Check(!DynoVisit(t, car, car2, id, dice).Dirty(), "flashing the base map");
            }
        }
        std::printf("\n");
    }
    { // the shop: an ECU nobody flashed keeps its base map when parts go on, and a map of before v197 what it was
        const auto car = PackCarId("zbc3n");
        for (const bool old : {false, true}) {
            career::GarageCar g{};
            g.carId = car, g.config = *CatalogueCarConfig(t, car);
            g.config.computer = uint16_t(career::PartRow(t, 6, car)), g.config.pad82 = dyno::kNoMap;
            const auto was = DynoPartsOf(t, g.config);
            if (old) { auto m = dyno::SafeMap(was, 7, 0); m.parts = was.Key(), g.config.pad82 = dyno::Save(m); }
            const auto before = dyno::RunningMap(g.config, was);
            auto sheet = std::make_unique<career::TuneSheet>();
            std::vector<uint8_t> scratch(0x400);
            career::LoadCarSheet(*sheet, g, t);
            fuel::Fit(g.config, fuel::kIgnition, 0);
            sheet->config.muffler = uint16_t(career::PartRow(t, 0x1C, car)), sheet->config.portPolish = uint16_t(career::PartRow(t, 0x20, car));
            career::StoreSettings(g, *sheet, t, career::BuildScratch{scratch.data()});
            const auto p = DynoPartsOf(t, g.config);
            const auto after = dyno::RunningMap(g.config, p);
            Check(p.exhaust && dyno::Find(g.config.pad82) && dyno::Find(g.config.pad82)->sets && after.ignition == before.ignition && after.fuel == before.fuel, old ? "an old map after new parts" : "the first base map after new parts");
        }
    }
    std::printf("%d of %d cars with a turbo on the old map wear at least twice as fast\n", risky, all);
    Check(all > 4 && risky * 3 > all * 2, "a turbo on the old map does no harm");
    dyno::SetStore(store);
    std::cout << "flashed maps OK\n";
} catch (const std::exception& e) { std::cerr << "FAILED: " << e.what() << "\n"; return 1; } }

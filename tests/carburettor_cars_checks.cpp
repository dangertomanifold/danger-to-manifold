// Checks our cars sold on carburettors, on bodies of the GT4 import: argv[1] = the pack's assets, argv[2] = only print, for solving the gains.
#include "game/career/garage.h"
#include "gt2formats/car_info.h"
#include "gt2formats/car_model.h"
#include "gt2formats/dyno_tune.h"
#include "gt2formats/json.h"
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
using namespace gt2;
using namespace gt2::career;
static std::vector<uint8_t> Read(const std::string& p) {
    std::ifstream f(p, std::ios::binary);
    if (!f) throw std::runtime_error("missing " + p);
    return {std::istreambuf_iterator<char>(f), {}};
}
static void Check(bool ok, const std::string& w) { if (!ok) throw std::runtime_error(w); }
struct Car { const char *id, *name, *donor; int ps, nm, kg, gears; std::array<int, 3> best; }; // the kit alone; with head, headers and distributor; everything
static constexpr Car kCars[]{
    {"zb02n", "BMW 2002 ti", "z0960", 120, 167, 990, 4, {140, 165, 205}},
    {"zar1n", "Alfa Romeo GT 1300 Junior", "z0052", 89, 121, 930, 5, {105, 125, 165}},
    {"zvk1n", "Volkswagen Karmann Ghia 1600", "z0786", 50, 106, 870, 4, {72, 100, 165}},
    {"znb5n", "Nissan Bluebird 1600 SSS", "z0156", 100, 132, 935, 4, {116, 134, 155}},
    {"zcs7n", "Caterham Super Sprint 1700", "z0934", 135, 165, 580, 5, {152, 163, 178}},
};
int main(int argc, char** argv) try {
    Check(argc > 1, "assets folder");
    const std::string dir = std::string(argv[1]) + "/";
    const bool measure = argc > 2;
    for (const char* loc : {"usa", "eng"}) {
        const CarParamTables t(Read(dir + "carparam/" + loc + "_gtmode_data.dat.gz"));
        const auto bytes = Read(dir + "carparam/gt4_expansion.json");
        const auto doc = json::Parse(std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()));
        for (const Car& want : kCars) {
            const std::string id = want.id;
            const auto car = PackCarId(id);
            const auto stock = CatalogueCarConfig(t, car);
            Check(bool(stock), id + " config");
            struct Figures { int ps, rpm, nm, nmRpm, kg, gears, limit; };
            auto figures = [&](CarConfig c) {
                sim::CarParams r{};
                BuildMenuRecord(t, c, r);
                uint8_t f[0x200]{};
                CarPowerFigures(r, f);
                auto g = [&](int o) { return f[o] | f[o + 1] << 8; };
                return Figures{g(0), g(2), int(g(4) * .980665 + .5), g(6), r.weightKg, r.gearCount, g(8)};
            };
            auto row = [&](int kind) { const int r = PartRow(t, kind, car); Check(r >= 0, id + " part " + std::to_string(kind)); return uint16_t(r); };
            const Figures plain = figures(*stock);
            if (loc[0] == 'u') std::printf("%s: %d PS @%d, %d Nm @%d, %d kg, %d gears, limit %d", want.id, plain.ps, plain.rpm, plain.nm, plain.nmRpm, plain.kg, plain.gears, plain.limit);
            const auto sold = DynoPartsOf(t, *stock);
            Check(dyno::Tunable(car) && sold.carburettor && !dyno::Injected(car) && !sold.Turbo() && !sold.diesel, id + " carburettors");
            if (!measure) Check(std::abs(plain.ps - want.ps) <= 2 && std::abs(plain.nm - want.nm) <= 3 && plain.kg == want.kg && plain.gears == want.gears, id + " stock figures");
            int last = plain.ps;
            for (int k = 0; k < 3; k++) {
                CarConfig c = *stock;
                c.naTune = row(0x1D + k);
                const Figures alone = figures(c);
                if (k) c.computer = row(6), c.portPolish = row(0x20), c.muffler = row(k == 1 ? 0x1B : 0x1C);
                if (k == 2) c.displacement = row(7), c.engineBalance = row(9);
                const auto best = dyno::BestMap(DynoPartsOf(t, c), 77);
                const Figures safe = figures(c);
                Figures o;
                { dyno::Preview v(&best, 1); o = figures(c); }
                if (loc[0] == 'u') std::printf(" | %d..%d @%d %dNm @%d limit %d", safe.ps, o.ps, o.rpm, o.nm, o.nmRpm, o.limit);
                if (measure) continue;
                Check(alone.ps >= plain.ps, id + " a kit that takes power away: " + std::to_string(alone.ps));
                Check(safe.ps < o.ps && o.ps > last, id + " a step without power"), last = o.ps;
                Check(std::abs(o.ps - want.best[size_t(k)]) <= 4, id + " stage " + std::to_string(k + 1) + " misses its power: " + std::to_string(o.ps));
            }
            if (loc[0] == 'u') std::printf("\n");
            if (measure) continue;
            auto g = std::make_unique<GarageBlock>();
            g->money = 1000000, g->count = 1, GarageCarAt(*g, 0).carId = car;
            Check(PartPurchaseCheck(*g, 0, 0x31, t) != 1 && BuyPart(*g, 0, 0x1F, t) == 1 && BuyPart(*g, 0, 7, t) == 1, id + " buying");
            int named = 0;
            const auto& parts = doc.Require("parts");
            for (size_t i = 0; i < parts.Size(); i++) {
                const auto& p = parts.At(i);
                if (p.Require("car").AsString() != id) continue;
                named++;
                Read(dir + "carparam/parts/" + p.Require("picture").AsString() + ".png");
                const int kind = int(p.IntAt("kind"));
                uint32_t price = 0;
                Check(PartRow(t, kind, car, &price) >= 0 && price > 0, id + " a name for a part that is not sold: " + std::to_string(kind));
            }
            Check(named >= 30, id + " part names: " + std::to_string(named));
            const auto m = ParseCarModel(Read(dir + "carobj/" + id + ".cdo"));
            Check(!m.lods.empty(), id + " body");
            for (const char* l : {"a", "e", "j"}) {
                const CarInfoDirectory d(Read(dir + ".carinfo" + l));
                const auto *i = d.Find(car), *like = d.Find(PackCarId(want.donor));
                Check(i && like && i->name == want.name && i->paintIds.size() >= 9 && i->paintIds.size() <= 32 /* factory colours, v173 */ && i->paintIds[0] == like->paintIds[0], id + " name and paints");
            }
        }
    }
    std::cout << "carburettor cars checks passed\n";
    return 0;
} catch (const std::exception& e) { std::cerr << "FAIL " << e.what() << "\n"; return 1; }

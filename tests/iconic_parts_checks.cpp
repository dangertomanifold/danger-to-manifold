// The disc's and GT4's cars with real parts: argv[1] = the pack's assets folder,
// argv[2] = tests/iconic_parts.json (written by kultowe.py), any argv[3] = only print the powers.
#include "game/career/garage.h"
#include "game/career/tuning.h"
#include "gt2formats/dyno_tune.h"
#include "gt2formats/car_info.h"
#include "gt2formats/gtmode_tables.h"
#include "gt2formats/json.h"
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
#include <set>
using namespace gt2;
using namespace gt2::career;
static std::vector<uint8_t> Read(const std::string& p) {
    std::ifstream f(p, std::ios::binary);
    if (!f) throw std::runtime_error("missing " + p);
    return {std::istreambuf_iterator<char>(f), {}};
}
static void Check(bool ok, const std::string& w) { if (!ok) throw std::runtime_error(w); }

struct Build { int ps; std::vector<int> parts; }; // the power a part's text promises, with the parts it was measured with (the shop's part numbers)
struct Family { std::vector<std::string> cars; std::vector<Build> builds; };

int main(int argc, char** argv) try {
    Check(argc > 2, "assets folder, iconic_parts.json");
    const std::string dir = std::string(argv[1]) + "/";
    const bool measure = argc > 3;
    std::vector<Family> families;
    const auto listed = Read(argv[2]);
    const auto list = json::Parse(std::string_view(reinterpret_cast<const char*>(listed.data()), listed.size()));
    for (size_t i = 0; i < list.Size(); i++) {
        Family f;
        for (size_t k = 0; k < list.At(i).Require("cars").Size(); k++) f.cars.push_back(list.At(i).Require("cars").At(k).AsString());
        const auto& builds = list.At(i).Require("builds");
        for (size_t k = 0; k < builds.Size(); k++) {
            Build b{int(builds.At(k).IntAt("ps")), {}};
            for (size_t n = 0; n < builds.At(k).Require("parts").Size(); n++) b.parts.push_back(int(builds.At(k).Require("parts").At(n).AsInt()));
            f.builds.push_back(std::move(b));
        }
        families.push_back(std::move(f));
    }
    int cars = 0;
    for (const char* loc : {"usa", "eng"}) {
        const CarParamTables t(Read(dir + "carparam/" + loc + "_gtmode_data.dat.gz"));
        std::set<std::pair<std::string, int>> names;
        const auto bytes = Read(dir + "carparam/gt4_expansion.json");
        const auto doc = json::Parse(std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()));
        for (size_t i = 0; i < doc.Require("parts").Size(); i++) {
            const auto& p = doc.Require("parts").At(i);
            names.emplace(p.Require("car").AsString(), int(p.IntAt("kind")));
        }
        for (const auto& family : families)
            for (const std::string& id : family.cars) {
                const uint32_t car = PackCarId(id);
                if (loc[0] == 'u' && measure) std::printf("%s", id.c_str());
                for (const auto& build : family.builds) {
                    auto g = std::make_unique<GarageBlock>();
                    g->money = 10000000, g->count = 1;
                    auto& owned = GarageCarAt(*g, 0);
                    owned.carId = car, owned.config = CatalogueCarConfig(t, car).value();
                    for (int kind = 0; kind < 0x32; kind++) if (PartRow(t, kind, car) >= 0 && kind != 0 && kind != 0x26 && kind != 0x22 && (kind < 0x27 || kind > 0x2D)) Check(names.contains({id, kind}), id + " no name for part " + std::to_string(kind));
                    CarConfig c = owned.config;
                    for (int kind : build.parts) {
                        const int32_t row = PartRow(t, kind, car);
                        Check(row >= 0, id + " does not sell part " + std::to_string(kind));
                        const auto at = uint16_t(row);
                        switch (PartTuneStage(kind).kind) {
                        case kTuneComputer: c.computer = at; break;
                        case kTuneMuffler: c.muffler = at; break;
                        case kTuneIntercooler: c.intercooler = at; break;
                        case kTuneDisplacement: c.displacement = at; break;
                        case kTuneNaTune: c.naTune = at; break;
                        case kTunePortPolish: c.portPolish = at; break;
                        case kTuneEngineBalance: c.engineBalance = at; break;
                        case kTuneTurbo: c.turboKit = at; break;
                        default: throw std::runtime_error("part");
                        }
                    }
                    if (c.turboKit != owned.config.turboKit) {
                        const auto r = t.Row(kTableTurboKit, c.turboKit);
                        c.turboBoost10 = r[10], c.turboSpoolRpm100 = r[11], c.turboSpoolRate10 = r[12];
                    }
                    const dyno::Preview perfect(&dyno::BestMap(DynoPartsOf(t, c), 0), 1); // the map it can be tuned to
                    c.pad82 = 1;
                    sim::CarParams record;
                    uint8_t out[0x6C];
                    BuildMenuRecord(t, c, record);
                    CarPowerFigures(record, out);
                    const int ps = out[0] | out[1] << 8;
                    if (measure) { if (loc[0] == 'u') std::printf(" %d/%d", ps, build.ps); continue; }
                    Check(std::abs(ps - build.ps) <= build.ps * (id == "z0923" ? .08 : .04), id + " promises " + std::to_string(build.ps) + ", makes " + std::to_string(ps));
                }
                if (loc[0] == 'u' && measure) std::printf("\n");
                cars++;
            }
        if (!measure) { // whoever sells a turbo sells an intercooler: it needs the turbo first, then it adds power
            int cooled = 0;
            for (uint32_t i = 0; i < t.RowCount(kCarCatalogueTable); i++) {
                uint32_t car;
                std::memcpy(&car, t.Row(kCarCatalogueTable, i).data(), 4);
                int kit = 0;
                for (int kind = 0x2E; kind <= 0x31 && !kit; kind++) if (PartRow(t, kind, car) >= 0) kit = kind;
                if (!kit) continue;
                const int cooler = PartRow(t, 0x10, car) >= 0 ? 0x10 : 0x11;
                const std::string id = UnpackCarId(car);
                Check(PartRow(t, cooler, car) >= 0, id + " sells a turbo and no intercooler");
                const int least = id == "zvgsn" || id == "zns2n" ? 100 : 300; // a used stock intercooler
                Check(PartPrice(t, car, cooler) >= least && PartPrice(t, car, cooler) <= 4000, id + " intercooler price");
                auto g = std::make_unique<GarageBlock>();
                g->money = 10000000, g->count = 1;
                GarageCarAt(*g, 0).carId = car, GarageCarAt(*g, 0).config = CatalogueCarConfig(t, car).value();
                bool factory = false;
                for (uint32_t k = 0; k < t.RowCount(kTableTurboKit); k++) if (const auto& r = t.RowAs<TurboKitRow>(kTableTurboKit, k); r.carId == car && !r.stage && r.turboBoostCap10) factory = true;
                Check(PartPurchaseCheck(*g, 0, cooler, t) == (factory ? 1 : -10), id + " intercooler before the turbo");
                if (kit != 0x31) { // a saved car with the turbo already on it can buy one
                    BuyPart(*g, 0, kit, t);
                    Check(PartPurchaseCheck(*g, 0, cooler, t) == 1, id + " intercooler after the turbo");
                    BuyPart(*g, 0, cooler, t);
                    Check(PartOwned(GarageCarAt(*g, 0), cooler), id + " intercooler bought");
                }
                cooled++;
            }
            if (loc[0] == 'u') std::cout << "turbo cars with an intercooler: " << cooled << "\n";
        }
        if (measure) continue; // zyski.py measures one family at a time
        // The opponents' rows: the power they had on the disc.
        std::array<uint8_t, kOpponentRowSize> rival{};
        const auto row = t.Row(kCarCatalogueTable, *FindCatalogueRow(t, PackCarId("n24rn")));
        std::memcpy(rival.data(), row.data(), sizeof(CarSpec));
        const auto kit = uint16_t(PartRow(t, 0x31, PackCarId("n24rn")));
        std::memcpy(rival.data() + 0x1C, &kit, 2);
        const CarConfig config = OpponentCarConfig(t, rival);
        Check(t.RowAs<TurboKitRow>(kTableTurboKit, kit).powerPercent != 110, "the shop's row");
        Check(config.turboKit != kit && t.RowAs<TurboKitRow>(kTableTurboKit, config.turboKit).powerPercent == 110, "an opponent lost the disc's part");
    }
    std::cout << "iconic parts checks passed: " << cars / 2 << " cars\n";
    return 0;
} catch (const std::exception& e) { std::cerr << "FAIL " << e.what() << "\n"; return 1; }

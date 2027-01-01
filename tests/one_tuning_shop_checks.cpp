// The makes' dealers have no tuning shop any more: whatever they sold for any car of the catalogue is sold in the Tuning Shop, and
// the racing bodies in the Body Shop. argv[1] = the pack's assets folder, argv[2] = the disc.
#include "../tools/gt2game/body_page.h"
#include "../tools/gt2game/parts_page.h"
#include "game/career/tuning.h"
#include "game/menu/menu_runtime.h"
#include "gt2formats/car_info.h"
#include "gt2formats/gtmode_tables.h"
#include "gt2vfs/disc_image.h"
#include "gt2vfs/gtfs.h"
#include <algorithm>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <set>
using namespace gt2;
using namespace gt2::career;
static void Check(bool ok, const std::string& what) { if (!ok) throw std::runtime_error(what); }
static std::vector<uint8_t> Bytes(const std::string& p) { std::ifstream f(p, std::ios::binary); return {std::istreambuf_iterator<char>(f), {}}; }
static std::vector<uint8_t> Gtdt(const std::vector<size_t>& sizes) {
    std::vector<uint8_t> file(8 + sizes.size() * 8, 0);
    std::memcpy(file.data(), "GTDT", 4);
    const auto put = [&](size_t at, uint32_t v, size_t n) { std::memcpy(file.data() + at, &v, n); };
    put(6, uint32_t(sizes.size()), 2);
    for (size_t i = 0; i < sizes.size(); i++) {
        put(8 + i * 8, uint32_t(file.size()), 4), put(12 + i * 8, uint32_t(sizes[i]), 4);
        file.resize(file.size() + sizes[i], 0);
    }
    return file;
}
int main(int argc, char** argv) {
    try {
        Check(argc > 2, "arguments");
        const std::string dir = argv[1];
        const DiscImage disc(argv[2]);
        const GtfsVolume vol(disc);
        const MenuPages pages = MenuPages::Load(vol);
        // What the dealers sold, by the disc's own pages; and what the Tuning Shop's departments lead to.
        const auto kinds = [&](uint32_t from, bool ours) {
            std::set<int> found;
            std::set<uint32_t> seen{from};
            for (std::vector<uint32_t> queue{from}; !queue.empty();) {
                const uint32_t id = queue.back();
                queue.pop_back();
                const MenuPage page = ours && id >= pages.Count() ? pages.Page(id) : pages.DiscPage(id);
                if (const int kind = PartKindOfPage(page); kind >= 0) { found.insert(kind); }
                for (const auto& it : page.items)
                    if ((it.Type() == 0 || it.Type() == 0x9C) && it.y0 > 80 && it.y0 < 405 && it.Target() && (it.Target() < pages.Count() || (it.Target() >= MenuPages::kTuningDepartment && it.Target() < MenuPages::kTuningDepartment + 8)) && seen.insert(it.Target()).second) queue.push_back(it.Target());
            }
            return found;
        };
        std::set<int> sold;
        int dealers = 0;
        for (uint32_t id = 1; id < pages.Count(); id++)
            for (const auto& it : pages.DiscPage(id).items) if (it.Type() == 0x98) { const auto k = kinds(it.Target(), false); Check(k.size() > 40, "a dealer's parts"); sold.insert(k.begin(), k.end()), dealers++; }
        Check(dealers == 38, "dealers of the disc: 35, and three nobody can reach");
        auto shop = kinds(MenuPages::kTuningPage, true);
        static const std::set<int> electronics = {0, 6, 0x19, 0x26}; // the computer and the driving aids: behind a sign of their own
        const MenuPage hub = pages.Page(MenuPages::kTuningPage);
        Check(std::any_of(hub.items.begin(), hub.items.end(), [](const auto& it) { return it.Target() == MenuPages::kGaugesPage; }), "no electronics");
        shop.insert(electronics.begin(), electronics.end());
        for (int k : sold) Check(shop.contains(k), "the Tuning Shop has no way to part " + std::to_string(k));

        CareerData d{CarParamTables(Bytes(dir + "/carparam/usa_gtmode_data.dat.gz")), CarInfoDirectory(Bytes(dir + "/.carinfoa")), GtModeRaceData(Gtdt({0, 0, 0, 2, 2, 2}))};
        d.strict = false;
        d.exe.base = 0x80092000u, d.exe.bytes.assign(0x1000, 0);
        const CarColorNames colours(Bytes(dir + "/.carcolor"), Bytes(dir + "/.cclatain"));
        auto garage = std::make_unique<GarageBlock>();
        std::vector<uint8_t> scratch(0x400, 0);
        std::map<int, int> lost;
        std::map<int, std::string> who;
        int cars = 0, parts = 0, racers = 0, tuned = 0;
        std::set<uint32_t> done;
        for (size_t at = 0; at < d.tables.RowCount(30); at++) {
            uint32_t id;
            std::memcpy(&id, d.tables.Row(30, uint32_t(at)).data(), 4);
            const auto config = CatalogueCarConfig(d.tables, id);
            if (!config || !d.cars.Find(id) || WithdrawnCar(id) || !done.insert(id).second) continue;
            *garage = {};
            garage->currentCar = -1;
            const std::array<uint8_t, 7> fitted{};
            if (!AppendGarageCar(*garage, id, 0, *config, 0, false, false, fitted.data(), d.tables, BuildScratch{scratch.data()})) continue;
            cars++;
            for (int k : sold) {
                if (PartRow(d.tables, k, id) < 0) continue;
                bool there = false;
                if (k == 0x22) {
                    auto sheet = std::make_unique<TuneSheet>();
                    LoadCarSheet(*sheet, GarageCarAt(*garage, 0), d.tables);
                    if (RacingBodyCount(*sheet) <= 0) continue; // the dealer had none to sell either
                    gt2game::BodyShop body(*garage, 0, d, pages, &colours);
                    there = body.Bodies().size() > size_t(RacingBodyCount(*sheet)), racers += there;
                    for (const auto& b : body.Bodies()) there = there && !b.colours.empty();
                } else {
                    const gt2game::PartsShop page(*garage, 0, electronics.contains(k) ? menu::MenuActions::kGauges : k, d, pages, "car", {});
                    for (const auto& p : page.Parts()) there = there || p.kind == k;
                    if (!there && k >= 0x1D && k <= 0x20) { // throttle bodies and airboxes stand with the intake
                        const gt2game::PartsShop intake(*garage, 0, menu::MenuActions::kIntake, d, pages, "car", {});
                        for (const auto& p : intake.Parts()) there = there || p.kind == k;
                    }
                }
                if (k == 6 && !there && DynoPartsOf(d.tables, GarageCarAt(*garage, 0).config).openEcu) { tuned++; continue; } // it left the factory with one
                parts++;
                if (!there) lost[k]++, who[k] = UnpackCarId(id);
            }
        }
        for (const auto& [k, n] : lost) std::cout << "part " << std::hex << k << std::dec << ": not for " << n << " cars, " << who[k] << '\n';
        Check(lost.empty(), "parts lost with the dealers");
        std::cout << "one tuning shop: " << sold.size() << " kinds of parts of " << dealers << " dealers, " << cars << " cars, " << parts << " parts, " << racers << " cars with racing bodies, " << tuned << " with an open computer from new\n";
        return 0;
    } catch (const std::exception& e) { std::cerr << "FAILED: " << e.what() << '\n'; return 1; }
}

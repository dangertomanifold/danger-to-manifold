// The dealers with the cars of both games and the second districts:
// argv[1] = the pack's assets, [2] = the disc's gtmenu/usa folder, [3] = its commonpic folder, [4] = a folder for the pictures.
#include "../tools/gt2game/adverts_page.h"
#include "../tools/gt2game/showroom_page.h"
#include "game/career/tuning.h"
#include "game/menu/menu_runtime.h"
#include "gt2export/png_writer.h"
#include "gt2formats/car_info.h"
#include "gt2formats/gt_menu_images.h"
#include "gt2formats/gtmode_tables.h"
#include <algorithm>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <set>

using namespace gt2;
using namespace gt2::career;
using gt2game::Showroom;
static void Check(bool ok, const std::string& what) { if (!ok) throw std::runtime_error(what); }
static std::vector<uint8_t> Bytes(const std::string& p) { std::ifstream f(p, std::ios::binary); Check(bool(f), "no " + p); return {std::istreambuf_iterator<char>(f), {}}; }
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
        Check(argc > 4, "arguments");
        const std::string dir = argv[1], menu = argv[2], common = argv[3], out = argv[4];
        CareerData d{CarParamTables(Bytes(dir + "/carparam/usa_gtmode_data.dat.gz")), CarInfoDirectory(Bytes(dir + "/.carinfoa")), GtModeRaceData(Gtdt({0, 0, 0, 2, 2, 2}))};
        d.strict = false;
        d.exe.base = 0x80092000u, d.exe.bytes.assign(0x1000, 0);
        const CarColorNames colours(Bytes(dir + "/.carcolor"), Bytes(dir + "/.cclatain"));
        const auto catalogue = Bytes(dir + "/carparam/gt4_expansion.json");
        const MenuPages pages = MenuPages::From(Bytes(menu + "/gtmenudat.dat"), Bytes(menu + "/gtmenudat.idx"), Bytes(menu + "/solodata.dat"), catalogue);
        { // the wheel shop's page: a door of the map, its makers lead to pages that sell wheels
            const auto leads = [&](uint32_t from, uint32_t to) { for (const auto& it : pages.Page(from).items) if (it.Target() == to) return true; return false; };
            Check(leads(0, MenuPages::kWheelShopPage), "the map has no door to the wheel shop");
            int makers = 0;
            for (const auto& it : pages.Page(MenuPages::kWheelShopPage).items)
                if (it.Type() == 0 && it.Target() && it.Target() < 0x1000)
                    for (const auto& w : pages.Page(it.Target()).items) if (w.Has(menu_item_flag::kWheel)) { makers++; break; }
            Check(makers >= 5, "the wheel shop's page does not lead to wheels");
        }
        auto garage = std::make_unique<GarageBlock>();
        garage->money = 200000, garage->currentCar = -1;
        const auto save = [&](Showroom& s, const std::string& n) {
            const auto px = s.Draw();
            std::vector<uint8_t> b(px.size() * 4);
            std::memcpy(b.data(), px.data(), b.size());
            WritePngRgba(out + "/" + n, 1280, 720, b);
        };
        std::set<uint32_t> gt4, twins, disc;
        std::map<uint32_t, const MenuPages::ShowroomCar*> cars;
        for (const auto& c : pages.ShowroomCars())
            if (c.make != pages.ShowroomOwnBrand()) (c.twin ? twins : gt4).insert(c.id), cars[c.id] = &c;

        // Every new-car list of the disc opens its make's dealer; the special and the used cars stay with the disc.
        std::map<std::string, int> dealers;
        std::set<uint32_t> listed, offered;
        size_t pagesOfDealers = 0;
        std::set<uint32_t> atDealers;
        size_t emptyLines = 0, soldNew = 0, soldUsed = 0;
        std::set<std::string> counted;
        const auto visit = [&](MenuPages::Dealer dealer) {
            size_t all = 0, here[3]{};
            for (const int used : {0, 1, 2}) {
                dealer.used = used == 1, dealer.special = used == 2;
                Showroom s(*garage, d, pages, false, &dealer, &colours, {});
                here[used] = s.Listed(), all += s.Listed();
                if (!s.Listed()) continue;
                do {
                    const auto* c = s.Current();
                    if (c->make == pages.ShowroomOwnBrand() || (!c->gt4 && std::any_of(pages.ShowroomCars().begin(), pages.ShowroomCars().end(), [&](const auto& o) { return o.id == c->id; }))) continue; // our own builds, second-hand
                    if (!c->gt4) disc.insert(c->id);
                    else Check((listed.insert(c->id), atDealers.insert(c->id).second), "at two dealers: " + c->name);
                    Check(c->year > 2000 ? used != 1 : used != 0, "new or used? " + c->name);
                    Check(c->gt4 == cars.contains(c->id) && !twins.contains(c->id), "badge of " + c->name);
                    Check(c->price > 0 && c->mass > 0 && !c->paints.empty() && !c->shortName.empty() && c->shortName.find("  ") == std::string::npos, "no figures: " + c->name);
                    if (c->power <= 0) std::printf("no power: %s\n", c->name.c_str());
                } while (s.MoveCar(1));
            }
            if (!all) std::printf("only in the adverts: %s\n", dealer.name.c_str());
            std::printf("dealer %-20s new %3zu used %3zu special %3zu\n", dealer.name.c_str(), here[0], here[1], here[2]);
            emptyLines += !here[0], soldNew += here[0], soldUsed += here[1];
            return all;
        };
        for (const auto& c : gt2game::AdvertCars(d, pages)) (cars.contains(c.id) ? listed : disc).insert(c.id); // the older ones: private sellers
        std::set<uint32_t> specials;
        std::vector<uint32_t> queue{0};
        std::set<uint32_t> reachable{0};
        for (size_t i = 0; i < queue.size(); i++)
            for (const auto& it : pages.Page(queue[i]).items)
                if ((it.Type() == 0 || it.Type() == 6) && it.Target() < pages.Count() && reachable.insert(it.Target()).second) queue.push_back(it.Target());
        // Maker 35 (Vauxhall) has no sign on the US disc's maps.
        for (uint32_t id = 0; id < pages.Count(); id++) {
            const MenuPage p = pages.Page(id);
            size_t sixes = 0, used = 0;
            for (const auto& it : p.items) sixes += it.Type() == 6, used += it.Type() == 0x98 || it.Type() == 0x0A;
            const auto dealer = pages.DealerOf(id);
            if (dealer && (dealer->used || dealer->special)) { // the disc's used-car list, or a special of it
                Check(!dealer->special || !dealer->specials.empty(), "no specials");
                if (dealer->special) for (const uint32_t c : dealer->specials) specials.insert(c);
                continue;
            }
            Check(dealer.has_value() == (sixes && !used && p.Maker() != 0xFF && p.Maker() != 35), "page " + std::to_string(id));
            if (!reachable.contains(id)) continue; // another region's
            if (used) for (const auto& it : p.items) if (it.Type() == 6) specials.insert(it.CarId());
            if (!dealer) continue;
            for (const auto& it : p.items)
                if (it.Type() == 6) Check(std::find(dealer->cars.begin(), dealer->cars.end(), it.CarId()) != dealer->cars.end(), "a car of the page is missing"), offered.insert(it.CarId());
            pagesOfDealers++;
            if (!dealers.contains(dealer->name)) dealers[dealer->name] = int(visit(*dealer));
        }
        for (const uint32_t id : offered) if (!disc.contains(id)) std::printf("not listed: %s\n", UnpackCarId(id).c_str());
                Check(std::includes(disc.begin(), disc.end(), offered.begin(), offered.end()), "the disc's cars");
        const size_t atDisc = listed.size(), makesOfDisc = dealers.size();

        // The Tuning Shop in the look of the disc's: eight departments, and through them every part there is.
        {
            const MenuPage hub = pages.Page(MenuPages::kTuningPage);
            Check(hub.tuneSign == 1 && hub.back == 0, "the Tuning Shop's page");
            std::set<int> kinds;
            int departments = 0;
            for (const auto& it : hub.items) {
                if (it.Type() == 0 && it.Target() == MenuPages::kGaugesPage) kinds.insert({0, 6, 0x19, 0x26}); // Electronics has the ECU and the driving aids
                if (it.Type() || it.Target() < MenuPages::kTuningDepartment || it.Target() >= MenuPages::kTuningDepartment + 8) continue;
                departments++;
                const MenuPage page = pages.Page(it.Target());
                Check(page.tuneSign == 2 && page.back == MenuPages::kTuningPage, "a department's way back");
                int parts = 0;
                for (const auto& part : page.items) {
                    if (part.Type() || part.Target() >= pages.Count()) continue;
                    const int kind = PartKindOfPage(pages.Page(part.Target()));
                    if (kind < 0) { Check(part.Target() == 0 || part.Target() == 0x396, "a way into BMW's shop: " + std::to_string(part.Target())); continue; }
                    parts++;
                    if (kind == 0x19) kinds.insert({0, 0x19, 0x26}); // the driving aids
                    for (int k = 0; k < 0x32; k++)
                        if (kind >= 0x27 && kind <= 0x2D ? k >= 0x27 && k <= 0x2D && (k >= 0x28 && k <= 0x2B) == (kind >= 0x28 && kind <= 0x2B)
                                                         : (k < 0x27 || k > 0x2D) && PartTuneStage(k).kind == PartTuneStage(kind).kind) kinds.insert(k);
                }
                Check(parts > 0, "an empty department");
            }
            Check(departments == 8, "departments");
            for (int k = 0; k < 0x32; k++) Check(kinds.contains(k), "no way to part " + std::to_string(k));
        }

        // The districts: a way there and back, every sign a dealer.
        MenuAssets assets;
        assets.commonDat = Bytes(common + "/commonpic.dat"), assets.commonIndex = ParseMenuPackIndex(Bytes(common + "/commonpic.idx"), assets.commonDat.size());
        Check(pages.Districts().size() == 4, "districts");
        size_t signs = 0;
        for (size_t i = 0; i < 4; i++) {
            const auto& district = pages.Districts()[i];
            const uint32_t at = MenuPages::kDistrictPage + uint32_t(i);
            const MenuPage city = pages.Page(district.city), p = pages.Page(at);
            Check(city.moreSign && city.items.back().Target() == at && p.back == district.city && p.Music() == city.Music(), "the way to " + district.name);
            assets.districts[at] = Bytes(dir + "/" + district.picture);
            const GtmpPicture map = assets.Background(p.picture);
            Check(map.Rows() <= 504, "the map does not fit the memory");
            bool out_ = false;
            for (const auto& it : p.items) {
                if (it.Type() != 0) continue;
                if (it.Target() == district.city) { out_ = true; continue; }
                const auto dealer = pages.DealerOf(it.Target());
                Check(dealer.has_value(), "a sign without a dealer");
                dealers[dealer->name + " *"] = int(visit(*dealer)), signs++;
            }
            Check(out_ && p.DefaultItem(), "no way out");
            // Every sign is reached with the pad.
            std::set<const MenuItem*> reached{p.DefaultItem()};
            for (bool more = true; more;) {
                more = false;
                for (const auto* from : std::set(reached))
                    for (int dir_ = 2; dir_ < 10; dir_++)
                        if (const auto* to = MenuNearestItem(p, from->CenterX(), from->CenterY(), dir_, from)) more |= reached.insert(to).second;
            }
            for (const MenuPage* town : {&city, &p}) {
                Check(town->townMap >= 3, "not our map: " + district.name);
                for (const auto& a : town->items) {
                    Check(a.x0 >= 0 && a.x1 < 512 && a.y0 >= 0 && a.y1 < 480, "outside the frame in " + district.name);
                    if (a.Type() == 0) for (const auto& b : town->items) Check(&a == &b || b.Type() || a.x1 <= b.x0 || b.x1 <= a.x0 || a.y1 <= b.y0 || b.y1 <= a.y0, "two signs on one place in " + district.name);
                }
                std::set<const MenuItem*> found{town->DefaultItem()};
                for (bool more = true; more;) {
                    more = false;
                    for (const auto* from : std::set(found))
                        for (int k = 2; k < 6; k++)
                            if (const auto* to = MenuNearestItem(*town, from->CenterX(), from->CenterY(), k, from)) more |= found.insert(to).second;
                }
                Check(found.size() == size_t(std::count_if(town->items.begin(), town->items.end(), [](const auto& it) { return MenuItemSelectable(it); })), "a dealer out of reach in " + district.name);
            }
            size_t selectable = 0;
            for (const auto& it : p.items) selectable += MenuItemSelectable(it);
            Check(reached.size() == selectable, "a sign out of reach in " + district.name);
        }
        for (const uint32_t id : gt4) Check(listed.contains(id), "nowhere for sale: " + cars[id]->name);
        for (const uint32_t id : twins) {
            const uint32_t twin = cars[id]->twin;
            Check(disc.contains(twin) || specials.contains(twin), "hidden, but its twin is not for sale: " + cars[id]->name);
            const auto figures = [&](uint32_t car) {
                auto c = *CatalogueCarConfig(d.tables, car);
                sim::CarParams r{};
                uint8_t f[0x200]{};
                BuildMenuRecord(d.tables, c, r);
                return std::tuple(int(CarPowerFigures(r, f)), int(r.weightKg), int(r.driveType));
            };
            const auto [p0, m0, t0] = figures(id);
            const auto [p1, m1, t1] = figures(twin);
            if (std::abs(p0 - p1) * 100 > p1 * 8 || std::abs(m0 - m1) * 100 > m1 * 8 || t0 != t1)
                std::printf("twin? %s %d hp %d kg %d | %s %d hp %d kg %d\n", cars[id]->name.c_str(), p0, m0, t0, d.cars.Find(twin)->name.c_str(), p1, m1, t1);
        }
        // Every dealer sells used cars: by a list of the disc, or by our USED sign.
        size_t theirs = 0, ours = 0;
        for (uint32_t id = 1; id < pages.Count(); id++) {
            const MenuPage p = pages.Page(id);
            size_t shops = 0;
            bool list = false;
            const MenuItem* used = nullptr;
            for (const auto& it : p.items) {
                shops += it.Type() == 0x98;
                if (it.Type() != 0) continue;
                if (it.Target() < pages.Count()) for (const auto& to : pages.Page(it.Target()).items) list |= to.Type() == 0x50;
                if (it.Target() >= MenuPages::kUsedLotPage && it.Target() < MenuPages::kUsedLotPage + 0x100) used = &it;
            }
            Check((used != nullptr) == (p.signRow != nullptr), "a sign without a picture on page " + std::to_string(id));
            if (!shops || p.Maker() == 35 || p.Maker() == 0xFF) { Check(!used, "a USED sign on page " + std::to_string(id)); continue; }
            const std::string at = "page " + std::to_string(id) + ", maker " + std::to_string(p.Maker());
            Check(list != (used != nullptr), "no used cars, or twice: " + at);
            if (std::getenv("GT2_LIST_FRONTS")) std::printf("front %s %s\n", at.c_str(), list ? "the disc's list" : "our sign");
            if (list) { // the disc's sign opens our used cars too
                theirs++;
                for (const auto& it : p.items)
                    if (it.Type() == 0 && it.Target() < pages.Count() && std::ranges::any_of(pages.Page(it.Target()).items, [](const auto& to) { return to.Type() == 0x50; })) {
                        const auto dealer = pages.DealerOf(it.Target());
                        Check(dealer && dealer->used && dealer->disc == p.Maker(), "the disc's sign leads elsewhere: " + at);
                    }
                continue;
            }
            ours++;
            Check(used->Target() == MenuPages::kUsedLotPage + p.Maker(), "another make's used cars: " + at);
            const auto dealer = pages.DealerOf(used->Target());
            Check(dealer && dealer->used, "the sign leads nowhere: " + at);
            for (const uint32_t day : {0u, 10u, 370u}) {
                Showroom lot(*garage, d, pages, false, &*dealer, &colours, {}, day);
                Check(lot.Used(), "not a lot: " + at);
                if (!lot.Listed() && !day) std::printf("no checked used cars: %s\n", dealer->name.c_str());
            }
            std::vector<const MenuItem*> row;
            for (const auto& it : p.items) {
                if (it.y0 > 300 && it.y1 <= 411 && (it.Type() == 0 || it.Type() == 6 || it.Type() == 0x98)) row.push_back(&it);
                Check(it.x0 >= 0 && it.x1 < 512, "outside the frame: " + at);
            }
            std::sort(row.begin(), row.end(), [](const auto* a, const auto* b) { return a->x0 < b->x0; });
            Check(row.size() == p.signRow->signs.size() + 1 && row.size() >= 3 && row[1] == used, "the row's order: " + at);
            for (size_t k = 1; k < row.size(); k++) Check(row[k - 1]->x1 < row[k]->x0, "signs on each other: " + at);
            Check(row.front()->x0 >= 28 && row.back()->x1 <= 484, "the row's edges: " + at);
            for (size_t k = 1; k < row.size(); k++) {
                Check(MenuNearestItem(p, row[k - 1]->CenterX(), row[k - 1]->CenterY(), 5, row[k - 1]) == row[k], "to the right: " + at);
                Check(MenuNearestItem(p, row[k]->CenterX(), row[k]->CenterY(), 4, row[k]) == row[k - 1], "to the left: " + at);
            }
            MenuVram vram;
            ComposeMenuPictures(assets, p, vram);
            MenuPage bare = p;
            bare.items.clear();
            MenuRenderState state;
            state.cursor = false;
            MenuCanvas canvas;
            for (const MenuPrim& prim : BuildMenuFrame(assets, bare, state).prims) canvas.Draw(vram, prim);
            for (const auto* it : row) { // a plate of the sign's orange at every item
                int orange = 0;
                for (int x = it->x0; x <= it->x1; x++) for (int y = it->y0; y <= it->y1; y++) orange += (canvas.At(x, y) & 0x1F) >= 24 && (canvas.At(x, y) >> 10 & 31) <= 4;
                Check(orange > 1500, "no sign at the item: " + at);
            }
            WritePngRgba(out + "/front-" + std::to_string(id) + ".png", MenuCanvas::kWidth, MenuCanvas::kHeight, canvas.Rgba());
        }
        Check(ours > 20 && theirs >= 8, "few dealers with used cars");
        const MenuPage map = pages.Page(0);
        Check(map.shopSigns && !map.gt4Sign, "the map still has GT4 Motors");
        for (const auto& it : map.items) Check(it.Target() != MenuPages::kShowroomPage || it.Type() != 0, "the map still leads to GT4 Motors");

        // The garage leads to a GT4 car's own page, and back to the garage; the old showroom leads to the map.
        {
            struct Host : menu::MenuActions {
                CareerState state{};
                CareerState& Career() override { return state; }
                uint32_t CheckTransaction(menu::Transaction&) override { return 0; }
                uint32_t RunTransaction(menu::Transaction&) override { return 0; }
                int32_t EntryCheck(const std::string&, uint32_t&) override { return 0; }
                void StartRace(const std::string&, int) override {}
                void Exit() override {}
                bool OpenShowroom(bool) override { opened++; return true; }
                int opened = 0;
            };
            const auto host = std::make_unique<Host>();
            host->state.garage.currentCar = -1;
            const menu::MenuData data{d};
            menu::MenuRuntime runtime(pages, data, *host);
            const auto go = [&](uint32_t page) { runtime.RequestPage(page); for (int i = 0; i < 12; i++) runtime.Update({}); };
            uint32_t home = 0; // the page with the garage list
            for (uint32_t id = 0; id < pages.Count() && !home; id++) for (const auto& it : pages.Page(id).items) if (it.Type() == 9) home = id;
            Check(home, "no garage page");
            runtime.Start(home);
            size_t tried = 0;
            for (const auto& [car, page] : pages.Solo().cars) {
                if (!MenuPages::PlainPage(page)) continue;
                go(page);
                Check(runtime.PageId() == page && runtime.BackTarget() == home, "a car's page does not go back to the garage");
                if (++tried % 100 == 1) { // a message over it changes nothing
                    go(0x80000002u), go(runtime.BackTarget());
                    Check(runtime.PageId() == page && runtime.BackTarget() == home, "lost after a message");
                }
                go(runtime.BackTarget());
                Check(runtime.PageId() == home, "not at the garage");
            }
            Check(tried > 700, "few car pages: " + std::to_string(tried));
            go(MenuPages::kShowroomPage);
            Check(runtime.PageId() == 0 && host->opened == 0, "the old showroom still opens");
            go(MenuPages::kGaragePage);
            Check(host->opened == 1, "our garage does not open");
        }

        // Pictures, and a purchase.
        const auto open = [&](const std::string& name) {
            for (uint32_t id = 0; id < pages.Count(); id++) if (const auto x = pages.DealerOf(id); x && x->name == name) return *x;
            throw std::runtime_error("no dealer " + name);
        };
        const auto toyota = open("Toyota");
        Showroom s(*garage, d, pages, false, &toyota, &colours, {});
        Check(!s.MoveMake(1), "one make only");
        s.MoveCar(8), save(s, "dealer-toyota.png");
        const auto bmw = open("BMW");
        Showroom b(*garage, d, pages, false, &bmw, &colours, {});
        b.NextSort(), b.NextSort(), save(b, "dealer-bmw.png");
        while (b.Current()->gt4 && b.MoveCar(1)) {}
        const uint32_t car = b.Current()->id;
        const int price = b.Current()->price;
        b.Accept(), b.Accept();
        Check(garage->count == 1 && garage->money == 200000 - price && GarageCarAt(*garage, 0).carId == car, "a GT2 car could not be bought");
        for (uint32_t k = 0; const auto x = pages.DealerOf(MenuPages::kDealerPage + k); k++)
            if (x->name == "Tuners" || x->name == "Lexus") {
                Showroom t(*garage, d, pages, false, &*x, &colours, {});
                Check(t.MoveMake(1) == x->several, "makes of " + x->name);
                save(t, "dealer-" + x->name + ".png");
            }
        for (const auto& [name, n] : dealers) std::printf("%s %d, ", name.c_str(), n);
        std::cout << "\ndealer checks passed: " << makesOfDisc << " dealers of the disc on " << pagesOfDealers << " pages, " << disc.size() << " GT2 cars, " << atDisc << " GT4 cars there, " << listed.size() - atDisc
                  << " at " << signs << " new dealers, " << twins.size() << " hidden; used cars at " << theirs << " pages of the disc and " << ours << " of ours\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL " << e.what() << "\n";
        return 1;
    }
}

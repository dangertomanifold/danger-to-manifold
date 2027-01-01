// From the map with the pad, as a player goes: to the Tuning Shop, its service and its gauges, and a purchase there. Then the
// name logos of the cars, in the garage and on every page that shows one. Needs the disc (GT2_CAR_EXPANSION = the pack):
// argv[1] = the disc's .bin, [2] = a folder for the pictures.
#include "../tools/gt2game/name_logo.h"
#include "../tools/gt2game/parts_page.h"
#include "game/career/tuning.h"
#include "game/menu/menu_runtime.h"
#include "gt2export/png_writer.h"
#include "gt2formats/car_info.h"
#include "gt2formats/gauge_parts.h"
#include "gt2formats/gt_menu_images.h"
#include "gt2formats/gtmode_tables.h"
#include "gt2vfs/disc_image.h"
#include "gt2vfs/gtfs.h"
#include <array>
#include <cstring>
#include <iostream>
#include <map>
#include <set>

using namespace gt2;
using namespace gt2::career;
static void Check(bool ok, const std::string& what) { if (!ok) throw std::runtime_error(what); }

int main(int argc, char** argv) {
    try {
        Check(argc > 2, "arguments");
        const std::string out = argv[2];
        const DiscImage disc(argv[1]);
        const GtfsVolume vol(disc);
        const MenuPages pages = MenuPages::Load(vol);
        const menu::MenuData data = menu::MenuData::Load(disc, vol);
        const MenuAssets assets = MenuAssets::Load(disc, vol, "usa", &pages);
        const auto& t = data.career.tables;
        auto held = std::make_unique<CareerState>(NewCareer({}));
        CareerState& state = *held;
        state.garage.money = 100000, state.garage.currentCar = -1;
        const auto add = [&](const std::string& name) {
            const uint32_t id = PackCarId(name);
            const std::array<uint8_t, 7> none{};
            std::vector<uint8_t> scratch(0x400);
            const auto config = CatalogueCarConfig(t, id);
            Check(config && AppendGarageCar(state.garage, id, 0, *config, 0, false, false, none.data(), t, BuildScratch{scratch.data()}), "no car " + name);
        };
        menu::CareerMenuActions actions(state, data);
        int opened = -9;
        actions.onParts = [&](int kind) { opened = kind; return true; }; // as menu_mode.cpp
        menu::MenuRuntime runtime(pages, data, actions);
        runtime.AttachLists(menu::MakeCareerPopupList(MenuListKind::kGarage, assets, data, actions), menu::MakeCareerPopupList(MenuListKind::kUsedCars, assets, data, actions));
        const auto wait = [&](int fields) { for (int i = 0; i < fields; i++) runtime.Update({}); };
        const auto press = [&](uint32_t key) { runtime.Update({key, key, 0}), wait(24); };
        const auto picture = [&](const std::string& name) {
            const MenuPage& page = runtime.Page();
            MenuVram vram;
            ComposeMenuVram(assets, page, vram);
            if (runtime.CarLogo()) menu::UploadMenuCarLogo(vram, *runtime.CarLogo());
            MenuCanvas canvas;
            const MenuFrame frame = BuildMenuFrame(assets, page, runtime.RenderState(assets));
            for (const MenuPrim& p : frame.prims) canvas.Draw(vram, p);
            WritePngRgba(out + "/" + name, MenuCanvas::kWidth, MenuCanvas::kHeight, canvas.Rgba());
        };
        // Moves the arrow with the pad's four directions to the item that leads to `target`; how many presses it took.
        const auto walk = [&](uint32_t target) {
            const auto lands = [&] { const int i = runtime.CursorState().item; return i >= 0 && runtime.Page().items[size_t(i)].Type() == 0 && runtime.Page().items[size_t(i)].Target() == target; };
            const MenuPage page = runtime.Page();
            const uint32_t keys[] = {menu::pad::kUp, menu::pad::kDown, menu::pad::kLeft, menu::pad::kRight};
            // The shortest way by the cursor's own search, then the keys themselves.
            std::map<int, std::vector<uint32_t>> ways{{runtime.CursorState().item, {}}};
            std::vector<int> queue{runtime.CursorState().item};
            for (size_t n = 0; n < queue.size(); n++)
                for (int k = 0; k < 4; k++) {
                    const MenuItem* from = queue[n] < 0 ? nullptr : &page.items[size_t(queue[n])]; // none yet: the arrow in the middle
                    const auto* to = MenuNearestItem(page, from ? from->CenterX() : runtime.CursorState().toX, from ? from->CenterY() : runtime.CursorState().toY, k + 2, from);
                    if (!to || !ways.try_emplace(int(to - page.items.data())).second) continue;
                    auto way = ways[queue[n]];
                    way.push_back(keys[k]), ways[int(to - page.items.data())] = way, queue.push_back(int(to - page.items.data()));
                }
            for (const auto& [item, way] : ways) {
                if (item < 0 || page.items[size_t(item)].Type() || page.items[size_t(item)].Target() != target) continue;
                for (const uint32_t key : way) press(key);
                Check(lands(), "the pad does not land on " + std::to_string(target));
                return int(way.size());
            }
            throw std::runtime_error("no way with the pad to " + std::to_string(target));
        };

        {   // Our picture of the city: every sign stands on its own place inside the frame and is reached with the four directions.
            const MenuPage map = pages.Page(0);
            Check(map.cityMap && !map.CarWashSign(), "the map is not our picture");
            const auto leads = [&](uint16_t type, uint32_t target) { return std::count_if(map.items.begin(), map.items.end(), [&](const auto& i) { return i.Type() == type && i.Target() == target; }) == 1; };
            Check(map.items.size() == 21 + pages.Districts().size() && leads(0, MenuPages::kServicePage) && !leads(0xAD, 0x32A) && leads(0, MenuPages::kDynoPage) && leads(0xAE, MenuPages::kWheelShopPage) && leads(0xAE, MenuPages::kRimsPage) && leads(0, MenuPages::kTwoPlayersPage) && leads(0, MenuPages::kSavePage) && leads(0, MenuPages::kLoadPage), "the dyno and the shops, no wash");
            for (const auto& d : pages.Districts()) Check(leads(0, d.city) && leads(0, MenuPages::kDistrictPage + uint32_t(&d - pages.Districts().data())), "a city or its second district is not on the map");
            std::vector<const MenuItem*> signs_;
            for (const auto& it : map.items) if (MenuItemSelectable(it) || it.Type() == 0xAE) signs_.push_back(&it);
            Check(signs_.size() == map.items.size(), "a sign that cannot be chosen");
            for (const auto* a : signs_) {
                Check(a->x0 >= 0 && a->x1 < 512 && a->y0 >= 0 && a->y1 < 480 && a->x0 < a->x1 && a->y0 < a->y1, "a sign outside the frame");
                for (const auto* b : signs_) Check(a == b || a->x1 <= b->x0 || b->x1 <= a->x0 || a->y1 <= b->y0 || b->y1 <= a->y0, "two signs on one place");
            }
            for (const auto* start : signs_) { // from anywhere to everywhere
                std::set<const MenuItem*> reached{start};
                for (std::vector<const MenuItem*> queue{start}; !queue.empty();) {
                    const auto* from = queue.back();
                    queue.pop_back();
                    for (int k = 2; k < 6; k++)
                        if (const auto* to = MenuNearestItem(map, from->CenterX(), from->CenterY(), k, from); to && reached.insert(to).second) queue.push_back(to);
                }
                Check(reached.size() == signs_.size(), "a sign of the map out of reach");
            }
            MenuRenderState still;
            still.cursor = false;
            WritePngRgba(out + "/city-map.png", MenuCanvas::kWidth, MenuCanvas::kHeight, RenderMenuPage(assets, map, still).canvas.Rgba());
        }

        // The Tuning Shop's page and its departments are our pictures: the same ways as on the disc's, each inside the frame, apart and in reach.
        for (int i = 0; i < 9; i++) {
            const uint32_t id = i ? MenuPages::kTuningDepartment + uint32_t(i - 1) : MenuPages::kTuningPage;
            const MenuPage page = pages.Page(id);
            const std::string name = "page " + std::to_string(id) + " of the Tuning Shop: ";
            Check(page.tunePicture == 11 + i, name + "not our picture");
            std::vector<const MenuItem*> ways;
            for (const auto& it : page.items) {
                Check(it.x0 >= 0 && it.x1 < 512 && it.y0 >= 0 && it.y1 < 480 && it.x0 < it.x1 && it.y0 < it.y1, name + "outside the frame");
                if (it.Type() < 2) ways.push_back(&it);
            }
            for (const auto* a : ways)
                for (const auto* b : ways) Check(a == b || a->x1 <= b->x0 || b->x1 <= a->x0 || a->y1 <= b->y0 || b->y1 <= a->y0, name + "two signs on one place");
            for (const auto* start : ways) {
                std::set<const MenuItem*> reached{start};
                for (std::vector<const MenuItem*> queue{start}; !queue.empty();) {
                    const auto* from = queue.back();
                    queue.pop_back();
                    for (int k = 2; k < 6; k++)
                        if (const auto* to = MenuNearestItem(page, from->CenterX(), from->CenterY(), k, from); to && reached.insert(to).second) queue.push_back(to);
                }
                Check(reached.size() == ways.size(), name + "a sign out of reach");
            }
            // The sign the arrow goes to lights up, and nothing far from it.
            MenuRenderState still;
            still.cursor = false;
            const auto dark = RenderMenuPage(assets, page, still).canvas.Rgba();
            for (const auto* at : ways) {
                still.cursorItem = int(at - page.items.data());
                Check(BuildMenuFrame(assets, page, still).cityMap > 100, name + "a sign without a light");
            }
            const auto light = RenderMenuPage(assets, page, still).canvas.Rgba();
            size_t near_ = 0, far_ = 0;
            for (int y = 0; y < MenuCanvas::kHeight; y++)
                for (int x = 0; x < MenuCanvas::kWidth; x++)
                    if (std::memcmp(&dark[(size_t(y) * MenuCanvas::kWidth + size_t(x)) * 4], &light[(size_t(y) * MenuCanvas::kWidth + size_t(x)) * 4], 4))
                        (y > ways.back()->y0 - 16 && y < ways.back()->y1 + 16 ? near_ : far_)++;
            Check(near_ > 100 && !far_, name + "the light");
            WritePngRgba(out + "/tuning-page-" + std::to_string(i) + ".png", MenuCanvas::kWidth, MenuCanvas::kHeight, light);
        }

        // Without a car the shop sends away; with one its page opens.
        runtime.Start(0), wait(30);
        walk(MenuPages::kTuningPage), press(menu::pad::kCross);
        Check(runtime.PageId() == 0x80000002u, "the Tuning Shop without a car");
        add("tchsn"), add("hcvon"), state.garage.currentCar = 0; // one that gets a turbo, one without
        runtime.Start(0), wait(30);
        const int onMap = walk(MenuPages::kTuningPage);
        press(menu::pad::kCross), wait(30);
        Check(runtime.PageId() == MenuPages::kTuningPage && opened == -9, "the Tuning Shop's page");
        picture("tuning-hub.png");
        std::set<uint32_t> buttons;
        for (const auto& it : runtime.Page().items) {
            if (it.Type() || !it.Target() || it.Target() < 0x10000) continue;
            buttons.insert(it.Target());
            for (const auto& other : runtime.Page().items)
                if (&other != &it && !other.Type() && other.Target() >= 0x10000)
                    Check(it.x1 <= other.x0 || other.x1 <= it.x0 || it.y1 <= other.y0 || other.y1 <= it.y0, "two buttons on one place");
        }
        Check(buttons.size() == 11 && buttons.contains(MenuPages::kIntakePage) && buttons.contains(MenuPages::kGaugesPage) && buttons.contains(MenuPages::kServicePage), "ten departments and service");
        int most = 0;
        for (const uint32_t to : buttons) { // every one of them from the first place of the arrow
            runtime.Start(MenuPages::kTuningPage), wait(30);
            most = std::max(most, walk(to));
        }
        runtime.Start(MenuPages::kTuningPage), wait(30);
        walk(MenuPages::kServicePage), press(menu::pad::kCross);
        Check(opened == (0x50 | menu::MenuActions::kTuningShop) && runtime.PageId() == MenuPages::kTuningPage, "the service");
        runtime.Start(MenuPages::kTuningEngine), wait(30);
        for (const auto& [page, kind] : {std::pair{MenuPages::kFuelPage, menu::MenuActions::kFuel}, std::pair{MenuPages::kIgnitionPage, menu::MenuActions::kIgnition}, std::pair{MenuPages::kTimingPage, menu::MenuActions::kTiming}, std::pair{MenuPages::kWaterPumpPage, menu::MenuActions::kWaterPump}}) {
            walk(page), press(menu::pad::kCross);
            Check(opened == (kind | menu::MenuActions::kTuningShop) && runtime.PageId() == MenuPages::kTuningEngine, "fuel or ignition does not open");
        }
        picture("tuning-engine.png");
        runtime.Start(MenuPages::kTuningPage), wait(30);
        const int inShop = walk(MenuPages::kGaugesPage);
        press(menu::pad::kCross);
        Check(opened == (menu::MenuActions::kGauges | menu::MenuActions::kTuningShop) && runtime.PageId() == MenuPages::kTuningPage, "the gauges");

        // What the game opens for that number, for a car with a turbo and one without.
        const auto save = [&](gt2game::PartsShop& s, const std::string& n) {
            const auto px = s.Draw();
            std::vector<uint8_t> b(px.size() * 4);
            std::memcpy(b.data(), px.data(), b.size());
            WritePngRgba(out + "/" + n, 1280, 720, b);
        };
        {   // Through the departments to every part: the page that opens for an engine part says what it gives.
            const int gauges = opened;
            std::set<int> gains;
            for (const uint32_t department : buttons) {
                if (department == MenuPages::kServicePage || department == MenuPages::kGaugesPage || MenuPages::ExtraPage(department)) continue;
                runtime.Start(MenuPages::kTuningPage), wait(30);
                walk(department), press(menu::pad::kCross), wait(30);
                Check(runtime.PageId() == department, "a department does not open");
                std::set<uint32_t> targets;
                for (const auto& it : runtime.Page().items)
                    if (!it.Type() && it.Target() && it.Target() < 0x10000 && PartKindOfPage(pages.Page(it.Target())) >= 0) targets.insert(it.Target());
                for (const uint32_t to : targets) {
                    opened = -9;
                    walk(to), press(menu::pad::kCross);
                    Check(opened >= 0 && opened & menu::MenuActions::kTuningShop && runtime.PageId() == department, "a part does not open our page");
                    const int kind = opened & 0xFF;
                    if (PartRow(t, kind, GarageCarAt(state.garage, 0).carId) < 0) continue;
                    gt2game::PartsShop s(state.garage, 0, kind, data.career, pages, "Toyota Chaser", {});
                    for (const auto& p : s.Parts()) // a tile opens all stages of its part
                        if (p.gain) gains.insert(p.kind);
                    if (kind == 0x2E) save(s, "tuning-way-turbo.png");
                }
            }
            for (const int kind : {9, 0x10, 0x1A, 0x1B, 0x1C, 0x1D, 0x1E, 0x1F, 0x20, 0x2E, 0x2F, 0x30, 0x31})
                Check(gains.contains(kind) || PartRow(t, kind, GarageCarAt(state.garage, 0).carId) < 0, "no gain behind the tiles for part " + std::to_string(kind));
            std::printf("engine parts with a gain behind the tiles: %zu\n", gains.size());
            opened = gauges;
        }
        // The driving aids and the ECU moved to the electronics: no other department leads to them.
        for (const uint32_t department : buttons) {
            if (department == MenuPages::kServicePage || department == MenuPages::kGaugesPage || MenuPages::ExtraPage(department)) continue;
            for (const auto& it : pages.Page(department).items) {
                if (it.Type() || !it.Target() || it.Target() >= 0x10000) continue;
                const int kind = PartKindOfPage(pages.Page(it.Target()));
                Check(kind != 0 && kind != 0x26 && kind != 6, "a driving aid or an ECU outside the electronics");
            }
        }
        for (int slot = 0; slot < 2; slot++) {
            auto& car = GarageCarAt(state.garage, slot);
            const bool turbo = DynoPartsOf(t, car.config).Turbo();
            if (!slot && !turbo) { // a turbo kit first
                for (const int kind : {9, 0x2E}) {
                    gt2game::PartsShop s(state.garage, 0, kind, data.career, pages, "car", {});
                    s.Accept(), Check(s.Accept(), "no turbo: " + s.Message());
                }
            }
            gt2game::PartsShop shop(state.garage, slot, opened & 0xFF, data.career, pages, slot ? "Honda Civic" : "Toyota Chaser", {});
            // The ECU, the gauges, then whatever driving aids the disc has for the car.
            std::vector<int> kinds, expected = slot ? std::vector<int>{0x61} : std::vector<int>{0x60, 0x61};
            const bool ecu = PartRow(t, 6, car.carId) >= 0;
            if (ecu) expected.insert(expected.begin(), 6);
            for (const auto& p : shop.Parts()) kinds.push_back(p.kind);
            Check(!ecu || shop.Parts()[0].gain, "no gain of the ECU");
            for (const int kind : {0x26, 0, 0x19}) if (PartRow(t, kind, car.carId) >= 0) expected.push_back(kind);
            Check(kinds == expected, "electronics on offer for car " + std::to_string(slot));
            std::printf("electronics of car %d: %zu parts\n", slot, kinds.size());
            const int32_t money = state.garage.money;
            if (!slot) save(shop, "gauges-shop.png");
            int paid = 0;
            if (ecu) shop.Move(1);
            for (size_t i = ecu, last = i + (slot ? 1 : 2); i < last; i++) {
                paid += shop.Parts()[i].price;
                Check(!shop.Accept() && shop.Accept() && shop.Parts()[i].fitted, "not bought: " + shop.Message());
                save(shop, "gauges-shop-fitted-" + std::to_string(slot) + ".png");
                shop.Move(1);
            }
            Check(state.garage.money == money - paid && paid == (slot ? 300 : 550), "the price");
            Check(gauges::Fitted(car.config.byte7B, gauges::kMixture) && gauges::Fitted(car.config.byte7B, gauges::kBoost) == !slot, "not on the car");
            while (shop.Parts()[size_t(shop.Selected())].kind != 0x61 && shop.Move(-1)) {}
            Check(shop.Accept() && !gauges::Fitted(car.config.byte7B, gauges::kMixture) && state.garage.money == money - paid, "does not come off");
        }

        // The name logos: a car's own one, else its name; never another car's.
        std::map<std::vector<uint8_t>, std::string> seen;
        size_t own = 0, written = 0, discCars = 0;
        std::vector<menu::MenuCarLogo> sheet;
        for (size_t i = 0; i < data.career.cars.Count(); i++) {
            const uint32_t id = data.career.cars.BaseAt(i).carId;
            const std::string code = UnpackCarId(id);
            const auto logo = menu::LoadMenuCarLogo(vol, id);
            if (logo) { own++; continue; }
            const std::string words = gt2game::LogoName(pages, data.career.cars, id);
            if (words.empty() && code[0] != 'z') { discCars++; continue; } // entries of the disc that are no cars
            const auto made = gt2game::NameLogo(words);
            Check(made && !words.empty(), "no name for " + code);
            Check(made->Width() <= 256 && made->Height() <= 255 - menu::MenuCarLogo::kImageY && made->clutWords == 16, "the logo does not fit: " + words);
            Check(made->image.size() == size_t(made->imageWords) * made->imageRows * 2, "size of " + words);
            for (int y = 0; y < made->Height(); y++) // nothing cut at the sides
                Check(!(made->image[size_t(y) * size_t(made->Width() / 2)] & 15) && !(made->image[size_t(y + 1) * size_t(made->Width() / 2) - 1] >> 4), "cut off: " + words);
            Check(std::any_of(made->image.begin(), made->image.end(), [](uint8_t b) { return (b >> 4) > 11; }), "an empty logo: " + words);
            written++;
        }
        std::printf("logos: %zu cars with their own, %zu written, %zu entries without a name\n", own, written, discCars);
        std::vector<std::string> names;
        for (const auto& c : pages.ShowroomCars()) if (c.make == pages.ShowroomOwnBrand()) names.push_back(gt2game::LogoName(pages, data.career.cars, c.id));
        size_t k = 0;
        std::map<int, int> widths;
        for (const auto& c : pages.ShowroomCars()) if (c.make != pages.ShowroomOwnBrand() && (k++ % 60 == 0 || c.name.size() > 60)) names.push_back(gt2game::LogoName(pages, data.career.cars, c.id));
        const int rows = int(names.size() + 2) / 3 * 56;
        std::vector<uint8_t> image(size_t(780 * rows * 4), 0);
        for (size_t i = 3; i < image.size(); i += 4) image[i] = 255;
        for (size_t i = 0; i < names.size(); i++) {
            const auto l = *gt2game::NameLogo(names[i]);
            for (int y = 0; y < l.Height(); y++)
                for (int x = 0; x < l.Width(); x++) {
                    const int v = l.image[size_t(y * l.Width() / 2 + x / 2)] >> (x & 1 ? 4 : 0) & 15;
                    const size_t at = (size_t(int(i) / 3 * 56 + 28 - l.Height() / 2 + y) * 780 + size_t(int(i % 3) * 260 + 130 - l.Width() / 2 + x)) * 4;
                    const int c = l.clut[size_t(v) * 2] & 31;
                    for (int n = 0; n < 3; n++) image[at + size_t(n)] = uint8_t(c << 3 | c >> 2);
                }
        }
        WritePngRgba(out + "/name-logos.png", 780, rows, image);

        // The garage as the player sees it: the list, a car, its logo.
        uint32_t home = 0;
        for (uint32_t id = 0; id < pages.Count() && !home; id++) for (const auto& it : pages.Page(id).items) if (it.Type() == 9) home = id;
        std::set<uint32_t> withLogo;
        for (uint32_t id = 0; id < pages.Count(); id++) for (const auto& it : pages.Page(id).items) if (it.Type() == 0x11) withLogo.insert(id);
        std::printf("garage page %u, %zu pages show a logo\n", home, withLogo.size());
        add("nprin");
        for (int slot = 0; slot < 3; slot++) {
            runtime.Start(home), wait(30);
            for (size_t i = 0; i < runtime.Page().items.size(); i++) if (runtime.Page().items[i].Type() == 9) {
                // onto the list, into it, down to the car
                for (int n = 0; n < 8 && runtime.CursorState().item != int(i); n++) press(n & 1 ? menu::pad::kDown : menu::pad::kRight);
            }
            press(menu::pad::kCross);
            for (int n = 0; n < slot; n++) press(menu::pad::kDown);
            press(menu::pad::kCross), wait(40);
            const uint32_t model = runtime.Car().modelId;
            Check(runtime.Car().shown && model == GarageCarAt(state.garage, slot).modelId, "the garage does not show car " + std::to_string(slot) + ": page " + std::to_string(runtime.PageId()));
            auto logo = menu::LoadMenuCarLogo(vol, model);
            Check(logo.has_value(), "whose logo");
            if (!logo) logo = gt2game::NameLogo(gt2game::LogoName(pages, data.career.cars, model));
            runtime.SetCarLogo(std::move(logo));
            picture("garage-" + std::to_string(slot) + ".png");
        }
        std::cout << "way to the gauges passed: " << onMap << " presses on the map, " << inShop << " from the service, at most " << most << " to any button\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL " << e.what() << "\n";
        return 1;
    }
}

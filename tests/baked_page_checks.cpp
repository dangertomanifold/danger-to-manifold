// Our pictures of whole menu pages (gt2formats/baked_pages.h): every page of the pack's list stands on its picture, its items lie
// in the frame and off each other, the pad reaches all of them, and the map has no car wash. argv[1] = the disc.
#include "gt2export/png_writer.h"
#include "gt2formats/baked_pages.h"
#include "gt2formats/disc_pages.h"
#include "gt2formats/gt_menu.h"
#include "gt2vfs/disc_image.h"
#include "gt2vfs/gtfs.h"
#include <algorithm>
#include <iostream>
#include <set>
#include <sstream>
using namespace gt2;
static void Check(bool ok, const std::string& what) { if (!ok) throw std::runtime_error(what); }
int main(int argc, char** argv) {
    try {
        Check(argc > 1, "arguments");
        const DiscImage disc(argv[1]);
        const GtfsVolume vol(disc);
        // The pack's pictures, or (a pack without them) the pages put together from the disc.
        const bool pack = vol.Has("carparam/pages/pages.txt");
        std::vector<uint8_t> bytes, newer; // newer: the dealers without their TUNE
        if (pack) bytes = vol.Read("carparam/pages/pages.txt"), newer = vol.Read("carparam/pages/salons.txt");
        else {
            const std::string all = disc_page::List();
            bytes.assign(all.begin(), all.end());
            std::string dealers;
            for (size_t at = all.find("page "); at != std::string::npos;) {
                const size_t next = all.find("\npage ", at);
                const std::string one = all.substr(at, next == std::string::npos ? next : next + 1 - at);
                if (one.find("@photo") != std::string::npos) dealers += one;
                at = next == std::string::npos ? next : next + 1;
            }
            newer.assign(dealers.begin(), dealers.end());
        }
        const auto salons = baked_page::Book::Parse(std::string(newer.begin(), newer.end()));
        const auto list = baked_page::Book::Parse(std::string(bytes.begin(), bytes.end()) + '\n' + std::string(newer.begin(), newer.end()));
        const MenuPages pages = MenuPages::Load(vol);
        std::set<std::string> seen;
        size_t reached = 0;
        for (const auto& [id, known] : list) {
            const std::string at = "page " + std::to_string(id) + ": ";
            const MenuPage page = pages.Page(id);
            Check(page.baked != nullptr, at + "not on its picture");
            std::string key = known.picture;
            for (const auto& o : known.over) key += ' ' + o;
            for (const auto& l : known.lay) key += ' ' + l.piece;
            if (seen.insert(key).second && seen.size() % 4 == 1) { // decoding all takes long: every fourth
                const auto& p = page.baked->Picture(id);
                Check(p.width == 1920 && p.height == 1080 && p.rgba.size() == size_t(1920) * 1080, at + "its picture");
            }
            std::vector<const MenuItem*> signs;
            for (const auto& it : page.items) if (MenuItemSelectable(it)) signs.push_back(&it);
            Check(!signs.empty(), at + "nothing to choose");
            for (const auto* a : signs) {
                Check(a->x0 >= 0 && a->x1 <= 512 && a->y0 >= 0 && a->y1 <= 480 && a->x0 < a->x1 && a->y0 < a->y1, at + "an item outside the frame");
                if (a->Type() > 1) continue;
                for (const auto* b : signs) Check(a == b || b->Type() > 1 || a->x1 <= b->x0 || b->x1 <= a->x0 || a->y1 <= b->y0 || b->y1 <= a->y0, at + "two items on one place");
            }
            // with the four directions, from the item the page starts on to every other
            const MenuItem* start = page.DefaultItem();
            if (!start) start = signs.front();
            std::set<const MenuItem*> been{start};
            for (std::vector<const MenuItem*> queue{start}; !queue.empty();) {
                const MenuItem* from = queue.back();
                queue.pop_back();
                for (int direction = 2; direction <= 5; direction++)
                    if (const MenuItem* to = MenuNearestItem(page, from->CenterX(), from->CenterY(), direction, from, MenuItemSelectable); to && been.insert(to).second) queue.push_back(to);
            }
            for (const auto* s : signs) Check(been.contains(s), at + "the pad does not reach item " + std::to_string(s - page.items.data()));
            reached += signs.size();
        }
        Check(list.size() >= (pack ? 400u : 98u), "pages missing");
        { // nothing the player can reach leads to a make's own tuning shop (the disc has three dealers nobody can reach)
            std::set<uint32_t> been{0};
            for (std::vector<uint32_t> queue{0}; !queue.empty();) {
                const MenuPage page = pages.Page(queue.back());
                queue.pop_back();
                for (const auto& i : page.items) {
                    if (!MenuItemSelectable(i)) continue;
                    Check(i.Type() != 0x98, "page " + std::to_string(page.id) + " still has a tuning shop");
                    if ((i.Type() <= 1 || i.Type() == 6) && i.Target() < pages.Count() && been.insert(i.Target()).second) queue.push_back(i.Target());
                }
            }
            for (const auto& [id, known] : salons) Check(been.contains(id), "no way to dealer " + std::to_string(id));
        }
        for (const auto& [id, known] : salons) { // the signs stand in one row without a hole
            const MenuPage page = pages.Page(id);
            std::vector<int> row;
            for (const auto& i : page.items) if (MenuItemSelectable(i) && i.y0 > 300 && i.y0 < 405) row.push_back(i.x0);
            std::sort(row.begin(), row.end());
            Check(row.size() >= 2 && page.items.size() == page.bakedLights.size(), "dealer " + std::to_string(id) + ": its signs");
            for (size_t i = 1; i < row.size(); i++) Check(std::abs(row[i] - row[i - 1] - 92) <= 1, "dealer " + std::to_string(id) + ": a hole between its signs");
        }
        Check(salons.size() == 35, "dealers missing");
        const MenuPage map = pages.Page(0);
        Check(map.cityMap && std::none_of(map.items.begin(), map.items.end(), [](const auto& i) { return i.Type() == 0xAD; }), "the map still has the car wash");
        { // the board of the backyard mods next to the settings
            const MenuPage car = pages.Page(baked_page::kGarageCar);
            Check(std::any_of(car.items.begin(), car.items.end(), [](const auto& i) { return i.Type() == 0 && MenuItemSelectable(i) && i.Target() == MenuPages::kBackyardPage; }), "no backyard");
            const auto& p = car.baked->Picture(baked_page::kGarageCar);
            if (argc > 2) WritePngRgba(argv[2], 1920, 1080, std::span(reinterpret_cast<const uint8_t*>(p.rgba.data()), p.rgba.size() * 4));
        }
        bool refused = false;
        try { baked_page::Book::Parse("item 0 0 0 1 2 3 4 0 0 0 0\n"); } catch (const std::exception&) { refused = true; }
        Check(refused, "a malformed list is taken");
        std::cout << "menu page pictures: " << list.size() << " pages, " << reached << " items reached with the pad\n";
        return 0;
    } catch (const std::exception& e) { std::cerr << "FAILED: " << e.what() << '\n'; return 1; }
}

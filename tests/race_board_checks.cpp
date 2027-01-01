// Our pages of the races to choose from: <disc.raw2352> [out folder]. Every page of the disc is laid out, every race of it can be
// started, the pad reaches everything, the texts have their facts.
#include <algorithm>
#include <cstdio>
#include <iostream>
#include <set>

#include "game/career/banger_cup.h"
#include "game/career/special_events.h"
#include "game/menu/menu_runtime.h"
#include "gt2export/png_writer.h"
#include "gt2formats/gt_menu.h"
#include "gt2formats/gt_menu_images.h"
#include "gt2vfs/disc_image.h"
#include "gt2vfs/gtfs.h"
#include "race_board.h"

using namespace gt2;
int main(int argc, char** argv) try {
    if (argc < 2) return std::printf("usage: gt2raceboardchecks <disc> [out folder]\n"), 2;
    const std::string out = argc > 2 ? argv[2] : "";
    const DiscImage disc(argv[1]);
    const GtfsVolume vol(disc);
    const MenuPages pages = MenuPages::Load(vol);
    const MenuAssets assets = MenuAssets::Load(disc, vol);
    const menu::MenuData data = menu::MenuData::Load(disc, vol);
    gt2game::RaceBoard board(vol, pages, assets, data);
    int failed = 0, count = 0;
    std::set<std::string> events;
    const auto check = [&](bool ok, const std::string& what) { if (!ok) std::printf("FAIL  %s\n", what.c_str()), failed++; };
    std::vector<uint32_t> all;
    for (uint32_t id = 0; id < 4000; id++) all.push_back(id);
    for (uint32_t id = race_page::kOurs; race_page::Own(id); id++) all.push_back(id);
    for (const uint32_t id : all) {
        if (!race_page::Find(id)) continue;
        const std::string name = "page " + std::to_string(id);
        const MenuPage old = pages.RacePage(id), page = pages.Page(id);
        if (!page.raceBoard) { check(false, name + ": the disc's page is shown"); continue; }
        count++;
        const auto& layout = *page.raceBoard;
        std::set<uint32_t> targets, now;
        for (const auto& it : old.items) if (it.Has(menu_item_flag::kAction)) targets.insert(it.Target());
        for (const auto& it : page.items) if (it.Has(menu_item_flag::kAction)) now.insert(it.Target());
        if (layout.page->more) targets.erase(layout.page->more);
        check(targets == now, name + ": a way is gone");
        for (const auto& row : layout.rows) {
            events.insert(row.event);
            const auto& go = page.items.at(size_t(row.go));
            check(go.Name() == row.event && go.Has(menu_item_flag::kEvent) && !go.Has(menu_item_flag::kRacePath3), name + ": the button starts another race");
            if (row.demo >= 0) check(page.items.at(size_t(row.demo)).Name() == row.event && page.items[size_t(row.demo)].Has(menu_item_flag::kRacePath3), name + ": the demo is another race");
            const auto& f = board.Facts(row.event);
            check(layout.page->kind == race_page::Kind::kGenerator || (!f.legs.empty() && (f.prizes[0] || f.bonus)), name + ": " + row.event + " without facts");
            for (const auto& leg : f.legs) check(!leg.course.empty() && leg.course != leg.file, name + ": " + row.event + " on the course '" + leg.course + "'");
        }
        for (const auto& tile : layout.tiles) check(!tile.events.empty(), name + ": a tile without races");
        for (const auto& a : page.items) {
            if (!MenuItemSelectable(a)) continue;
            check(a.x1 > a.x0 && a.y1 > a.y0 && a.CenterX() >= 0 && a.CenterX() <= 512 && a.y0 >= 0 && a.y1 <= 480, name + ": an item outside the frame");
            for (const auto& b : page.items) check(&a == &b || !MenuItemSelectable(b) || a.x1 <= b.x0 || b.x1 <= a.x0 || a.y1 <= b.y0 || b.y1 <= a.y0, name + ": two items overlap");
        }
        check(page.DefaultItem() != nullptr, name + ": the arrow has no place to start");
        if (!page.DefaultItem()) continue;
        std::set<const MenuItem*> seen{page.DefaultItem()};
        for (bool more = true; more;) {
            more = false;
            for (const MenuItem* from : std::set<const MenuItem*>(seen))
                for (int d = 2; d < 6; d++) // up, down, left, right
                    if (const MenuItem* to = MenuNearestItem(page, from->CenterX(), from->CenterY(), d, from)) more |= seen.insert(to).second;
        }
        for (const auto& it : page.items) check(!MenuItemSelectable(it) || seen.contains(&it), name + ": an item the pad does not reach");
        const int lit = int(page.DefaultItem() - page.items.data());
        const auto some = [](const std::string& e) {
            int k = 0;
            for (char ch : e) k = k * 7 + ch;
            static constexpr int kEntries[] = {1, 1, -3, -7, -4};
            return gt2game::RaceStanding{(k & 0x7FFF) % 6, kEntries[(k & 0x7FFF) % 5]};
        };
        const auto first = board.Picture(page, lit, some).rgba;
        const int number = board.Number();
        check(board.Picture(page, lit, some).rgba == first && board.Number() == number, name + ": drawn again without a change");
        check(board.Picture(page, -1, some).rgba != first && board.Number() != number, name + ": the chosen item does not show");
        MenuRenderState state;
        state.cursorItem = lit, state.currentCar = "BMW 330Ci";
        MenuFrame frame = BuildMenuFrame(assets, page, state);
        check(!frame.prims.empty() && frame.prims.size() < 200, name + ": the disc's page shows through");
        const auto& p = board.Picture(page, lit, some);
        if (!out.empty()) WritePngRgba(out + "/races-" + std::to_string(id) + ".png", p.width, p.height, {reinterpret_cast<const uint8_t*>(p.rgba.data()), p.rgba.size() * 4});
    }
    for (const auto& e : career::SpecialEvents()) check(events.contains(e.id), std::string(e.id) + " stands on no page");
    for (const auto& g : career::banger::kGroups) check(events.contains(g.id), std::string(g.id) + " stands on no page");
    { // the home page counts ours as well, and every one once
        const auto home = pages.Page(831);
        for (const auto& tile : home.raceBoard->tiles)
            if (tile.target == race_page::kOurs) check(tile.events.size() == career::SpecialEvents().size() + std::size(career::banger::kGroups), "not all of ours behind their tile");
            else for (const auto& e : tile.events) check(!career::SpecialEventOf(e), e + " is counted among the disc's");
        check(home.raceBoard->tiles.size() == 5, "the home page without our tile");
        const auto at = [&](int i) { return &home.items[size_t(home.raceBoard->tiles[size_t(i)].item)]; };
        for (int i : {2, 3}) check(MenuNearestItem(home, at(i)->CenterX(), at(i)->CenterY(), 3, at(i)) == at(4), "down from a tile does not lead to ours");
        check(MenuNearestItem(home, at(4)->CenterX(), at(4)->CenterY(), 2, at(4)) == at(2) || MenuNearestItem(home, at(4)->CenterX(), at(4)->CenterY(), 2, at(4)) == at(3), "up from ours leads elsewhere");
    }
    check(count > 110 && events.size() > 200, "only " + std::to_string(count) + " pages with " + std::to_string(events.size()) + " races");
    std::printf(failed ? "%d checks FAILED\n" : "race board checks passed: %d pages, %zu races\n", failed ? failed : count, events.size());
    return failed != 0;
} catch (const std::exception& e) {
    return std::printf("FAIL %s\n", e.what()), 1;
}

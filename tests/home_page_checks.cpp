// Our pages of My Home, its garage and the game's status: argv[1] = the disc's image, [2] = a folder for the pictures.
#include "game/menu/menu_nav.h"
#include "gt2export/png_writer.h"
#include "gt2formats/gt_menu_images.h"
#include "gt2formats/home_pages.h"
#include "gt2vfs/disc_image.h"
#include "gt2vfs/gtfs.h"
#include <iostream>
#include <set>

using namespace gt2;
namespace hp = gt2::home_page;
static void Check(bool ok, const std::string& what) { if (!ok) throw std::runtime_error(what); }
int main(int argc, char** argv) {
    try {
        Check(argc > 2, "arguments");
        const DiscImage disc(argv[1]);
        const GtfsVolume vol(disc);
        const MenuPages pages = MenuPages::Load(vol);
        const MenuAssets assets = MenuAssets::Load(disc, vol);
        for (size_t i = 0; i < std::size(hp::kPages); i++) {
            const uint32_t id = hp::kPages[i];
            const std::string name = "page " + std::to_string(id);
            const MenuPage page = pages.Page(id);
            Check(page.homePage == hp::kFirstPicture + int(i), name + ": the disc's page is shown");
            for (const MenuItem& a : page.items) {
                Check(a.x1 > a.x0 && a.y1 > a.y0 && a.x0 >= 0 && a.x1 <= 512 && a.y1 <= 480, name + ": an item outside the frame");
                for (const MenuItem& b : page.items)
                    Check(&a == &b || a.Type() > 1 || b.Type() > 1 || a.x1 <= b.x0 || b.x1 <= a.x0 || a.y1 <= b.y0 || b.y1 <= a.y0, name + ": two buttons overlap");
            }
            // The pad reaches every button.
            std::set<const MenuItem*> seen{page.DefaultItem() ? page.DefaultItem() : &page.items.front()};
            for (bool more = true; more;) {
                more = false;
                for (const MenuItem* from : std::set<const MenuItem*>(seen))
                    for (int d = 2; d < 10; d++)
                        if (const MenuItem* to = MenuNearestItem(page, from->CenterX(), from->CenterY(), d, from)) more |= seen.insert(to).second;
            }
            for (const MenuItem& it : page.items) Check(!MenuItemSelectable(it) || seen.contains(&it), name + ": a button the pad does not reach");
            WritePngRgba(std::string(argv[2]) + "/home-" + std::to_string(id) + ".png", MenuCanvas::kWidth, MenuCanvas::kHeight, RenderMenuPage(assets, page, {}).canvas.Rgba());
        }
        { // the straight ways on My Home: across the four signs, up to the top row, down to the way out
            const MenuPage page = pages.Page(hp::kHome);
            const auto sign = [&](uint32_t target, bool top = false) {
                for (const MenuItem& it : page.items) if (it.Type() <= 1 && it.Target() == target && (it.y0 < 100) == top) return &it;
                throw std::runtime_error("My Home without a sign");
            };
            const auto go = [&](const MenuItem* from, int d) { return MenuNearestItem(page, from->CenterX(), from->CenterY(), d, from); };
            Check(page.DefaultItem() == sign(0x397), "the arrow does not start at the garage");
            Check(go(sign(0x397), 5) == sign(MenuPages::kUnitsPage) && go(sign(MenuPages::kUnitsPage), 5) == sign(0x396) && go(sign(0x396), 5) == sign(MenuPages::kAchievementsPage) && go(sign(MenuPages::kAchievementsPage), 5) == sign(0x387), "right does not go along the signs");
            Check(go(sign(0x387), 4) == sign(MenuPages::kAchievementsPage) && go(sign(MenuPages::kAchievementsPage), 4) == sign(0x396) && go(sign(0x396), 4) == sign(MenuPages::kUnitsPage) && go(sign(MenuPages::kUnitsPage), 4) == sign(0x397), "left does not go along the signs");
            Check(go(sign(0x397), 2)->y0 < 100 && go(sign(0x397), 3)->y0 > 400, "up or down from the garage");
        }
        { // the licence held changes the status page's picture, medals alone do not
            const MenuPage page = pages.Page(hp::kStatus);
            MenuRenderState none, some, b, super;
            some.licences[5][2] = 4;
            b.licences[5].fill(1);
            for (auto& l : super.licences) l.fill(4);
            const auto picture = [&](const MenuRenderState& s) { return BuildMenuFrame(assets, page, s).Picture().rgba; };
            const auto empty = picture(none);
            Check(picture(some) == empty, "a licence with one test passed");
            Check(picture(b) != empty && picture(super) != empty && picture(super) != picture(b), "the licence held does not show");
        }
        std::cout << "home pages ok\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << "\n";
        return 1;
    }
}

// Our pages of the licence centre: argv[1] = the disc's image, [2] = a folder for the pictures and for a career with medals.
#include "../tools/gt2game/licence_card.h"
#include "game/career/career_state.h"
#include "game/menu/menu_nav.h"
#include "gt2export/png_writer.h"
#include "gt2formats/gt_menu_images.h"
#include "gt2formats/licence_pages.h"
#include "gt2formats/race_menu_assets.h"
#include "gt2vfs/disc_image.h"
#include "gt2vfs/gtfs.h"
#include <cstring>
#include <iostream>
#include <set>

using namespace gt2;
namespace lp = gt2::licence_page;
static void Check(bool ok, const std::string& what) { if (!ok) throw std::runtime_error(what); }
int main(int argc, char** argv) {
    try {
        Check(argc > 2, "arguments");
        const std::string out = argv[2];
        const DiscImage disc(argv[1]);
        const GtfsVolume vol(disc);
        const MenuPages pages = MenuPages::Load(vol);
        const MenuAssets assets = MenuAssets::Load(disc, vol);
        MenuRenderState state;
        for (int t = 0; t < 10; t++) state.licences[5][size_t(t)] = uint8_t(1 + (t + 3) % 4), state.licences[4][size_t(t)] = uint8_t(t < 6 ? 4 - t % 3 : 0);
        std::set<std::string> tests;
        for (size_t i = 0; i < std::size(lp::kPages); i++) {
            const uint32_t id = lp::kPages[i];
            const std::string name = "page " + std::to_string(id);
            const MenuPage page = pages.Page(id);
            Check(page.licencePage == lp::kFirstPicture + int(i), name + ": the disc's page is shown");
            for (const MenuItem& a : page.items) {
                if (a.Has(menu_item_flag::kEvent)) tests.insert(a.Name());
                if (a.Type() > 1) continue;
                Check(a.x1 > a.x0 && a.y1 > a.y0 && a.x0 >= 0 && a.x1 <= 512 && a.y1 <= 480, name + ": an item outside the frame");
                for (const MenuItem& b : page.items)
                    Check(&a == &b || b.Type() > 1 || a.x1 <= b.x0 || b.x1 <= a.x0 || a.y1 <= b.y0 || b.y1 <= a.y0, name + ": two items overlap");
            }
            // The pad reaches every item that can be chosen (the super licence held, too).
            std::set<const MenuItem*> seen{page.DefaultItem() ? page.DefaultItem() : &page.items.front()};
            for (bool more = true; more;) {
                more = false;
                for (const MenuItem* from : std::set<const MenuItem*>(seen))
                    for (int d = 2; d < 10; d++)
                        if (const MenuItem* to = MenuNearestItem(page, from->CenterX(), from->CenterY(), d, from)) more |= seen.insert(to).second;
            }
            for (const MenuItem& it : page.items) Check(!MenuItemSelectable(it) || seen.contains(&it), name + ": an item the pad does not reach");
            const MenuRender r = RenderMenuPage(assets, page, state);
            WritePngRgba(out + "/licence-" + std::to_string(id) + ".png", MenuCanvas::kWidth, MenuCanvas::kHeight, r.canvas.Rgba());
        }
        Check(tests.size() == 60, "not all sixty tests stand on the pages");
        { // the medals are on the picture, and only they change it
            const MenuPage page = pages.Page(0x39A);
            MenuRenderState none, one;
            one.licences[5][3] = 4;
            const auto before = BuildMenuFrame(assets, page, none).Picture().rgba;
            Check(before == city_map::Picture(page.licencePage).rgba, "a mark without a medal");
            Check(BuildMenuFrame(assets, page, one).Picture().rgba != before, "a gold medal does not show");
        }
        { // a career with these medals for the real game, and the test's own page
            career::CareerSave save;
            save.state = career::NewCareer(career::ReadNewGameDefaults(disc));
            save.header.assign(0x200, 0), std::memcpy(save.header.data(), "SC", 2);
            for (size_t l = 0; l < 6; l++) for (size_t t = 0; t < 10; t++) save.state.licences[l][t].passed = decltype(save.state.licences[l][t].passed)(state.licences[l][t]);
            career::SaveCareer(out + "/medals.sav", save);
            gt2game::LicenceCard card;
            card.rows.fill(true), card.rows[gt2::screens::kLicenceReplay] = card.rows[gt2::screens::kLicenceSaveReplay] = false;
            card.selected = gt2::screens::kLicenceStart;
            auto& s = card.info;
            save.state.licences[5][0].times[0].time[0] = 38712, career::SaveCareer(out + "/medals.sav", save);
            s.licence = 5, s.test = 3, s.bestTime = 38712, s.title = "Circle Track 1: Acceleration Basics", s.carName = "Toyota Vitz F '99", s.carPower = 68, s.medals = state.licences[5];
            s.medalTimes = {38650, 38900, 39800}, s.description = {"Start from a still position and stop as quickly as", "possible within the area past the 1,000-meter finish", "line.  It is best to switch from full acceleration to", "full braking.  Hint: use the distance markers to", "learn where to start braking."};
            const RaceMenuAssets texts = RaceMenuAssets::Load(disc, vol, RaceMenuAssets::Pictures::kLicence);
            for (int l = 0; l < 6; l++) for (int t = 0; t < 10; t++) {
                const auto of = texts.Licence(l, t);
                std::cout << l << ' ' << t << ' ' << of.title << '\n';
                for (const auto& line : of.lines) std::cout << "   |" << line << '\n';
                if (int(of.lines.size()) > int(s.description.size())) s.description = of.lines;
            }
            for (int k = 0; k < 3; k++) {
                if (k == 1) card.transmission = 1;
                if (k == 2) card.transmission = -1, card.selected = 0, s.licence = 1;
                const auto px = gt2game::DrawLicenceCard(card);
                std::vector<uint8_t> b(px.size() * 4);
                std::memcpy(b.data(), px.data(), b.size());
                WritePngRgba(out + "/card" + std::to_string(k) + ".png", 1280, 720, b);
            }
        }
        std::cout << "licence pages ok\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << "\n";
        return 1;
    }
}

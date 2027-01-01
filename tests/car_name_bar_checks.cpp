// The current car's name in the bar at the foot of the menus: every name of the pack stays inside the picture, 4:3 and wide,
// with and without the racing body's sign. argv[1] = the disc, [2] = a file for the list of the shortened ones (optional).
#include "game/menu/menu_runtime.h"
#include "gt2formats/gt_menu_images.h"
#include "gt2formats/name_fit.h"
#include "gt2vfs/disc_image.h"
#include "gt2vfs/gtfs.h"
#include <fstream>
#include <iostream>
using namespace gt2;
static void Check(bool ok, const std::string& what) { if (!ok) throw std::runtime_error(what); }
int main(int argc, char** argv) {
    try {
        Check(argc > 1, "arguments");
        const auto shortTo = [](std::string s, size_t n) { return ShortName(std::move(s), [n](const std::string& t) { return t.size() <= n; }); };
        Check(shortTo("Opel  Astra", 20) == "Opel Astra", "two spaces");
        Check(shortTo("Nissan SKYLINE GT-R (R34) '00", 24) == "Nissan SKYLINE GT-R '00", "without the brackets");
        Check(shortTo("Nissan SKYLINE GT-R (R34) '00", 21) == "Nissan SKYLINE... '00", "the year stays");
        Check(shortTo("Nissan SKYLINE GT-R (R34) '00", 10) == "Nissan...", "the first word");
        const DiscImage disc(argv[1]);
        const GtfsVolume vol(disc);
        const auto data = menu::MenuData::Load(disc, vol);
        const auto assets = MenuAssets::Load(disc, vol);
        std::vector<MenuPrim> gap;
        MenuTextWriter(assets.fonts, gap).Draw(u" ", false, false, 0, 0, 0);
        const auto space = [&](const MenuPrim& p) { return p.u == gap[0].u && p.v == gap[0].v; };
        std::ofstream list(argc > 2 ? argv[2] : "/dev/null");
        size_t names = 0, small = 0, cut = 0, cutWide = 0;
        for (size_t row = 0; row < 5000; row++) {
            std::u16string name;
            try { name = data.String(CarCatalogueAt(data.career.tables, row).modelName); } catch (const std::exception&) { break; }
            if (name.empty()) continue;
            names++;
            for (const int right : {506, 585})
                for (const bool racing : {false, true}) {
                    std::vector<MenuPrim> out;
                    MenuTextWriter text(assets.fonts, out);
                    const std::u16string whole = racing ? data.racingPrefix + name : name;
                    std::string plain;
                    for (char16_t c : name) plain += c < 128 ? char(c) : '?';
                    const std::string at = plain + " to " + std::to_string(right) + ": ";
                    const int end = text.Fitted(whole, false, 351, 461, right, 0x6E6E6E);
                    Check(end <= right, at + "ends at " + std::to_string(end));
                    Check(!out.empty(), at + "nothing drawn");
                    bool two = false;
                    for (const auto& p : out) {
                        if (space(p)) continue;
                        const float x = p.fit[2] > 0 ? p.fit[0] : p.x[0], w = p.fit[2] > 0 ? p.fit[2] : p.w, y = p.fit[2] > 0 ? p.fit[1] : p.y[0], h = p.fit[2] > 0 ? p.fit[3] : p.h;
                        Check(x >= 350 && x + w <= right + 2, at + "a letter outside");
                        Check(y >= 440 && y + h <= 470, at + "a letter off the bar: " + std::to_string(y) + " + " + std::to_string(h));
                        Check(p.fit[2] == 0 || w >= p.w * .5f, at + "letters too narrow");
                        two |= p.fit[2] > 0 && h < p.h;
                    }
                    if (text.Width(whole, false, false) <= right - 351) Check(out[0].fit[2] == 0, at + "a short name changed");
                    size_t letters = 0, want = 0;
                    for (const auto& p : out) letters += !space(p);
                    std::vector<MenuPrim> all;
                    MenuTextWriter(assets.fonts, all).Draw(whole, false, false, 0, 0, 0);
                    for (const auto& p : all) want += !space(p);
                    if (!racing) { small += two && right > 512; if (letters != want) (right > 512 ? cutWide : cut)++, list << right << ' ' << letters << '/' << want << ' ' << plain << '\n'; }
                }
        }
        Check(names > 1000, "names missing: " + std::to_string(names));
        Check(cutWide * 50 < names, "too many names cut in a wide picture: " + std::to_string(cutWide));
        std::cout << names << " names fit; wide: " << small << " on two lines, " << cutWide << " shortened; 4:3: " << cut << " shortened\n";
        return 0;
    } catch (const std::exception& e) { std::cerr << "failed: " << e.what() << '\n'; return 1; }
}

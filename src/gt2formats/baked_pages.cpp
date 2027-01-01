#include "gt2formats/baked_pages.h"
#include "gt2formats/backyard_art.h"
#include "gt2formats/disc_pages.h"
#include "gt2formats/garage_signs_pl.h"
#include "gt2formats/scan_sign.h"
#include "gt2formats/translate.h"
#include "gt2formats/ui_colours.h"
#include "gt2vfs/gtfs.h"
#include "gt2formats/gt_menu.h"
#include "gt2formats/hd_media.h"
#include "gt2formats/png_reader.h"
#include <algorithm>
#include <cstdlib>
#include <set>
#include <sstream>
#include <stdexcept>
namespace gt2::baked_page {

bool Old() {
    static const bool old = [] { const char* v = std::getenv("GT2_OLD_PAGES"); return v && std::string(v) == "1"; }();
    return old;
}

// "page <id> <picture> [<laid over>...]", then its "item <index> <type> <target> <x0 y0 x1 y1> <light: x0 y0 x1 y1>".
// "gone <index> <type> <target>" takes an item off the page.
std::map<uint32_t, Page> Book::Parse(const std::string& text) {
    std::map<uint32_t, Page> pages;
    Page* page = nullptr;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) {
        std::istringstream words(line);
        std::string kind;
        if (!(words >> kind)) continue;
        if (kind == "page") {
            uint32_t id = 0;
            Page p;
            if (!(words >> id >> p.picture)) throw std::runtime_error("menu pages: " + line);
            for (std::string over; words >> over;) p.over.push_back(over);
            page = &(pages[id] = std::move(p));
        } else if (kind == "item" && page) {
            baked_page::Place p;
            if (!(words >> p.item >> p.type >> p.target >> p.at.x0 >> p.at.y0 >> p.at.x1 >> p.at.y1 >> p.light.x0 >> p.light.y0 >> p.light.x1 >> p.light.y1)) throw std::runtime_error("menu pages: " + line);
            page->places.push_back(p);
        } else if (kind == "gone" && page) {
            baked_page::Place p;
            if (!(words >> p.item >> p.type >> p.target)) throw std::runtime_error("menu pages: " + line);
            page->gone.push_back(p);
        } else if (kind == "lay" && page) { // "lay <piece> [<x y of its middle>]"
            Lay l;
            if (!(words >> l.piece)) throw std::runtime_error("menu pages: " + line);
            l.placed = bool(words >> l.x >> l.y);
            page->lay.push_back(std::move(l));
        } else if (kind == "text" && page) { // "text <x0 y0 x1 y1> <the flag's x0 y0 x1 y1> <how far around its letters>"
            Text t;
            if (!(words >> t.words.x0 >> t.words.y0 >> t.words.x1 >> t.words.y1 >> t.flag.x0 >> t.flag.y0 >> t.flag.x1 >> t.flag.y1 >> t.grow)) throw std::runtime_error("menu pages: " + line);
            page->text = t;
        } else throw std::runtime_error("menu pages: " + line);
    }
    return pages;
}

std::shared_ptr<const Book> Book::Load(const GtfsVolume& vol) {
    static std::shared_ptr<const Book> kept; // the menus are entered often, the pictures are the same
    static std::string keptText;
    const std::string dir = "carparam/pages/";
    const GtfsEntry* list = vol.Find(dir + "pages.txt");
    if (Old()) return nullptr;
    if (!list) {
        static const std::shared_ptr<const Book> disc = [] { auto book = std::make_shared<Book>(); book->pages_ = Parse(disc_page::List()); return book; }();
        return disc;
    }
    const auto bytes = vol.Read(*list);
    std::string text(bytes.begin(), bytes.end()), salons;
    if (const GtfsEntry* newer = vol.Find(dir + "salons.txt")) { const auto b = vol.Read(*newer); salons.assign(b.begin(), b.end()); }
    text += '\n' + salons; // a page of the second list takes the first one's place
    if (kept && text == keptText) return kept;
    auto book = std::make_shared<Book>();
    book->pages_ = Parse(text);
    for (auto it = book->pages_.begin(); it != book->pages_.end();) {
        std::vector<std::string> names = it->second.over;
        names.push_back(it->second.picture);
        bool all = true;
        for (const auto& name : names) {
            if (book->files_.contains(name)) continue;
            const GtfsEntry* file = vol.Find(dir + name);
            if (!file) { all = false; break; }
            book->files_[name] = vol.Read(*file);
            if (const GtfsEntry* polish = vol.Find(dir + "pl-" + name)) book->files_["pl-" + name] = vol.Read(*polish); // the same picture with Polish words
        }
        it = all ? std::next(it) : book->pages_.erase(it);
    }
    kept = book, keptText = std::move(text);
    return kept;
}

const Page* Book::Find(uint32_t id) const {
    const auto found = pages_.find(id);
    return found == pages_.end() ? nullptr : &found->second;
}

bool Book::Place(MenuPage& page) const {
    const Page* ours = Find(page.id);
    if (!ours) return false;
    std::vector<MenuItem> items = page.items;
    std::vector<Box> lights(items.size());
    size_t placed = 0;
    for (size_t i = 0; i < items.size(); i++) {
        MenuItem& it = items[i];
        const uint16_t type = it.Type();
        if (type == 0x47 || type == 0x4D || type == 0x4F) { it.y0 += kBarDrop, it.y1 += kBarDrop; continue; }
        const auto lost = std::find_if(ours->gone.begin(), ours->gone.end(), [&](const auto& p) { return p.item == i; });
        if (lost != ours->gone.end()) {
            if (lost->type != type || lost->target != it.Target()) return false;
            continue;
        }
        const baked_page::Place* at = nullptr;
        for (const auto& p : ours->places) if (p.item == i) at = &p;
        if (at ? at->type != type || (type <= 1 && at->target != it.Target()) : type <= 1) return false; // another disc: its page stays
        if (!at) continue; // stands where it stood
        it.x0 = at->at.x0, it.y0 = at->at.y0, it.x1 = at->at.x1, it.y1 = at->at.y1;
        lights[i] = at->light, placed++;
    }
    if (placed != ours->places.size()) return false;
    for (size_t i = items.size(); i-- > 0;)
        if (std::any_of(ours->gone.begin(), ours->gone.end(), [&](const auto& p) { return p.item == i; })) items.erase(items.begin() + ptrdiff_t(i)), lights.erase(lights.begin() + ptrdiff_t(i));
    page.items = std::move(items);
    page.bakedLights = std::move(lights);
    return true;
}

// Where a page's orange is not ours: badges, a flag and a car; and a text whose orange is darker than the signs'.
static std::span<const ui::Region> Regions(uint32_t id) {
    static constexpr ui::Region kLotus[] = {{936, 100, 1620, 760, false}, {860, 516, 936, 760, false}}, kMini[] = {{1056, 268, 1324, 548, false}},
                                kOpel[] = {{632, 0, 1272, 470, false}}, kVw[] = {{440, 608, 448, 690, true}, {577, 608, 1500, 690, true}, {440, 690, 1500, 768, true}};
    switch (id) {
    case 1960: return kLotus;
    case 2091: return kMini;
    case 2162: return kOpel;
    case 2416: return kVw;
    default: return {};
    }
}

const city_map::Image& Book::Picture(uint32_t id, const std::function<Photo()>& photo) const {
    static city_map::Image image;
    static uint32_t shown = 0xFFFFFFFFu;
    static const Book* from = nullptr;
    static auto language = lang::Current();
    static uint64_t sharp = 0; // the HD pictures may be switched on and off
    if (shown == id && from == this && language == lang::Current() && sharp == hd::Generation()) return image;
    sharp = hd::Generation(), shown = id, from = this, language = lang::Current(), image = {};
    const auto file = [&](const std::string& name) -> const std::vector<uint8_t>& {
        const auto polish = files_.find("pl-" + name);
        return language == lang::Language::kPolish && polish != files_.end() ? polish->second : files_.at(name);
    };
    const Page* page = Find(id);
    if (!page) return image;
    if (language == lang::Language::kPolish && photo && !disc_page::Ours(page->picture)) { // the pack's Polish dealers have no sign of the used cars: put together here
        static const std::map<uint32_t, Page> dealers = [] { auto all = Parse(disc_page::List()); std::erase_if(all, [](const auto& p) { return p.second.picture != "@photo"; }); return all; }();
        if (const auto dealer = dealers.find(id); dealer != dealers.end()) page = &dealer->second;
    }
    try {
        const bool ours = disc_page::Ours(page->picture);
        if (ours) image = disc_page::Compose(*page, photo ? photo() : Photo{}, language == lang::Language::kPolish);
        else {
            const auto base = hd::DecodeRgba(file(page->picture));
            image.width = int(base.width), image.height = int(base.height), image.rgba = base.rgba;
        }
        const auto paint = [&] { if (!ours) ui::Paint(image.rgba, image.width, image.height, ui::Picture::kPhoto, image.width == 1920 ? Regions(id) : std::span<const ui::Region>()); };
        if (id == kGarageCar) paint(); // before the painted boards go on it
        if (id == kGarageCar && image.width == 1920 && image.height == 1080) {
            const bool polish = language == lang::Language::kPolish;
            const auto board = DecodePng(polish ? std::span<const uint8_t>(garage_sign_pl::kBoard) : backyard_art::Find("sign"));
            const int x0 = 240 + kBoardX * 45 / 16, y0 = kBoardY * 9 / 4 - 1; // menu pixels are 1.875 x 1.5 of the page's 1280 x 720
            for (int y = 0; y < board.height; y++)
                for (int x = 0; x < board.width; x++) {
                    const uint8_t* s = &board.rgba[(size_t(y) * size_t(board.width) + size_t(x)) * 4];
                    image.rgba[size_t(y0 + y) * 1920 + size_t(x0 + x)] = s[0] | s[1] << 8 | s[2] << 16;
                }
            const auto scan = DecodePng(polish ? std::span<const uint8_t>(garage_sign_pl::kScan) : std::span<const uint8_t>(scan_sign::kPng));
            const int sx = 240 + kScanX * 45 / 16, sy = kScanY * 9 / 4;
            for (int y = 0; y < scan.height; y++)
                for (int x = 0; x < scan.width; x++) {
                    const uint8_t* s = &scan.rgba[(size_t(y) * size_t(scan.width) + size_t(x)) * 4];
                    uint32_t& to = image.rgba[size_t(sy + y) * 1920 + size_t(sx + x)];
                    uint32_t mixed = 0;
                    for (int k = 0; k < 3; k++) mixed |= (uint32_t(s[k]) * s[3] + (to >> k * 8 & 0xFF) * (255u - s[3]) + 127) / 255 << k * 8;
                    to = mixed;
                }
        }
        for (const auto& name : page->over) {
            const auto top = DecodePng(file(name));
            if (top.width != image.width || top.height > image.height) throw std::runtime_error("menu pages: size of " + name);
            for (size_t i = 0; i < top.rgba.size() / 4; i++) {
                const uint8_t* s = &top.rgba[i * 4];
                const uint32_t c = s[0] | s[1] << 8 | s[2] << 16, a = s[3];
                if (!a) continue;
                uint32_t& to = image.rgba[i];
                uint32_t mixed = 0;
                for (int k = 0; k < 24; k += 8) mixed |= (((c >> k & 0xFF) * a + (to >> k & 0xFF) * (255 - a) + 127) / 255) << k;
                to = mixed;
            }
        }
        if (id != kGarageCar) paint();
        for (uint32_t& c : image.rgba) c |= 0xFF000000u;
    } catch (const std::exception&) {
        image.width = 16, image.height = 9, image.rgba.assign(16 * 9, 0xFF000000u); // black rather than no menu
    }
    return image;
}

} // namespace gt2::baked_page

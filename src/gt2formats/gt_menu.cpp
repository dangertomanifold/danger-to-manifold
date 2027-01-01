#include "gt2formats/brand_names.h"
#include "gt2formats/city_map.h"
#include "gt2formats/home_pages.h"
#include "gt2formats/licence_pages.h"
#include "gt2formats/race_pages.h"
#include "gt2formats/setup_sign.h"
#include "gt2formats/shop_signs.h"
#include "gt2formats/town_maps.h"
#include "gt2formats/tuning_pages.h"
#include "gt2formats/gt_menu.h"
#include "gt2formats/dyno_tune.h"
#include "gt2formats/used_sign.h"

#include <cstdio>
#include <cstdlib>
#include <set>
#include <span>
#include <cstring>
#include <stdexcept>

#include "gt2vfs/gtfs.h"
#include "gt2formats/json.h"
#include "gt2formats/car_info.h"
#include "gt2formats/car_prices.h"
#include <algorithm>

namespace gt2 {
namespace {

uint16_t U16(std::span<const uint8_t> b, size_t o) {
    if (o + 2 > b.size()) throw std::runtime_error("GM page: read beyond the end");
    return uint16_t(b[o] | (b[o + 1] << 8));
}
uint32_t U32(std::span<const uint8_t> b, size_t o) { return uint32_t(U16(b, o)) | (uint32_t(U16(b, o + 2)) << 16); }

MenuSprite ReadSprite(std::span<const uint8_t> b, size_t o) {
    MenuSprite s;
    s.x = int16_t(U16(b, o));
    s.y = int16_t(U16(b, o + 2));
    s.u = b[o + 4];
    s.v = b[o + 5];
    s.w = b[o + 6];
    s.h = b[o + 7];
    s.tpage = U16(b, o + 8);
    s.clut = U16(b, o + 10);
    return s;
}

MenuItem ReadItem(std::span<const uint8_t> b, size_t o, int group) {
    if (o + MenuItem::kSize > b.size()) throw std::runtime_error("GM page: item beyond the end");
    MenuItem it;
    it.x0 = int16_t(U16(b, o));
    it.y0 = int16_t(U16(b, o + 2));
    it.x1 = int16_t(U16(b, o + 4));
    it.y1 = int16_t(U16(b, o + 6));
    it.flags = U32(b, o + 8);
    std::memcpy(it.data.data(), b.data() + o + 0x0C, it.data.size());
    it.group = group;
    return it;
}

std::string Hex(uint32_t v, int digits = 2) {
    char buf[16];
    std::snprintf(buf, sizeof buf, "0x%0*X", digits, v);
    return buf;
}

} // namespace

uint32_t MenuItem::Word(size_t itemOffset) const {
    if (itemOffset < 0x0C || itemOffset + 4 > kSize) throw std::out_of_range("MenuItem::Word");
    const uint8_t* p = data.data() + (itemOffset - 0x0C);
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}

std::string MenuItem::Name() const {
    size_t n = 0;
    while (n < data.size() && data[n] != 0) n++;
    return std::string(reinterpret_cast<const char*>(data.data()), n);
}

MenuSprite MenuItem::AltSprite() const {
    return ReadSprite(std::span<const uint8_t>(data.data(), data.size()), 0x10 - 0x0C);
}

const MenuItem* MenuPage::DefaultItem() const {
    for (const MenuItem& it : items)
        if (it.Has(menu_item_flag::kDefault)) return &it;
    return nullptr;
}

const MenuItem* MenuPage::CarWashSign() const {
    if (id != 0) return nullptr;
    for (const MenuItem& it : items)
        if (it.Type() == 0xAD && !cityMap && it.x0 == 73 && it.y0 == 66 && it.x1 == 100 && it.y1 == 105) return &it;
    return nullptr;
}

MenuPage ParseMenuPage(std::span<const uint8_t> b, uint32_t id) {
    if (b.size() < 8 || std::memcmp(b.data(), "GM\x03\0", 4) != 0) throw std::runtime_error("GM page: bad magic");
    MenuPage p;
    p.id = id;
    const uint32_t groups = U32(b, 4);
    if (groups > 64) throw std::runtime_error("GM page: implausible group count");
    size_t o = 8;
    for (uint32_t g = 0; g < groups; g++) {
        MenuGroup group;
        const uint16_t sprites = U16(b, o), items = U16(b, o + 2);
        o += 4;
        for (uint16_t s = 0; s < sprites; s++, o += 12) group.sprites.push_back(ReadSprite(b, o));
        for (uint16_t i = 0; i < items; i++, o += MenuItem::kSize) p.items.push_back(ReadItem(b, o, int(g)));
        group.itemCount = items;
        p.groups.push_back(std::move(group));
    }
    const uint32_t count = U32(b, o);
    o += 4;
    if (count > 64) throw std::runtime_error("GM page: implausible item count");
    for (uint32_t i = 0; i < count; i++, o += MenuItem::kSize) p.items.push_back(ReadItem(b, o, -1));
    if (p.items.size() > 64) p.items.resize(64); // 0x8002150C copies at most 64 records
    p.flags = U32(b, o);
    p.back = U32(b, o + 4);
    p.picture = U32(b, o + 8);
    o += 12;
    MenuPagePicture& pic = p.own;
    pic.magic = U32(b, o);
    const uint32_t k = U32(b, o + 4);
    o += 8;
    if (k > 0x9FF) throw std::runtime_error("GM page: too many picture tiles"); // the copy at 0x80048430 holds 0x2800 bytes
    for (uint32_t i = 0; i < k; i++, o += 4) pic.tiles.push_back(U32(b, o));
    for (size_t i = 0; i < pic.clut.size(); i++) pic.clut[i] = U16(b, o + 2 * i);
    o += pic.clut.size() * 2;
    pic.textureTiles = U32(b, o);
    o += 4;
    // 0x80021284 uploads ceil(n / 32) * 8 rows; the files may or may not append the unused strip after them (the
    // original discs store it when n is a multiple of 32, the A-Spec pages trim it and keep one when n is not).
    const size_t rows = size_t((pic.textureTiles + 31) / 32) * 8;
    const size_t stored = b.size() - o;
    if (stored < rows * 256 || stored > (rows + 8) * 256) throw std::runtime_error("GM page: picture size does not match the page size");
    pic.pixels.assign(b.begin() + ptrdiff_t(o), b.begin() + ptrdiff_t(o + rows * 256));
    return p;
}

std::string MenuItemTypeName(uint16_t t) {
    if (t >= 0x14 && t <= 0x46) return "buy part kind " + Hex(t - 0x14u);
    struct Licence { uint16_t first; int licence; };
    for (const Licence l : {Licence{0x53, 3}, Licence{0x5E, 5}, Licence{0x69, 4}, Licence{0x74, 2}, Licence{0x7F, 1}, Licence{0x8A, 0}})
        if (t >= l.first && t < l.first + 10) return "licence " + std::to_string(l.licence) + " test " + std::to_string(t - l.first + 1) + " medal";
    switch (t) {
    case 0x00: return "button";
    case 0x01: return "tab button";
    case 0x02: return "yes (run transaction)";
    case 0x03: return "no (cancel transaction)";
    case 0x04: return "check transaction";
    case 0x05: return "car page (solodata)";
    case 0x06: return "new car (dealer) + price";
    case 0x07: return "setting value";
    case 0x09: return "garage car list popup";
    case 0x0A: return "3D car viewport";
    case 0x0B: return "exit GT mode";
    case 0x0D: return "car wash";
    case 0x10: return "cancel + back";
    case 0x11: return "car name logo";
    case 0x12: return "back";
    case 0x13: return "message 0x2E";
    case 0x47: return "current car name";
    case 0x48: return "power before (hp)";
    case 0x49: return "power after (hp)";
    case 0x4A: return "power (hp)";
    case 0x4C: return "weight (lb)";
    case 0x4D: return "money";
    case 0x4E: return "transaction price";
    case 0x4F: return "days";
    case 0x50: return "used-car list popup";
    case 0x94: return "paint chips";
    case 0x95: return "paint +1";
    case 0x96: return "paint -1";
    case 0x97: return "drive-train icon";
    case 0x98: return "shop of the car's maker";
    case 0x9A: return "model year";
    case 0x9B: return "paint name";
    case 0x9C: return "racing modification";
    case 0x9D: return "show car (paint list)";
    case 0xAA: return "sell car";
    case 0xAB: return "select car";
    case 0xAD: return "page with current car";
    case 0xAE: return "page if car qualifies";
    case 0xB2: return "length (mm)";
    case 0xB3: return "width (mm)";
    case 0xB4: return "height (mm)";
    case 0xB5: return "weight (lb)";
    case 0xB6: return "displacement (cc)";
    case 0xB7: return "drive train";
    case 0xB8: return "engine text";
    case 0xB9: return "max power (hp / rpm)";
    case 0xBA: return "max torque";
    case 0xBB: return "no-op";
    case 0xBC: return "status percentage";
    case 0xBD: return "status pair";
    case 0xBE: return "status count A";
    case 0xBF: return "status count B";
    case 0xC0: return "status ratio A";
    case 0xC1: return "status ratio B";
    case 0xC2: return "status count C";
    case 0xC3: return "status pair B";
    case 0xC4: return "status best car A";
    case 0xC5: return "status most powerful car";
    case 0xC6: return "status best car B";
    case 0xC8: return "licence count 4";
    case 0xC9: return "licence count 3";
    case 0xCA: return "licence count 2";
    case 0xCB: return "licence count 1";
    case 0xCC: return "licence level icon";
    case 0xCD: return "licence list";
    case 0xCF: return "event bonus";
    case 0xD0: return "value / 4";
    default: return "";
    }
}

std::string MenuItemTypeHandler(uint16_t t) {
    if (t >= 0x14 && t <= 0x46) return "action default: 0x8001DB24 (transaction 3) + check 0x8001DFEC; load: 0x8001DB90";
    switch (t) {
    case 0x02: return "action case 2: 0x8001DDAC";
    case 0x03: return "action case 3: 0x8001DD3C";
    case 0x04: return "action case 4: 0x8001DFEC";
    case 0x05: return "action case 5: 0x8001D698 -> 0x80020F54";
    case 0x06: return "action case 6: 0x8001DAA8 (transaction 1); draw 0x800177D4";
    case 0x07: return "draw 0x8001A4AC";
    case 0x09: return "action 0x80014380 (popup 1); load 0x800204EC; draw 0x8002068C";
    case 0x0A: return "draw 0x8001A8A4";
    case 0x0B: return "action case 0xB (0x801EF5F5 = 0)";
    case 0x0D: return "action case 0xD: 0x80018274, money -= 50";
    case 0x10: return "action case 0x10: 0x8001DCD0";
    case 0x11: return "draw 0x8001A654";
    case 0x12: return "action case 0x12";
    case 0x13: return "action case 0x13";
    case 0x47: return "draw 0x8001B818";
    case 0x4D: return "draw 0x8001FCDC";
    case 0x4F: return "draw 0x80020110";
    case 0x50: return "action 0x80014380 (popup 2); load 0x80020A0C; draw 0x80020B70";
    case 0x94: return "draw 0x8001A708";
    case 0x95: case 0x96: return "action case 0x95/0x96: 0x8001A530";
    case 0x98: return "action: slot +0x81 == page maker, else message 0x1D";
    case 0x9B: return "draw 0x800183B8";
    case 0x9C: return "action: 0x8005E874(kind 0x22), 0x800174AC";
    case 0x9D: return "action case 0x9D: 0x80017530; draw fill if 0x800174D0 < 2";
    case 0xAA: return "action case 0xAA: 0x8001DA38 (transaction 6)";
    case 0xAB: return "action case 0xAB: 0x8001DA98 (transaction 7)";
    case 0xAD: return "action: show car 0x80014348";
    case 0xAE: return "action: 0x80018210";
    case 0xB7: return "draw table 0x80051260";
    case 0xB8: return "draw 0x8001B2B8 / 0x8001B338";
    case 0xBA: return "draw 0x8001B378";
    case 0xBC: return "draw 0x80019D38";
    case 0xBD: return "draw 0x80019DF8";
    case 0xBE: return "draw 0x80019C60";
    case 0xBF: return "draw 0x80019C70";
    case 0xC0: return "draw 0x80019C80";
    case 0xC1: return "draw 0x80019CF4";
    case 0xC2: return "draw 0x80019E1C";
    case 0xC3: return "draw 0x80019E2C";
    case 0xC5: return "draw 0x80019E98";
    case 0xC8: case 0xC9: case 0xCA: case 0xCB: return "draw 0x80019EF8";
    case 0xCC: return "draw 0x800191C4, sprites 0x800509B4";
    case 0xCD: return "draw 0x80017318";
    case 0xCF: return "draw 0x80019718";
    default: return "";
    }
}

bool MenuItemSelectable(const MenuItem& it) {
    using namespace menu_item_flag;
    const uint16_t t = it.Type();
    if (t == 0 && it.Has(kLicenceGated) && it.Byte4A() > 1) return false; // 0x8001B680 (licence held: career state)
    if (it.Has(kAction)) return true;                                      // 0x8001D754 skips 0x8001B6F0 for these
    if (it.Has(kEvent)) return !it.Has(kEventResult | kEventTrophy | kEventPrize | kEventPower | kEventLicence);
    if (t == 0) return true;
    if (t >= 0x14 && t <= 0x46) return true;
    switch (t) {
    case 0x01: case 0x02: case 0x03: case 0x04: case 0x05: case 0x06: case 0x08: case 0x09: case 0x0B: case 0x0C:
    case 0x0D: case 0x10: case 0x12: case 0x13: case 0x50: case 0x95: case 0x96: case 0x9D: case 0xAA: case 0xAB:
    case 0xBB:
        return true;
    default: return false;
    }
}

const MenuItem* MenuNearestItem(const MenuPage& page, int x, int y, int direction, const MenuItem* current,
                                bool (*selectable)(const MenuItem&)) {
    static constexpr int16_t kDir[10][2] = {{0, 0}, {0, 0}, {0, -4096}, {0, 4096}, {-4096, 0}, {4096, 0},
                                            {2896, -2896}, {-2896, -2896}, {2896, 2896}, {-2896, 2896}}; // 0x80051274
    if (direction < 2 || direction > 9) return nullptr;
    if (!selectable) selectable = MenuItemSelectable;
    const MenuItem* best = nullptr;
    uint32_t bestScore = 0;
    for (const MenuItem& it : page.items) {
        if (&it == current || !selectable(it)) continue;
        const int32_t dx = it.CenterX() - x, dy = it.CenterY() - y;
        const uint32_t sq = uint32_t(dx * dx + dy * dy);
        uint32_t d = 0; // 0x80081288: integer square root
        while (uint64_t(d + 1) * (d + 1) <= sq) d++;
        if (d == 0) continue;
        const int32_t dot = ((kDir[direction][0] * ((dx * 0x1000) / int32_t(d))) >> 12) + ((kDir[direction][1] * ((dy * 0x1000) / int32_t(d))) >> 12);
        if (dot < 0) continue;
        const int64_t prod = int64_t(0x1000000 / int32_t(d)) * int64_t((dot * dot) >> 12);
        const uint32_t score = uint32_t(uint64_t(prod) >> 12); // lo >> 12 | hi << 20
        if (int32_t(bestScore) < int32_t(score)) {
            bestScore = score;
            best = &it;
        }
    }
    return best;
}

MenuPages MenuPages::Load(const GtfsVolume& vol, const std::string& language) {
    const std::string dir = "gtmenu/" + language + "/";
    const GtfsEntry* dat = vol.Find(dir + "gtmenudat.dat");
    if (!dat) throw std::runtime_error("no " + dir + "gtmenudat.dat");
    const auto* catalogue = vol.Find("carparam/gt4_expansion.json");
    MenuPages m = From(vol.ReadStored(*dat), vol.Read(dir + "gtmenudat.idx"), vol.Read(dir + "solodata.dat"), catalogue ? vol.Read(*catalogue) : std::vector<uint8_t>{});
    m.book_ = baked_page::Book::Load(vol);
    return m;
}

MenuPages MenuPages::From(std::vector<uint8_t> dat, std::vector<uint8_t> index, std::vector<uint8_t> solo, std::span<const uint8_t> catalogue) {
    MenuPages m;
    m.index_ = ParseMenuPackIndex(index, dat.size());
    m.dat_ = std::move(dat);
    m.solo_ = ParseSoloData(solo);
    if (!catalogue.empty()) m.LoadExpansion(catalogue);
    m.LoadTuningShop();
    return m;
}

// The Tuning Shop looks like the tune-up shop of a make: BMW's pages of the disc under our own name, for every car. The parts
// behind them are ours (MenuActions::OpenParts).
void MenuPages::LoadTuningShop() {
    constexpr uint32_t kLineup = 0x721, kExit = 0x6EE;
    constexpr uint32_t kDepartments[] = {0x70C, 0x6ED, 0x707, 0x6FF, 0x724, 0x718, 0x720, 0x714}; // muffler .. others
    std::vector<MenuPage> made;
    const auto retarget = [](MenuItem& it, uint32_t to) { std::memcpy(it.data.data(), &to, sizeof to); };
    try {
        for (uint32_t id : {kLineup, kDepartments[0], kDepartments[1], kDepartments[2], kDepartments[3], kDepartments[4], kDepartments[5], kDepartments[6], kDepartments[7]}) {
            MenuPage p = ParseMenuPage(Bytes(id), id);
            size_t departments = 0, parts = 0;
            for (auto& it : p.items) {
                if (it.Type() == 0x9C) it.flags &= ~menu_item_flag::kTypeMask; // the racing bodies: without the make's own check
                if (it.Type() != 0) continue;
                const uint32_t to = it.Target();
                if (to == kLineup) retarget(it, kTuningPage);
                else if (to == kExit) retarget(it, 0);
                else if (const auto* d = std::find(std::begin(kDepartments), std::end(kDepartments), to); d != std::end(kDepartments)) retarget(it, kTuningDepartment + uint32_t(d - kDepartments)), departments++;
                else if (to < Count() && PartKindOfPage(ParseMenuPage(Bytes(to), to)) >= 0) parts++;
            }
            const bool hub = made.empty();
            if (hub ? departments != std::size(kDepartments) : !parts) return; // another disc: the plain page stays
            // The make's name goes, ours is drawn in its place.
            std::erase_if(p.own.tiles, [&](uint32_t w) {
                const int x = int(w & (w & 0x80 ? 0x3F : 0xFF)) << 4, y = int(w >> 8 & 0xFF) << 3;
                return y >= 96 && y < 160 && x >= 160 && x < 368;
            });
            p.id = hub ? kTuningPage : kTuningDepartment + uint32_t(made.size() - 1);
            p.back = hub ? 0 : kTuningPage;
            p.tuneSign = hub ? 1 : 2;
            if (hub) {
                for (const auto& [s, to] : {std::pair{&shop_sign::kService, kServicePage}, std::pair{&shop_sign::kGauges, kGaugesPage}}) {
                    MenuItem button;
                    button.x0 = int16_t(s->x), button.y0 = int16_t(s->y), button.x1 = int16_t(s->x + s->w), button.y1 = int16_t(s->y + s->h);
                    button.flags = menu_item_flag::kAction;
                    retarget(button, to);
                    p.items.push_back(std::move(button));
                }
            } else if (p.id == kTuningEngine) { // our smaller lines in place of the disc's, with two more; they are picked by their dots
                constexpr uint32_t kComputer = 0x706; // stands with the electronics
                if (!std::erase_if(p.items, [](const MenuItem& it) { return !it.Type() && it.Target() == kComputer; })) return; // another disc
                std::erase_if(p.own.tiles, [](uint32_t w) {
                    const int y = int(w >> 8 & 0xFF) << 3;
                    return y >= 240 && y < 376;
                });
                for (const auto& [s, page] : shop_sign::kEngineLines) {
                    auto line = std::find_if(p.items.begin(), p.items.end(), [&](const MenuItem& it) { return page > 1 && !it.Type() && it.Target() == page; });
                    if (page > 1 && line == p.items.end()) return; // another disc
                    if (page <= 1) {
                        MenuItem ours;
                        ours.flags = menu_item_flag::kAction;
                        retarget(ours, page ? kIgnitionPage : kFuelPage);
                        line = p.items.insert(p.items.end(), std::move(ours));
                    }
                    line->x0 = int16_t(s.x - 1), line->y0 = int16_t(s.y - 2), line->x1 = int16_t(s.x + 15), line->y1 = int16_t(s.y + 21);
                }
            }
            if (id == kDepartments[7]) { // others: "for professionals", the driving aids, stands with the electronics
                constexpr uint32_t kProfessionals = 0x710;
                const auto line = std::find_if(p.items.begin(), p.items.end(), [](const MenuItem& it) { return !it.Type() && it.Target() == kProfessionals; });
                if (line == p.items.end()) return; // another disc
                std::erase_if(p.own.tiles, [&](uint32_t w) {
                    const int y = int(w >> 8 & 0xFF) << 3;
                    return y + 8 > line->y0 && y < line->y1;
                });
                p.items.erase(line);
            }
            made.push_back(std::move(p));
        }
    } catch (const std::exception&) { return; }
    for (auto& p : made) expansionPages_[p.id] = std::move(p);
}

uint32_t MenuPages::Resolve(uint32_t id) const {
    if (expansionPages_.contains(id)) return id;
    if (id & 0x80000000u) {
        const uint32_t i = id & 0x7FFFFFFFu;
        if (i >= solo_.pages.size()) throw std::out_of_range("message page " + Hex(id, 8) + " not in solodata");
        return solo_.pages[i];
    }
    if (id >= Count()) throw std::out_of_range("page " + std::to_string(id) + " beyond gtmenudat");
    return id;
}

std::vector<uint8_t> MenuPages::Bytes(uint32_t id) const { return MenuPackEntry(dat_, index_, Resolve(id), true); }

// Moves the items of the US map to our picture's signs. Another disc's map has other items and stays as it is.
// `districts`: the second districts stand on it too.
static void PlaceOnCityMap(MenuPage& page, const std::vector<MenuPages::District>& districts) {
    std::vector<MenuItem> items = page.items;
    if (const MenuItem* wash = page.CarWashSign()) items.erase(items.begin() + (wash - page.items.data())); // no car wash in the game: a race's dirt is gone after it
    const std::span<const city_map::Place> places = districts.empty() ? std::span<const city_map::Place>(city_map::kPlaces) : city_map::kDistrictPlaces;
    const auto disc = std::count_if(places.begin(), places.end(), [](const auto& p) { return !p.ours; });
    if (city_map::Old(false) || items.size() != size_t(disc) || !page.CarWashSign()) return;
    for (const auto& p : places) {
        if (p.ours) {
            if (p.target == MenuPages::kTwoPlayersPage && !city_map::TwoPlayers()) continue;
            if (p.target >= MenuPages::kDistrictPage && p.target < MenuPages::kDealerPage && p.target - MenuPages::kDistrictPage >= districts.size()) return;
            MenuItem sign;
            sign.flags = menu_item_flag::kAction | p.type;
            std::memcpy(sign.data.data(), &p.target, sizeof p.target);
            sign.x0 = p.x0, sign.y0 = p.y0, sign.x1 = p.x1, sign.y1 = p.y1;
            items.push_back(std::move(sign));
            continue;
        }
        const auto it = std::find_if(items.begin(), items.end(), [&](const MenuItem& i) { return i.Type() == p.type && (p.type == 0x0B || i.Target() == p.target); });
        if (it == items.end()) return;
        it->x0 = p.x0, it->y0 = p.y0, it->x1 = p.x1, it->y1 = p.y1;
    }
    page.items = std::move(items);
    page.cityMap = districts.empty() ? 1 : 2;
}

// The same for a city and its second district: every dealer, the ways out and the bar's texts, or nothing.
static void PlaceOnTownMap(MenuPage& page) {
    const auto at = std::find(std::begin(town_map::kPages), std::end(town_map::kPages), page.id);
    if (at == std::end(town_map::kPages) || city_map::Old(true)) return;
    std::vector<MenuItem> items = page.items;
    size_t signs = 0, placed = 0;
    for (MenuItem& it : items) {
        if (it.Type() != 0) { it.y0 += town_map::kBarDrop, it.y1 += town_map::kBarDrop; continue; }
        signs++;
        for (const auto& p : town_map::kPlaces)
            if (p.page == page.id && p.target == it.Target()) it.x0 = p.x0, it.y0 = p.y0, it.x1 = p.x1, it.y1 = p.y1, placed++;
    }
    const auto known = std::count_if(std::begin(town_map::kPlaces), std::end(town_map::kPlaces), [&](const auto& p) { return p.page == page.id; });
    if (signs != placed || placed != size_t(known)) return;
    page.items = std::move(items);
    page.townMap = 3 + int(at - std::begin(town_map::kPages));
}

// The same for the Tuning Shop and its departments.
static void PlaceOnTuningPage(MenuPage& page) {
    static const bool old = [] { const char* v = std::getenv("GT2_OLD_TUNING"); return v && std::string(v) == "1"; }();
    if (!page.tuneSign || old) return;
    std::vector<MenuItem> items = page.items;
    std::set<const tuning_page::Place*> placed;
    for (MenuItem& it : items) {
        if (it.Type() > 1) { it.y0 += tuning_page::kBarDrop, it.y1 += tuning_page::kBarDrop; continue; }
        const auto* p = std::find_if(std::begin(tuning_page::kPlaces), std::end(tuning_page::kPlaces), [&](const auto& q) { return q.page == page.id && q.target == it.Target() && q.exit == (it.y0 > 400); });
        if (p == std::end(tuning_page::kPlaces) || !placed.insert(p).second) return; // another disc: the plain page stays
        it.x0 = p->x0, it.y0 = p->y0, it.x1 = p->x1, it.y1 = p->y1;
    }
    for (const auto& p : tuning_page::kPlaces) // the signs that only our picture has
        if (p.page == page.id && MenuPages::ExtraPage(p.target) && placed.insert(&p).second) {
            MenuItem sign;
            sign.flags = menu_item_flag::kAction;
            std::memcpy(sign.data.data(), &p.target, sizeof p.target);
            sign.x0 = p.x0, sign.y0 = p.y0, sign.x1 = p.x1, sign.y1 = p.y1;
            items.push_back(std::move(sign));
        }
    if (placed.size() != size_t(std::count_if(std::begin(tuning_page::kPlaces), std::end(tuning_page::kPlaces), [&](const auto& p) { return p.page == page.id; }))) return;
    page.items = std::move(items);
    page.tunePicture = tuning_page::kFirstPicture + (page.id == MenuPages::kTuningPage ? 0 : 1 + int(page.id - MenuPages::kTuningDepartment));
}

// The same for a page of the licence centre: the buttons by their targets, the tests by their names, or nothing.
static void PlaceOnLicencePage(MenuPage& page) {
    namespace lp = licence_page;
    const auto at = std::find(std::begin(lp::kPages), std::end(lp::kPages), page.id);
    if (at == std::end(lp::kPages) || lp::Old()) return;
    std::vector<MenuItem> items = page.items;
    std::ptrdiff_t placed = 0;
    for (MenuItem& it : items) {
        const uint16_t type = it.Type();
        if (type >= 0x53 && type <= 0x93) continue; // the medals: the picture has their places
        const bool test = it.Has(menu_item_flag::kEvent);
        if (!test && type > 1) { it.y0 += lp::kBarDrop, it.y1 += lp::kBarDrop; continue; }
        const std::string name = test ? it.Name() : std::string();
        // The map's button and the first page's way out both lead to page 0: one stands at the top, the other in the bar.
        const auto p = std::find_if(std::begin(lp::kPlaces), std::end(lp::kPlaces), [&](const lp::Place& q) {
            return q.page == page.id && (test ? q.test && name == q.test : !q.test && q.target == it.Target() && (q.y0 > 400) == (it.y0 > 400));
        });
        if (p == std::end(lp::kPlaces)) return;
        it.x0 = p->x0, it.y0 = p->y0, it.x1 = p->x1, it.y1 = p->y1, placed++;
    }
    if (placed != std::count_if(std::begin(lp::kPlaces), std::end(lp::kPlaces), [&](const lp::Place& q) { return q.page == page.id; })) return;
    page.items = std::move(items);
    page.licencePage = lp::kFirstPicture + int(at - std::begin(lp::kPages));
}

// The same for My Home, its garage and the game's status, or nothing. My Home shows the cars and how much is complete as well.
static void PlaceOnHomePage(MenuPage& page) {
    namespace hp = home_page;
    const auto at = std::find(std::begin(hp::kPages), std::end(hp::kPages), page.id);
    if (at == std::end(hp::kPages) || hp::Old()) return;
    std::vector<MenuItem> items = page.items;
    if (page.id == hp::kHome) {
        for (const uint32_t target : {MenuPages::kUnitsPage, MenuPages::kAchievementsPage}) {
            MenuItem sign;
            sign.flags = menu_item_flag::kAction, sign.y0 = 213, sign.y1 = 407; // among the signs
            std::memcpy(sign.data.data(), &target, sizeof target);
            items.push_back(std::move(sign));
        }
        for (const uint16_t type : {hp::kCars, hp::kComplete}) {
            MenuItem number;
            number.flags = type;
            items.push_back(std::move(number));
        }
    }
    std::set<const hp::Place*> placed;
    for (MenuItem& it : items) {
        const uint16_t type = it.Type();
        if (type == 0x47 || type == 0x4D || type == 0x4F) { it.y0 += hp::kBarDrop, it.y1 += hp::kBarDrop; continue; }
        const auto p = std::find_if(std::begin(hp::kPlaces), std::end(hp::kPlaces), [&](const hp::Place& q) {
            return q.page == page.id && q.type == type && (type > 1 || (q.target == it.Target() && q.row == (it.y0 > 400 ? 2 : it.y0 > 100 ? 1 : 0)));
        });
        if (p == std::end(hp::kPlaces) || !placed.insert(p).second) return; // another disc: the plain page stays
        it.x0 = p->x0, it.y0 = p->y0, it.x1 = p->x1, it.y1 = p->y1;
    }
    if (placed.size() != size_t(std::count_if(std::begin(hp::kPlaces), std::end(hp::kPlaces), [&](const hp::Place& q) { return q.page == page.id; }))) return;
    page.items = std::move(items);
    page.homePage = hp::kFirstPicture + int(at - std::begin(hp::kPages));
}

MenuPage MenuPages::Page(uint32_t id) const {
    if (const auto found = expansionPages_.find(id); found != expansionPages_.end()) {
        auto ours = found->second;
        PlaceOnTownMap(ours), PlaceOnTuningPage(ours);
        return ours;
    }
    if (race_page::Own(id)) {
        MenuPage ours = RacePage(id);
        PlaceRaces(ours);
        return ours;
    }
    auto page = ParseMenuPage(Bytes(id), Resolve(id));
    const bool dealer=std::any_of(page.items.begin(),page.items.end(),[](const auto& it){return it.Type()==6;});
    if ((id == 0 || dealer) && !expansionPages_.empty()) {
        const auto add = [&](uint32_t target, int x0, int y0, int x1, int y1, const char* label) {
            MenuItem shop;
            shop.x0 = int16_t(x0), shop.y0 = int16_t(y0), shop.x1 = int16_t(x1), shop.y1 = int16_t(y1);
            shop.flags = menu_item_flag::kAction;
            std::memcpy(shop.data.data(), &target, sizeof target);
            shop.nativeLabel = label;
            page.items.push_back(std::move(shop));
        };
        if (dealer) {
            if (districts_.empty() && !showroomCars_.empty()) add(kShowroomPage, 330, 18, 495, 38, kShowroomName);
        } else { // the map: signs
            const auto sign = [&](uint32_t target, const shop_sign::Sign& s) { add(target, s.x, s.y, s.x + s.w, s.y + s.h, ""); };
            if (districts_.empty() && !showroomOwn_.empty()) sign(kShowroomPage, shop_sign::kGt4), page.gt4Sign = true; // else the garage has them
            sign(kGaragePage, shop_sign::kOwn);
            sign(kTuningPage, shop_sign::kTune);
            sign(kCircuitsPage, shop_sign::kTrack);
            sign(kAdvertsPage, shop_sign::kUsed);
            page.shopSigns = true;
            if (!page.gt4Sign) PlaceOnCityMap(page, districts_);
        }
    }
    for (size_t i = 0; i < districts_.size(); i++)
        if (districts_[i].city == id) {
            const auto& s = shop_sign::kMore;
            const uint32_t target = kDistrictPage + uint32_t(i);
            MenuItem more;
            more.x0 = int16_t(s.x), more.y0 = int16_t(s.y), more.x1 = int16_t(s.x + s.w), more.y1 = int16_t(s.y + s.h);
            more.flags = menu_item_flag::kAction;
            std::memcpy(more.data.data(), &target, sizeof target);
            page.items.push_back(std::move(more));
            page.moreSign = true;
        }
    if (id == kGarageCarPage) { // ours: its settings, over Sell and Get In
        const uint32_t target = kSetupPage;
        MenuItem setup;
        setup.x0 = setup_sign::kX, setup.y0 = setup_sign::kY, setup.x1 = setup_sign::kX + setup_sign::kW, setup.y1 = setup_sign::kY + setup_sign::kH;
        setup.flags = menu_item_flag::kAction;
        std::memcpy(setup.data.data(), &target, sizeof target);
        page.items.push_back(std::move(setup));
        page.setupSign = true;
    }
    if (page.moreSign) PlaceOnTownMap(page);
    if (LacksUsedCars(page)) AddUsedSign(page);
    PlaceOnLicencePage(page);
    PlaceOnHomePage(page);
    PlaceRaces(page);
    if (book_ && !page.raceBoard && !page.licencePage && !page.homePage && book_->Place(page)) page.baked = book_;
    if (id == kGarageCarPage && page.baked) { // the board next to its data, nailed onto the picture (baked_pages.cpp)
        const uint32_t target = kBackyardPage;
        MenuItem yard;
        yard.x0 = baked_page::kBoardX, yard.y0 = baked_page::kBoardY, yard.x1 = baked_page::kBoardX + baked_page::kBoardW, yard.y1 = baked_page::kBoardY + baked_page::kBoardH;
        yard.flags = menu_item_flag::kAction;
        std::memcpy(yard.data.data(), &target, sizeof target);
        page.items.push_back(std::move(yard));
        const uint32_t reader = kScannerPage;
        MenuItem scan;
        scan.x0 = baked_page::kScanX, scan.y0 = baked_page::kScanY, scan.x1 = baked_page::kScanX + baked_page::kScanW, scan.y1 = baked_page::kScanY + baked_page::kScanH;
        scan.flags = menu_item_flag::kAction;
        std::memcpy(scan.data.data(), &reader, sizeof reader);
        page.items.push_back(std::move(scan));
    }
    return page;
}

MenuPage MenuPages::DiscPage(uint32_t id) const { return ParseMenuPage(Bytes(id), Resolve(id)); }

MenuPage MenuPages::RacePage(uint32_t id) const {
    if (race_page::Own(id)) return race_page::OwnPage(id, [&](uint32_t of) { return DiscPage(of); });
    MenuPage page = DiscPage(id);
    race_page::AddOwn(page);
    return page;
}

void MenuPages::PlaceRaces(MenuPage& page) const {
    const auto* known = race_page::Find(page.id);
    if (!known) return;
    std::optional<MenuPage> more;
    if (known->more) more = DiscPage(known->more);
    MenuPage ours = page;
    race_page::AddOwn(ours);
    if (!race_page::Place(ours, more ? &*more : nullptr)) return; // another disc: as it is
    page = std::move(ours);
    auto board = std::make_shared<race_page::Layout>(*page.raceBoard);
    for (auto& tile : board->tiles) tile.events = race_page::EventsBehind(tile.target, [&](uint32_t id) { return RacePage(id); });
    page.raceBoard = std::move(board);
}

// A dealer's front page (it alone leads to the make's parts, 0x98) without a sign that leads to a used-car list (0x50).
bool MenuPages::LacksUsedCars(const MenuPage& front) const {
    if (!discDealers_.contains(front.Maker())) return false;
    if (std::none_of(front.items.begin(), front.items.end(), [](const auto& it) { return it.Type() == 0x98; })) return false;
    for (const MenuItem& it : front.items) {
        if (it.Type() != 0 || it.Target() >= Count()) continue;
        const MenuPage to = ParseMenuPage(Bytes(it.Target()), it.Target());
        if (std::any_of(to.items.begin(), to.items.end(), [](const auto& i) { return i.Type() == 0x50; })) return false;
    }
    return true;
}

void MenuPages::AddUsedSign(MenuPage& front) const {
    if (kUsedSignPage >= Count()) return;
    auto model = std::make_shared<const MenuPage>(ParseMenuPage(Bytes(kUsedSignPage), kUsedSignPage));
    const MenuItem* used = nullptr;
    for (const MenuItem& it : model->items) {
        if (it.Type() != 0 || it.Target() >= Count()) continue;
        const MenuPage to = ParseMenuPage(Bytes(it.Target()), it.Target());
        if (std::any_of(to.items.begin(), to.items.end(), [](const auto& i) { return i.Type() == 0x50; })) used = &it;
    }
    if (used) LayOutUsedSign(front, std::move(model), *used, kUsedLotPage + front.Maker());
}

int PartKindOfPage(const MenuPage& page) {
    int kind = -1;
    for (const MenuItem& it : page.items) {
        if (it.Type() < 0x14 || it.Type() > 0x46) continue;
        if (kind >= 0 && kind != it.Type() - 0x14) return -1; // a list of parts
        kind = it.Type() - 0x14;
    }
    return kind;
}

const MenuPages::PartText* MenuPages::PartTextOf(uint32_t car, int kind) const {
    const auto found = partTexts_.find({car, kind});
    const PartText* own = found == partTexts_.end() ? nullptr : &found->second;
    // No ECU on this engine, whatever the tables call the part: a name for what it is there. The adverts, the shop, the history and CHANGE PARTS ask here.
    if (kind == 6 && dyno::Carburettor(car) && (!own || own->name.find("ECU") != std::string::npos)) {
        static const PartText advance{"Recurved Distributor", "No ECU here. New weights and springs: the advance comes in sooner.", "ignition-box"};
        return &advance;
    }
    if (kind == 6 && dyno::Diesel(car) && !dyno::FuelComputer(car)) {
        static const PartText bench{"Pump Bench Calibration", "No ECU on this engine. The injection pump is set up on a test bench: more power. Its screws stay yours to turn on the dyno.", "fuel-injectors"};
        return &bench;
    }
    return own;
}

void MenuPages::LoadShowroom(std::span<const uint8_t> catalogue) {
    const auto doc = json::Parse(std::string_view(reinterpret_cast<const char*>(catalogue.data()), catalogue.size()));
    showroomTitle_ = doc.StringOr("title", "GT4 Showroom"), showroomOwn_ = doc.StringOr("ownBrand", "");
    showroomCars_.clear();
    const auto& cars = doc.Require("cars");
    for (size_t i = 0; i < cars.Size(); i++) {
        const auto& c = cars.At(i);
        ShowroomCar s;
        if (WithdrawnCar(PackCarId(c.Require("id").AsString()))) continue;
        s.id = PackCarId(c.Require("id").AsString()), s.name = c.Require("name").AsString(), s.make = c.Require("makerName").AsString(), s.maker = int(c.IntAt("maker"));
        if (const std::string twin = c.StringOr("twin", ""); !twin.empty() && !WithdrawnCar(PackCarId(twin))) s.twin = PackCarId(twin);
        s.year = int(c.IntAt("year")), s.mass = int(c.IntAt("mass")), s.drive = int(c.IntAt("drive")), s.price = prices::Fresh(s.id, int(c.IntAt("price")));
        if (s.drive < 0 || s.drive > 4) throw std::runtime_error("invalid showroom drivetrain");
        const auto& gears = c.Require("gears"); // zero ratios: a racing gearbox, set by its top speed
        for (size_t g = 0; g < gears.Size(); g++) s.gears += gears.At(g).AsInt() > 0;
        showroomCars_.push_back(std::move(s));
    }
}

void MenuPages::LoadDistricts(std::span<const uint8_t> catalogue) {
    const auto doc = json::Parse(std::string_view(reinterpret_cast<const char*>(catalogue.data()), catalogue.size()));
    const auto read = [](const json::Value& v) {
        Dealer d;
        d.name = v.Require("name").AsString(), d.several = v.IntOr("several", 0) != 0;
        const auto& makers = v.Require("makers");
        for (size_t i = 0; i < makers.Size(); i++) d.makers.push_back(int(makers.At(i).AsInt()));
        if (const auto* cars = v.Get("cars"))
            for (size_t i = 0; i < cars->Size(); i++) d.cars.push_back(PackCarId(cars->At(i).AsString()));
        return d;
    };
    if (const auto* dealers = doc.Get("dealers"))
        for (size_t i = 0; i < dealers->Size(); i++) {
            const int maker = int(dealers->At(i).IntAt("maker"));
            (discDealers_[maker] = read(dealers->At(i))).disc = maker;
        }
    const auto* districts = doc.Get("districts");
    if (!districts) return;
    for (size_t i = 0; i < districts->Size(); i++) {
        const auto& v = districts->At(i);
        District d;
        d.city = uint32_t(v.IntAt("city")), d.name = v.Require("name").AsString(), d.picture = v.Require("picture").AsString();
        const MenuPage city = ParseMenuPage(Bytes(d.city), d.city);
        MenuPage p; // the city's page with other signs: its bar, its music
        p.id = kDistrictPage + uint32_t(i), p.flags = city.flags, p.back = d.city, p.picture = kDistrictPage + uint32_t(i);
        for (const MenuItem& it : city.items) {
            if (it.Type() == 0 && it.y0 < 400) continue; // a dealer
            p.items.push_back(it);
            if (it.Type() == 0) std::memcpy(p.items.back().data.data(), &d.city, sizeof d.city); // the way out
        }
        const auto& signs = v.Require("signs");
        for (size_t k = 0; k < signs.Size(); k++) {
            const auto& s = signs.At(k);
            const auto& box = s.Require("box");
            const uint32_t target = kDealerPage + uint32_t(dealers_.size());
            MenuItem it;
            it.x0 = int16_t(box.At(0).AsInt()), it.y0 = int16_t(box.At(1).AsInt()), it.x1 = int16_t(box.At(2).AsInt()), it.y1 = int16_t(box.At(3).AsInt());
            it.flags = menu_item_flag::kAction | (k == 0 ? menu_item_flag::kDefault : 0);
            std::memcpy(it.data.data(), &target, sizeof target);
            p.items.push_back(std::move(it));
            dealers_.push_back(read(s));
        }
        expansionPages_.emplace(p.id, std::move(p));
        districts_.push_back(std::move(d));
    }
}

// The disc's specials are pages of a car each: the dealer's front page (0x98) sells the first, each leads to the next and all go back to the front.
std::optional<MenuPages::Dealer> MenuPages::SpecialsOf(const MenuPage& page) const {
    const auto maker = discDealers_.find(page.Maker());
    const auto has = [](const MenuPage& p, uint16_t type) { return std::any_of(p.items.begin(), p.items.end(), [&](const MenuItem& it) { return it.Type() == type; }); };
    if (maker == discDealers_.end() || !has(page, 0x0A) || page.back >= Count()) return std::nullopt;
    const MenuPage front = ParseMenuPage(Bytes(page.back), page.back);
    if (!has(front, 0x98)) return std::nullopt;
    Dealer d = maker->second;
    d.special = true;
    std::vector<const MenuPage*> open{&front};
    std::vector<uint32_t> seen;
    std::vector<std::unique_ptr<MenuPage>> pages;
    for (size_t i = 0; i < open.size(); i++)
        for (const MenuItem& it : open[i]->items) {
            if (it.Type() != 6 || it.Target() >= Count() || std::find(seen.begin(), seen.end(), it.Target()) != seen.end()) continue;
            seen.push_back(it.Target()), d.specials.push_back(it.CarId());
            open.push_back(pages.emplace_back(std::make_unique<MenuPage>(ParseMenuPage(Bytes(it.Target()), it.Target()))).get());
        }
    if (std::find(seen.begin(), seen.end(), page.id) == seen.end()) return std::nullopt; // not on the way of the sign
    return d;
}

std::optional<MenuPages::Dealer> MenuPages::DealerOf(uint32_t id) const {
    if (id >= kDealerPage && id - kDealerPage < dealers_.size()) return dealers_[id - kDealerPage];
    if (id >= kUsedLotPage && id < kUsedLotPage + 0x100) {
        const auto at = discDealers_.find(int(id - kUsedLotPage));
        if (at == discDealers_.end()) return std::nullopt;
        Dealer d = at->second;
        d.used = true;
        return d;
    }
    if (discDealers_.empty() || id >= Count()) return std::nullopt;
    // The dealer's front page has the used cars (0x98) and sells its special by itself; a car's own page (0x0A) leads to the
    // next special. The lists have neither and go back to the front page.
    const auto parse = [&](uint32_t page) { return ParseMenuPage(Bytes(page), page); };
    const auto has = [](const MenuPage& p, uint16_t type) { return std::any_of(p.items.begin(), p.items.end(), [&](const MenuItem& it) { return it.Type() == type; }); };
    MenuPage list = parse(id);
    if (auto special = SpecialsOf(list)) return special;
    const auto maker = discDealers_.find(list.Maker());
    if (maker != discDealers_.end() && has(list, 0x50)) return DealerOf(kUsedLotPage + list.Maker()); // the disc's own used-car list
    if (maker == discDealers_.end() || !has(list, 6) || has(list, 0x98) || has(list, 0x0A) || list.back >= Count() || !has(parse(list.back), 0x98)) return std::nullopt;
    Dealer d = maker->second;
    std::vector<uint32_t> queue{id};
    for (size_t i = 0; i < queue.size(); i++) {
        const MenuPage p = i ? parse(queue[i]) : list;
        if (p.back != list.back || !has(p, 6) || has(p, 0x0A)) continue; // a car's page
        for (const MenuItem& it : p.items) {
            if (it.Type() == 6 && std::find(d.cars.begin(), d.cars.end(), it.CarId()) == d.cars.end()) d.cars.push_back(it.CarId());
            if (it.Type() == 0 && it.Target() < Count() && std::find(queue.begin(), queue.end(), it.Target()) == queue.end() && it.Target() != list.back) queue.push_back(it.Target());
        }
    }
    return d;
}

void MenuPages::LoadExpansion(std::span<const uint8_t> bytes) {
    const auto doc=json::Parse(std::string_view(reinterpret_cast<const char*>(bytes.data()),bytes.size()));
    if (doc.StringOr("format","")!="gt2-car-expansion" || doc.IntOr("version",0)!=1)
        throw std::runtime_error("unsupported showroom catalogue");
    showroomTitle_=doc.StringOr("title","GT4 Showroom");
    showroomDyno_=doc.IntOr("dyno",0)!=0;
    const std::string origin=doc.StringOr("origin","GT4");
    if (const auto* parts=doc.Get("parts"))
        for (size_t i=0;i<parts->Size();++i) {
            const auto& part=parts->At(i);
            auto text=part.StringOr("text","");
            // The cars' files were written when the strongest clutch (part 5) held 3 times the stock torque (dyno::kClutchHolds).
            if (const auto at=text.find("Holds 3 times"); part.IntAt("kind")==5&&at!=text.npos) text[at+6]='4';
            std::string name=brands::Shown(part.Require("name").AsString()), picture=part.StringOr("picture","");
            text=brands::Shown(text);
            if (part.IntAt("kind")==6) brands::NameFactoryEcu(name,text);
            if (picture=="brakes"&&name.find("Bembro")!=name.npos) picture="brakes-bembro"; // the same photograph with the maker's name on it
            SetPartText(PackCarId(part.Require("car").AsString()),int(part.IntAt("kind")),{std::move(name),std::move(text),std::move(picture)});
        }
    for (const auto id : brands::kHalftechCars) // no part of their own in the cars' files
        if (const uint32_t car=PackCarId(std::string(id)); !partTexts_.contains({car,6}))
            SetPartText(car,6,{"Halftech Platinum Pro Plug-In ECU","Opens the maps, pops and rev limiter on the dyno.","ecu"});
    LoadShowroom(bytes);
    LoadDistricts(bytes);
    const auto& cars=doc.Require("cars");
    if (!cars.IsArray() || cars.Size()>2048) throw std::runtime_error("invalid showroom car count");
    std::map<int,std::vector<const json::Value*>> makers;
    for (size_t i=0;i<cars.Size();++i)
        if (!WithdrawnCar(PackCarId(cars.At(i).Require("id").AsString()))) makers[int(cars.At(i).IntAt("maker"))].push_back(&cars.At(i));
    auto item=[](int y, std::string label, uint16_t type, uint32_t target, uint32_t car=0) {
        MenuItem it;it.x0=28;it.x1=484;it.y0=int16_t(y-20);it.y1=int16_t(y);
        it.flags=type; if (type==0 || type==6) it.flags|=menu_item_flag::kAction;
        if (type==6) it.flags|=menu_item_flag::kHidePrice;
        std::memcpy(it.data.data(),&target,4);std::memcpy(it.data.data()+4,&car,4);
        it.nativeLabel=std::move(label);return it;
    };
    auto page=[&](uint32_t id, uint32_t back, const std::string& title) {
        MenuPage p;p.id=id;p.back=back;p.flags=0x00FF00FF;p.nativePanel=true;
        p.picture=0;p.items.push_back(item(32,title,0xFFFF,0));
        return p;
    };
    {
        auto p=page(kForgedInternalsMessage,0xFFFFFFFFu,"Forged internals needed");
        p.items.push_back(item(120,"Turbo Stage 4 breaks stock rods and pistons.",0xFFFF,0));
        p.items.push_back(item(160,"Buy Forged Internals first.",0xFFFF,0));
        auto back=item(380,"Back",0x12,0);back.flags|=menu_item_flag::kDefault;p.items.push_back(std::move(back));
        expansionPages_.emplace(p.id,std::move(p));
    }
    std::vector<std::pair<std::string,uint32_t>> brands;
    uint32_t next=0x11000;
    for (auto& [maker,list]:makers) {
        (void)maker;
        std::sort(list.begin(),list.end(),[](const auto* a,const auto* b){return a->Require("name").AsString()<b->Require("name").AsString();});
        const std::string brand=list.front()->Require("makerName").AsString();
        const uint32_t first=next;const size_t pages=(list.size()+6)/7;next+=uint32_t(pages);
        brands.emplace_back(brand,first);
        for(size_t pi=0;pi<pages;++pi) {
            auto p=page(first+uint32_t(pi),0x10000,brand+"  "+std::to_string(pi+1)+"/"+std::to_string(pages));
            for(size_t j=0;j<7 && pi*7+j<list.size();++j) {
                const auto& c=*list[pi*7+j];const auto id=PackCarId(c.Require("id").AsString());const uint32_t detail=next++;
                auto name=c.Require("name").AsString();if(name.size()>53) name=name.substr(0,50)+"...";
                auto it=item(75+int(j)*43,name,6,detail,id);if(j==0)it.flags|=menu_item_flag::kDefault;p.items.push_back(std::move(it));
                p.items.push_back(item(92+int(j)*43,"$"+std::to_string(prices::Fresh(id,int(c.IntAt("price")))),0xFFFF,0));
                auto d=page(detail,p.id,c.Require("name").AsString());
                d.items.push_back(item(80,c.StringOr("origin",origin)+" / "+std::to_string(c.IntAt("year")),0xFFFF,0));
                d.items.push_back(item(115,std::to_string(c.IntAt("mass"))+" kg",0xFFFF,0));
                static constexpr const char* drive[]={"FR","FF","4WD","MR","RR"};
                const auto dr=c.IntAt("drive");if(dr<0 || dr>4)throw std::runtime_error("invalid showroom drivetrain");
                d.items.push_back(item(150,std::string(drive[dr])+" / "+std::to_string(c.Require("gears").Size())+" gears",0xFFFF,0));
                d.items.push_back(item(185,"$"+std::to_string(prices::Fresh(id,int(c.IntAt("price")))),0xFFFF,0));
                d.items.push_back(item(220,"",0xB9,0));
                d.items.push_back(item(255,"",0xBA,0));
                // Wide enough for a whole car from the side (the view's scale follows its height), beside the figures.
                MenuItem viewport;viewport.flags=0x0A;viewport.x0=228;viewport.y0=90;viewport.x1=508;viewport.y1=270;
                d.items.push_back(viewport);
                auto buy=item(320,"Buy car",4,0);buy.flags|=menu_item_flag::kDefault;buy.x1=200;d.items.push_back(std::move(buy));
                auto leave=item(380,"Back",0x12,0);leave.x1=200;d.items.push_back(std::move(leave));
                expansionPages_.emplace(detail,std::move(d));
                solo_.cars.emplace_back(id,detail);
            }
            if(pi) {auto it=item(397,"Previous",0,first+uint32_t(pi)-1);it.x1=170;p.items.push_back(std::move(it));}
            if(pi+1<pages) {auto it=item(397,"Next",0,first+uint32_t(pi)+1);it.x0=350;p.items.push_back(std::move(it));}
            p.items.push_back(item(435,"Manufacturers",0,0x10000));
            expansionPages_.emplace(p.id,std::move(p));
        }
    }
    const std::string own=doc.StringOr("ownBrand",""); // our own cars before the makers
    std::sort(brands.begin(),brands.end(),[&](const auto& a,const auto& b){return std::pair(a.first!=own,a.first)<std::pair(b.first!=own,b.first);});
    const size_t pages=(brands.size()+11)/12;
    for(size_t pi=0;pi<pages;++pi) {
        auto p=page(0x10000+uint32_t(pi),0,showroomTitle_+"  "+std::to_string(pi+1)+"/"+std::to_string(pages));
        for(size_t j=0;j<12 && pi*12+j<brands.size();++j) {
            const auto& [name,target]=brands[pi*12+j];auto it=item(72+int(j)*26,name,0,target);
            if(j==0) it.flags|=menu_item_flag::kDefault;
            p.items.push_back(std::move(it));
        }
        if(pi){auto it=item(397,"Previous",0,p.id-1);it.x1=170;p.items.push_back(std::move(it));}
        if(pi+1<pages){auto it=item(397,"Next",0,p.id+1);it.x0=350;p.items.push_back(std::move(it));}
        if(!pi && showroomDyno_) p.items.push_back(item(397,"Dyno (current car)",0x0D,0));
        p.items.push_back(item(435,"GT World",0,0));expansionPages_.emplace(p.id,std::move(p));
    }
    std::sort(solo_.cars.begin(),solo_.cars.end());
}

} // namespace gt2

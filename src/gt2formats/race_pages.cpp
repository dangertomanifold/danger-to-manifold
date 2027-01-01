#include "gt2formats/race_pages.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "gt2formats/gt_menu.h"
#include "gt2formats/licence_pages.h"

namespace gt2::race_page {
namespace {
constexpr Kind E = Kind::kEntry, D = Kind::kDuel, S = Kind::kSeries, L = Kind::kEndurance, M = Kind::kMake, I = Kind::kIndex;
constexpr const char* kName = "DANGER TO MANIFOLD";
constexpr Page kPages[] = {
    {831, Kind::kHome, "Gran Turismo Foundation", "RACES", "Certified race events"},
    // GT League
    {829, I, "Nationals", "GT LEAGUE", "Races for the cars of one country"},
    {830, I, "Euro-Pacific", "GT LEAGUE", "The leagues of two continents"},
    {870, I, "International", "GT LEAGUE", "The world championship"},
    {871, Kind::kGenerator, "Event Generator", "GT LEAGUE", "Races made up to meet your car's performance"},
    {827, E, "GT Japan Nationals", "GT LEAGUE", ""}, {872, E, "GT US Nationals", "GT LEAGUE", ""}, {824, E, "GT French Nationals", "GT LEAGUE", ""},
    {811, E, "GT UK Nationals", "GT LEAGUE", ""}, {826, E, "GT Italian Nationals", "GT LEAGUE", ""}, {825, E, "GT German Nationals", "GT LEAGUE", ""},
    {823, E, "GT Euro League", "GT LEAGUE", ""}, {828, E, "GT Pacific League", "GT LEAGUE", ""},
    {873, S, "Gran Turismo World League", "GT LEAGUE", ""},
    // Special events
    {861, I, "Special Events 1", "SPECIAL", ""}, {862, I, "Special Events 2", "SPECIAL", ""}, {863, I, "Special Events 2", "SPECIAL", ""},
    {864, I, "Special Events 3", "SPECIAL", ""}, {865, I, "Special Events 4", "SPECIAL", ""},
    {867, E, "Sunday Cup", "SPECIAL", ""}, {835, E, "Clubman Cup", "SPECIAL", ""}, {837, E, "FF Car Challenge", "SPECIAL", ""},
    {838, E, "FR Car Challenge", "SPECIAL", ""}, {850, E, "Mid-Engine Challenge", "SPECIAL", ""}, {832, E, "4WD Challenge", "SPECIAL", ""},
    {847, E, "Light-Weight K Cup", "SPECIAL", ""}, {836, E, "Compact Car World Cup", "SPECIAL", ""}, {848, E, "Luxury Sedan Cup", "SPECIAL", ""},
    {851, E, "Muscle Car Cup", "SPECIAL", ""}, {853, E, "Convertible Car World Cup", "SPECIAL", ""}, {845, E, "Historic Car Trophy", "SPECIAL", ""},
    {869, E, "Station Wagon Cup", "SPECIAL", ""}, {834, E, "'80s Sports Car Cup", "SPECIAL", "", 833}, {833, E, "'80s Sports Car Cup", "SPECIAL", ""},
    {839, E, "Grand Touring Car Trophy", "SPECIAL", ""}, {855, E, "Pure Sports Car Cup", "SPECIAL", ""},
    {852, E, "Tuned NA No.1 Cup", "SPECIAL", ""}, {868, E, "Tuned Turbo No.1 Cup", "SPECIAL", ""},
    {844, E, "Gran Turismo All Stars", "SPECIAL", "", 843}, {843, E, "Gran Turismo All Stars", "SPECIAL", ""},
    {859, E, "Super Touring Car Trophy", "SPECIAL", "", 858}, {858, E, "Super Touring Car Trophy", "SPECIAL", ""},
    {841, S, "GT300 Championship", "SPECIAL", ""}, {842, S, "GT500 Championship", "SPECIAL", ""},
    // Rally
    {813, I, "Rally Events 1", "RALLY", "Try to beat the ghost car"}, {812, I, "Rally Events 2", "RALLY", "Try to beat the ghost car"},
    {814, D, "Green Forest Roadway", "RALLY", ""}, {815, D, "Pikes Peak Downhill", "RALLY", ""}, {816, D, "Pikes Peak Hill Climb", "RALLY", ""},
    {817, D, "Smokey Mountain North Reverse", "RALLY", ""}, {818, D, "Smokey Mountain North", "RALLY", ""}, {819, D, "Smokey Mountain South", "RALLY", ""},
    {820, D, "Tahiti Maze", "RALLY", ""}, {821, D, "Tahiti Dirt Route 3 Reverse", "RALLY", ""}, {822, D, "Tahiti Dirt Route 3", "RALLY", ""},
    // Endurance
    {866, I, "Endurance Races 1", "ENDURANCE", ""},
    {840, L, "Grand Valley 300 km", "ENDURANCE", ""}, {846, L, "Laguna Seca 200 Miles", "ENDURANCE", ""}, {849, L, "Trial Mountain 30 Laps", "ENDURANCE", ""},
    {854, L, "Apricot Hill 200 km", "ENDURANCE", ""}, {856, L, "Millennium in Rome 2 Hours", "ENDURANCE", ""},
    {857, L, "S.S. Route 5 All-Night", "ENDURANCE", ""}, {860, L, "Seattle 100 Miles", "ENDURANCE", ""},
    // Ours
    {kOurs, I, "Danger to Manifold", "RACES", ""}, {kLong, E, "Endurance Races", kName, ""}, {kBangers, E, "Banger Cup", kName, ""},
    {kTaikyu, E, "Super Taikyu", kName, ""}, {kChallenge, E, "World Challenge", kName, ""}, {kDtm, E, "DTM 1993", kName, ""},
    {kGt300, E, "JGTC GT300", kName, ""}, {kGt500, E, "JGTC GT500", kName, ""}, {kOneMake, E, "One-Make Cups", kName, ""},
    // The makes' own
    {992, M, "Hot Hatch Challenge", "DAIHATSU", "Miras only"}, {993, M, "Mira Challenge", "DAIHATSU", "Miras only"}, {994, M, "Midget Contest", "DAIHATSU", "Midgets only"},
    {1083, M, "NSX Trophy", "HONDA", "NSXs only"}, {1084, M, "S2000 Challenge", "HONDA", "S2000s only"}, {1085, M, "Civic Race", "HONDA", "Civics only"},
    {1086, M, "Beat the Beat", "HONDA", "Beats only"}, {1087, M, "Type-R Meeting", "HONDA", "New and old Type Rs"},
    {1145, M, "AZ-1 Challenge", "MAZDA", "AZ-1s only"}, {1146, M, "RX-7 Meeting", "MAZDA", "New and old RX-7s"},
    {1147, M, "Roadster Trophy", "MAZDA", "New and old Roadsters"}, {1148, M, "Demio Race", "MAZDA", "Demio A-spec only"},
    {1226, M, "Mirage Cup", "MITSUBISHI", "Mirages only"}, {1227, M, "Evolution Meeting", "MITSUBISHI", "New and old Evolutions"},
    {1304, M, "Silvia & 180SX Club", "NISSAN", "New and old Silvias and 180SXs"}, {1305, M, "Pulsar Cup", "NISSAN", "Pulsars only"},
    {1306, M, "Skyline R34 Challenge", "NISSAN", "Skyline R34s only"}, {1307, M, "March Trophy", "NISSAN", "Marches only"}, {1308, M, "GT-R Meeting", "NISSAN", "New and old GT-Rs"},
    {1385, M, "Impreza Challenge", "SUBARU", "Imprezas only"}, {1386, M, "Alcyone Challenge", "SUBARU", "Alcyones only"},
    {1455, M, "Alto Works Cup", "SUZUKI", "Alto Works only"}, {1456, M, "Cappuccino Cup", "SUZUKI", "Cappuccinos only"}, {1525, M, "ZZ Challenge", "TOMMY KAIRA", "ZZs only"},
    {1603, M, "Glanza Trophy", "TOYOTA", "Starlet Glanzas only"}, {1604, M, "MR-S Trophy", "TOYOTA", "MR-Ss only"}, {1605, M, "Altezza Cup", "TOYOTA", "Altezzas only"},
    {1606, M, "Starlet Meeting", "TOYOTA", "New and old Starlets"}, {1607, M, "Celica Meeting", "TOYOTA", "New and old Celicas"},
    {1675, M, "DB7 Trophy", "ASTON MARTIN", "DB7s only"}, {1737, M, "TT Challenge", "AUDI", "TTs only"}, {1800, M, "3 Series Cup", "BMW", "3 Series only"},
    {1988, M, "Elise Trophy", "LOTUS", "Elises only"}, {1989, M, "Elan Trophy", "LOTUS", "New and old Elans"}, {2054, M, "SLK Trophy", "MERCEDES-BENZ", "SLKs only"},
    {2117, M, "MGF Challenge", "MINI AND MG", "MGFs only"}, {2118, M, "Mini Challenge", "MINI AND MG", "Minis only"}, {2188, M, "Tigra Cup", "OPEL", "Tigras only"},
    {2314, M, "Tuscan Speed Cup", "TVR", "Tuscans only"}, {2378, M, "Tigra Cup", "VAUXHALL", "Tigras only"},
    {2442, M, "Lupo Challenge", "VOLKSWAGEN", "Lupos only"}, {2443, M, "Golf Cup", "VOLKSWAGEN", "Golfs only"},
    {2574, M, "Corvette Meeting", "CHEVROLET", "Corvettes only"}, {2638, M, "SRT4 Trophy", "DODGE", "SRT4s only"}, {2639, M, "Viper Festival of Speed", "DODGE", "Vipers only"},
    {2707, M, "Ka Challenge", "FORD", "Kas only"}, {2708, M, "Focus Challenge", "FORD", "Focuses only"}, {2973, M, "155 & 156 Race", "ALFA ROMEO", "155s and 156s only"},
    {3036, M, "Saxo Challenge", "CITROEN", "Saxos only"}, {3099, M, "500 Meeting", "FIAT", "500s only"}, {3161, M, "Delta Cup", "LANCIA", "Deltas only"},
    {3226, M, "106 Challenge", "PEUGEOT", "106s only"}, {3289, M, "Clio Cup", "RENAULT", "Clio Sports only"},
};
constexpr struct { uint32_t page; const char* event; } kOwnEvents[] = {
    {kBangers, "banger-rusty"}, {kBangers, "banger-quick"}, {kTaikyu, "n1-tsukuba"}, {kTaikyu, "n1-motegi"},
    {kChallenge, "wc-tc-infineon"}, {kChallenge, "wc-tc-laguna"}, {kChallenge, "wc-gt-laguna"}, {kDtm, "dtm-93"},
    {kGt300, "gt300-motegi"}, {kGt300, "gt300-suzuka"}, {kGt500, "gt500-fuji"}, {kGt500, "gt500-suzuka"},
    {kLong, "long-nord"}, {kLong, "long-suzuka"}, {kLong, "long-lemans-89"}, {kLong, "long-lemans-03"},
    {kOneMake, "civic-suzuka"}, {kOneMake, "compact-nord"},
};
MenuItem Sign(uint32_t flags, int x, int y) { // where it stands says what it is, as on the disc's pages
    MenuItem it;
    it.flags = flags, it.x0 = int16_t(x), it.y0 = int16_t(y), it.x1 = int16_t(x + 37), it.y1 = int16_t(y + 25);
    return it;
}
MenuItem Way(uint32_t target, int x, int y) {
    MenuItem it = Sign(menu_item_flag::kAction, x, y);
    std::memcpy(it.data.data(), &target, sizeof target);
    return it;
}
MenuItem Race(const std::string& event, uint32_t flags, int y) {
    MenuItem it = Sign(menu_item_flag::kEvent | flags, 450, y);
    std::memcpy(it.data.data(), event.data(), event.size());
    return it;
}
void Put(MenuItem& it, double x, double y, double w, double h) {
    it.x0 = int16_t(FrameX(x)), it.y0 = int16_t(FrameY(y)), it.x1 = int16_t(FrameX(x + w)), it.y1 = int16_t(FrameY(y + h));
}
bool IsGo(const MenuItem& it) {
    using namespace menu_item_flag;
    return it.Has(kEvent) && !it.Has(kEventResult | kEventTrophy | kEventPrize | kEventPower | kEventLicence) && it.Type() == 0;
}
} // namespace

int FrameX(double x) { return int(std::lround(x * 8 / 15 - 256 / 3.0)); }
int FrameY(double y) { return int(std::lround(y * 2 / 3)); }
const Page* Find(uint32_t id) {
    for (const Page& p : kPages) if (p.id == id) return &p;
    return nullptr;
}
uint32_t MakeBeside(uint32_t id, int step) {
    const Page* page = Find(id);
    if (!page || page->kind != Kind::kMake) return 0;
    const Page* to = page + step;
    if (to < std::begin(kPages) || to >= std::end(kPages) || to->kind != Kind::kMake || std::strcmp(to->tag, page->tag)) return 0;
    return to->id;
}
bool Turns(const Page& page) {
    if (page.kind == Kind::kMake) return MakeBeside(page.id, -1) || MakeBeside(page.id, 1);
    return page.kind == Kind::kEntry || page.kind == Kind::kDuel || page.kind == Kind::kSeries || page.kind == Kind::kEndurance;
}
bool Old() {
    static const bool old = [] { const char* v = std::getenv("GT2_OLD_RACES"); return v && *v && *v != '0'; }();
    return old;
}

std::vector<std::string> OwnEvents(uint32_t id) {
    std::vector<std::string> out;
    for (const auto& e : kOwnEvents) if (e.page == id) out.push_back(e.event);
    return out;
}

MenuPage OwnPage(uint32_t id, const std::function<MenuPage(uint32_t)>& discPage) {
    const uint32_t out = id == kOurs ? 831 : kOurs;
    MenuPage page = discPage(865);
    page.id = id, page.back = out;
    std::erase_if(page.items, [](const MenuItem& it) { return it.Has(menu_item_flag::kEvent) || (it.Type() <= 1 && it.y0 > 85 && it.y0 < 400); });
    for (MenuItem& it : page.items)
        if (it.Type() <= 1 && it.y0 > 400) std::memcpy(it.data.data(), &out, sizeof out);
    if (id == kOurs) {
        int i = 0;
        for (uint32_t tile : {kBangers, kOneMake, kTaikyu, kChallenge, kDtm, kGt300, kGt500, kLong}) {
            page.items.push_back(Way(tile, 38 + i % 2 * 200, 140 + i / 2 * 60)), i++;
            for (const auto& e : OwnEvents(tile)) page.items.push_back(Race(e, menu_item_flag::kEventTrophy, 300));
        }
    } else {
        int y = 130;
        for (const auto& e : OwnEvents(id)) page.items.push_back(Race(e, 0, y)), y += 40;
    }
    return page;
}

void AddOwn(MenuPage& page) {
    if (page.id == 831) page.items.push_back(Way(kOurs, 240, 398)); // below the disc's
}

Box RowBox(Kind kind, int index, int count) {
    constexpr int left = 40, right = 1240, gap = 12;
    if (kind == Kind::kIndex || kind == Kind::kHome) { // tiles; the ways to the other pages stand below them
        if (kind == Kind::kHome && count == 5) { // the disc's four, ours below them across the page
            const int h = (kBottom - kTop - gap * 2) / 3, w = (right - left - gap) / 2, y = kTop + index / 2 * (h + gap);
            return {left + (index < 4 ? index % 2 * (w + gap) : 0), y, index < 4 ? w : right - left, h};
        }
        if (count == 8) { // ours: no other pages to lead to
            const int h = (kBottom - kTop - gap * 3) / 4, w = (right - left - gap) / 2;
            return {left + index % 2 * (w + gap), kTop + index / 2 * (h + gap), w, h};
        }
        const int columns = count == 1 ? 1 : count <= 4 ? 2 : 3, rows = (count + columns - 1) / columns, bottom = kind == Kind::kHome ? kBottom : 580;
        const int h = std::min(250, (bottom - kTop - gap * (rows - 1)) / rows), w = (right - left - gap * (columns - 1)) / columns;
        const int top = kTop + (bottom - kTop - h * rows - gap * (rows - 1)) / 2;
        return {left + index % columns * (w + gap), top + index / columns * (h + gap), w, h};
    }
    if (kind == Kind::kSeries) return {left, 480, right - left, 152};
    if (kind == Kind::kEndurance) return {left, 480, right - left, 152};
    if (kind == Kind::kMake) {
        const int h = count == 1 ? 300 : count == 2 ? 260 : (kBottom - kTop - 16 * (count - 1)) / count;
        return {560, kTop + index * (h + 16), right - 560, h};
    }
    const int bottom = kind == Kind::kGenerator || count == 2 ? 580 : kBottom;
    const int h = std::min(170, (bottom - kTop - gap * (count - 1)) / std::max(1, count));
    return {left, kTop + index * (h + gap), right - left, h};
}

std::vector<std::string> EventsBehind(uint32_t id, const std::function<MenuPage(uint32_t)>& pageOf) {
    std::vector<std::string> out;
    const auto add = [&](const std::string& name) { if (std::find(out.begin(), out.end(), name) == out.end()) out.push_back(name); };
    for (int step = 0; id && step < 8; step++) {
        const Page* known = Find(id);
        const MenuPage page = pageOf(id);
        const bool index = known && known->kind == Kind::kIndex;
        std::vector<const MenuItem*> found;
        for (const MenuItem& it : page.items)
            if (index ? it.Has(menu_item_flag::kEvent) && it.Has(menu_item_flag::kEventTrophy) : IsGo(it) && !it.Has(menu_item_flag::kRacePath3)) found.push_back(&it);
        if (!index) std::stable_sort(found.begin(), found.end(), [](const MenuItem* a, const MenuItem* b) { return a->y0 < b->y0; });
        for (const MenuItem* it : found) add(it->Name());
        id = known ? known->more : 0;
        if (index) // the pages of an index follow one another
            for (const MenuItem& it : page.items)
                if (it.Type() == 0 && it.Has(menu_item_flag::kAction) && !it.Has(menu_item_flag::kLicenceGated) && it.y0 > 85 && it.y0 < 100 && it.CenterX() > 400) id = it.Target();
    }
    return out;
}

bool Place(MenuPage& page, const MenuPage* more) {
    const Page* known = Find(page.id);
    if (!known || Old()) return false;
    auto layout = std::make_shared<Layout>();
    layout->page = known;
    std::vector<MenuItem> items;
    std::vector<const MenuItem*> tiles, ways;
    struct Race { std::string event; const MenuItem *go = nullptr, *demo = nullptr; };
    std::vector<Race> races;
    const auto collect = [&](const MenuPage& from) {
        std::vector<Race> found;
        for (const MenuItem& it : from.items) {
            if (!IsGo(it)) continue;
            const std::string name = it.Name();
            auto at = std::find_if(found.begin(), found.end(), [&](const Race& r) { return r.event == name; });
            if (at == found.end()) at = found.insert(found.end(), Race{name});
            (it.Has(menu_item_flag::kRacePath3) ? at->demo : at->go) = &it;
        }
        for (const Race& r : found) if (!r.go) return false;
        std::stable_sort(found.begin(), found.end(), [](const Race& a, const Race& b) { return a.go->y0 < b.go->y0; });
        races.insert(races.end(), found.begin(), found.end());
        return true;
    };
    if (!collect(page) || (more && !collect(*more))) return false;
    const bool index = known->kind == Kind::kIndex || known->kind == Kind::kHome;
    int bar = 0;
    bool exit = false;
    for (const MenuItem& it : page.items) {
        const uint16_t type = it.Type();
        if (type == 0x4F || type == 0x47 || type == 0x4D) { // the bar at the foot
            items.push_back(it);
            items.back().y0 += licence_page::kBarDrop, items.back().y1 += licence_page::kBarDrop;
            continue;
        }
        if (it.Has(menu_item_flag::kEvent)) continue;
        if (type > 1) return false;
        if (it.y1 < 90) { // the map, home, the races, the status
            if (bar >= 4) return false;
            const auto& p = licence_page::kPlaces[bar++];
            items.push_back(it);
            items.back().x0 = p.x0, items.back().y0 = p.y0, items.back().x1 = p.x1, items.back().y1 = p.y1;
        } else if (it.y0 > 400) { // the way out
            if (exit) return false;
            const auto& p = licence_page::kPlaces[4];
            items.push_back(it), exit = true;
            items.back().x0 = p.x0, items.back().y0 = p.y0, items.back().x1 = p.x1, items.back().y1 = p.y1;
        } else if (it.Target() == known->more && known->more) {
            continue; // its races stand here
        } else if ((index && it.y1 > 125) || known->kind == Kind::kHome) tiles.push_back(&it);
        else ways.push_back(&it);
    }
    if (bar != 4 || !exit || (index ? tiles.empty() : races.empty())) return false;
    for (MenuItem& it : items) it.flags &= ~menu_item_flag::kDefault;
    const auto add = [&](const MenuItem& it, double x, double y, double w, double h, bool first) {
        items.push_back(it);
        items.back().flags &= ~menu_item_flag::kDefault;
        if (first) items.back().flags |= menu_item_flag::kDefault;
        Put(items.back(), x, y, w, h);
        return int(items.size()) - 1;
    };
    for (size_t i = 0; i < races.size(); i++) {
        const Box b = RowBox(known->kind, int(i), int(races.size()));
        const int h = known->kind == Kind::kMake ? 60 : 64, y = known->kind == Kind::kMake ? b.y + b.h - h - 20 : b.y + (b.h - h) / 2;
        Layout::Row row{races[i].event};
        row.go = add(*races[i].go, 1040, y, 140, h, i == 0);
        if (races[i].demo) row.demo = add(*races[i].demo, 910, y, 110, h, false);
        layout->rows.push_back(std::move(row));
    }
    std::stable_sort(tiles.begin(), tiles.end(), [](const MenuItem* a, const MenuItem* b) { return std::abs(a->CenterY() - b->CenterY()) > 24 ? a->y0 < b->y0 : a->x0 < b->x0; });
    for (size_t i = 0; i < tiles.size(); i++) {
        const Box b = RowBox(known->kind, int(i), int(tiles.size()));
        layout->tiles.push_back({tiles[i]->Target(), add(*tiles[i], b.w > 1000 ? 600 : std::min(b.x + b.w - 100, 1040), b.y + 16, 80, b.h - 32, i == 0), {}});
    }
    for (const MenuItem* it : ways) { // before the page on the left, after it on the right
        const bool next = it->CenterX() > 256;
        layout->ways.push_back({it->Target(), add(*it, next ? 820 : 180, 590, 280, 42, false), next});
    }
    page.items = std::move(items);
    page.raceBoard = std::move(layout);
    return true;
}
} // namespace gt2::race_page

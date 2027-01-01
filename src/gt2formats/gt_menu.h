#pragma once
// GT-mode menu pages ("GM" pages of gtmenu/<lang>/gtmenudat.dat): header, sprite groups, items (rectangle, flags,
// type code, target / name / car id), the page picture block, and the meaning of the item types as the GT-mode
// overlay (GT2.OVL member 4, loaded at 0x80010000) draws them (0x8001B9AC) and acts on them (0x80014380).
//
// Facts of US Simulation v1.2 (SCUS_944.88, EXE SHA-1 3030aa271c0a4022fc69ce09d76a6bc75e69a32a), established from the
// bytes of the disc and our disassembly of member 4; the full description with evidence is docs/formats/gt_menu.md.
// Pictures (commonpic GTMP, the page's own 4-bit tiles, fonts) and the software renderer: gt_menu_images.h.
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>
#include <map>
#include <memory>

#include "gt2formats/baked_pages.h"
#include "gt2formats/gtmode_tables.h"

namespace gt2 {

class GtfsVolume;
namespace race_page { struct Layout; }

// One 12-byte sprite record (group sprites, and the alternative sprite of type-1 items at item +0x10): drawn by
// 0x800220C8 as a SPRT (0x64, colour 0x808080) after a texpage command `tpage & 0x1F` (4-bit texels):
// s16 x, s16 y, u8 u, u8 v, u8 w, u8 h, u16 tpage, u16 clut.
struct MenuSprite {
    int16_t x = 0, y = 0;
    uint8_t u = 0, v = 0, w = 0, h = 0;
    uint16_t tpage = 0, clut = 0;
};

// Flag bits of an item (+0x08; bits 0..15 are the type code).
namespace menu_item_flag {
constexpr uint32_t kTypeMask = 0xFFFFu;
constexpr uint32_t kLicenceGated = 1u << 18;  // type 0: shown (badge 0x80050A50) and selectable only when licence +0x4A is held (0x8001915C)
constexpr uint32_t kEventResult = 1u << 19;   // event item: result position / medal (0x8005DB90)
constexpr uint32_t kEventLicence = 1u << 20;  // event item: required licence icon (0x80019634)
constexpr uint32_t kEventPower = 1u << 21;    // event item: power limit "~%dhp" / "free" (0x800196C8)
constexpr uint32_t kEventPrize = 1u << 22;    // event item: prize of position +0x4B (0x800196EC)
constexpr uint32_t kEventTrophy = 1u << 23;   // event item: championship result (trophy when first)
constexpr uint32_t kAction = 1u << 24;        // generic "go to target page" (plus the checks of types 0x98 / 0x9C / 0xAD / 0xAE)
constexpr uint32_t kDefault = 1u << 25;       // the cursor starts on this item (0x8001D6CC)
constexpr uint32_t kCarPrice = 1u << 26;      // set on all type-6 items (not tested by the overlay)
constexpr uint32_t kEvent = 1u << 27;         // +0x0C is an event / licence-test name: cross starts it (0x8001973C / 0x80019B88)
constexpr uint32_t kWheel = 1u << 28;         // +0x0C is a wheel code ("bb001--s"): buy wheels (0x80013A28, price 2000)
constexpr uint32_t kHidePrice = 1u << 29;     // type 6: no price text
constexpr uint32_t kRacePath3 = 1u << 30;     // event item: the race starts with 0x801EF5F5 = 3 (the map's Demo: the event's full AI race, no entry check)
constexpr uint32_t kSecondFont = 1u << 31;    // text in the second font (0x8005129C / 0x80052040: 28-px digits)
} // namespace menu_item_flag

// One 76-byte item (the interpreter's copy at 0x801C3150 + i * 0x4C, at most 64 per page; 0x800215C8(i)).
struct MenuItem {
    static constexpr size_t kSize = 0x4C;
    int16_t x0 = 0, y0 = 0, x1 = 0, y1 = 0;   // +00 rectangle (screen pixels, 512 x 448 page)
    uint32_t flags = 0;                        // +08
    std::array<uint8_t, 0x40> data{};          // +0C..+4B: the item's data (union, see Target / Name / CarId)
    int group = -1;                            // the sprite group the item came with, -1 = the page's own list
    std::string nativeLabel;                  // native expansion pages only; never part of a retail record

    uint16_t Type() const { return uint16_t(flags & menu_item_flag::kTypeMask); }
    bool Has(uint32_t flag) const { return (flags & flag) != 0; }
    uint32_t Word(size_t itemOffset) const;    // u32 at item + itemOffset (0x0C..0x48)
    uint32_t Target() const { return Word(0x0C); }   // target page id (bit 31 = message page)
    std::string Name() const;                        // NUL-terminated text at +0x0C (event / licence / wheel code)
    uint32_t CarId() const { return Word(0x10); }    // type 6: packed car id
    MenuSprite AltSprite() const;                    // type 1: sprite record at +0x10
    uint8_t Byte4A() const { return data[0x4A - 0x0C]; } // licence index of kLicenceGated (0 -> licence 1, 1 -> licence 0)
    uint8_t Byte4B() const { return data[0x4B - 0x0C]; } // prize position of kEventPrize (1..6)
    int CenterX() const { return (x0 + x1) >> 1; }
    int CenterY() const { return (y0 + y1) >> 1; }
};

// A sprite group of the page: sprites drawn by 0x800220C8 plus the items that come with them.
struct MenuGroup {
    std::vector<MenuSprite> sprites;
    uint16_t itemCount = 0;
};

// The picture block that ends a page (0x80021284): "GMLL" (not read), u32 k, k tile words, a 64 x 8 CLUT block
// (VRAM 576, 248: 32 CLUTs of 16 colours), u32 n = number of 16 x 8 4-bit tiles, then (n / 32 + 1) * 8 rows of
// 256 bytes (128 VRAM words); the game uploads ceil(n / 32) * 8 of them to VRAM (640, 256) (0x80021284; the files
// hold one unused strip more when n is a multiple of 32: 93 pages).
struct MenuPagePicture {
    uint32_t magic = 0;
    std::vector<uint32_t> tiles;                // 0x8002202C: bit 7 set = flat 16 x 8 tile, else a 4-bit 16 x 8 texture tile
    std::array<uint16_t, 64 * 8> clut{};
    uint32_t textureTiles = 0;
    std::vector<uint8_t> pixels;                // stored rows x 256 bytes
    int Rows() const { return int((textureTiles + 31) / 32) * 8; } // rows uploaded
};

struct MenuPage;
// Ours: the row of signs of a dealer that had no USED sign, laid out anew with one. The signs are part of the page's picture:
// they are found there, and ComposeMenuVram paints the row again. The USED sign is the disc's, of a dealer that has it.
struct MenuSignRow {
    struct Box { int x = 0, y = 0, w = 0, h = 0; };
    struct Move { Box from; int to = 0; };
    std::vector<Move> signs;                    // left to right, without the new one
    std::shared_ptr<const MenuPage> model;      // the page with the USED sign
    Box used;                                   // ... there
    int usedX = 0, usedY = 0;                   // ... and here
    Box area;                                   // what is painted again
};

// One GM page (parsed by 0x800213C4).
struct MenuPage {
    uint32_t id = 0;
    std::vector<MenuGroup> groups;
    std::vector<MenuItem> items;                // 0x801C3150 order: the items of group 0, 1, ..., then the page's own
    uint32_t flags = 0;                         // -> 0x800A8D78
    uint32_t back = 0xFFFFFFFFu;                // -> 0x800A8D70: page of the back button (circle); -1 none
    uint32_t picture = 0;                       // commonpic entry of the background (reloaded only when it changes)
    MenuPagePicture own;
    bool nativePanel = false;
    bool shopSigns = false;                     // ours: the map shows our shops (shop_signs.h)
    bool gt4Sign = false;                       // ours: ... and the showroom of the GT4 cars (packs without districts)
    bool moreSign = false;                      // ours: the city has a second district
    int tuneSign = 0;                           // ours: a parts page of the Tuning Shop, 1 its departments, 2 one of them
    int cityMap = 0;                            // ours: the map is our own picture, its items stand on it (city_map.h)
    int townMap = 0;                            // ours: the same for a city, the number of its picture (town_map.h)
    int tunePicture = 0;                        // ours: the same for a page of the Tuning Shop (tuning_pages.h)
    int licencePage = 0;                        // ours: a page of the licence centre, the number of its picture (licence_pages.h)
    int homePage = 0;                           // ours: My Home, its garage or the status, the number of its picture (home_pages.h)
    std::shared_ptr<const MenuSignRow> signRow; // ours: a dealer with a USED sign of ours
    bool setupSign = false;                     // ours: a garage car's page has the button of its settings (setup_sign.h)
    std::shared_ptr<const race_page::Layout> raceBoard; // ours: a page of races, drawn by tools/gt2game/race_board.h
    std::shared_ptr<const baked_page::Book> baked; // ours: the whole page is a picture of the pack (baked_pages.h), its items stand on it
    std::vector<baked_page::Box> bakedLights;      // ... what shines under the arrow, by item
    bool dynoSign = false;                      // ours: the map shows the dyno in the car wash's place (dyno_sign.h)

    uint8_t Maker() const { return uint8_t(flags & 0xFF); }        // used-car list maker (0x80020A0C), type-0x98 check
    bool KeepsHistory() const { return (flags & 0x100) != 0; }     // 0x8001D2CC: back returns to the previous page
    bool ClearsBehind() const { return (flags & 0x200) != 0; }     // black flat tiles skipped, the frame is cleared (0x8001B9AC): 3D car shows through
    uint8_t Music() const { return uint8_t(flags >> 16); }          // menu music track (0x80018FA4 -> 0x80052A50[track]); 0xFF keep
    const MenuItem* DefaultItem() const;                            // first item with kDefault (0x8001D6CC)
    // The car wash of the US map (page 0); null on every other page, on discs with another map and on our picture, where the
    // dyno has a sign of its own (kDynoPage).
    const MenuItem* CarWashSign() const;
};

// Throws std::runtime_error when the bytes are not a well-formed page (every field is consumed to the last byte).
MenuPage ParseMenuPage(std::span<const uint8_t> bytes, uint32_t id = 0);

// Short name of an item type code (e.g. "money", "buy part 0x05"), "" when the overlay does nothing with it.
std::string MenuItemTypeName(uint16_t type);
// Handler of the type in 0x80014380 / 0x8001B9AC as text ("action 0x80014380 case 2 -> 0x8001DDAC ..."); "" if none.
std::string MenuItemTypeHandler(uint16_t type);

// The page cursor's nearest-item search in one direction (0x8001D754): direction 2 up, 3 down, 4 left, 5 right,
// 6 up-right, 7 up-left, 8 down-right, 9 down-left (vectors 0x80051274); scores items by cos^2 / distance from
// (x, y) to their centre, ignoring items behind. `selectable(item)` = 0x8001B6F0 && 0x8001B680.
const MenuItem* MenuNearestItem(const MenuPage& page, int x, int y, int direction, const MenuItem* current,
                                bool (*selectable)(const MenuItem&) = nullptr);
// 0x8001B6F0 without career state: the item types the cursor can rest on (licence-gated items count as selectable).
bool MenuItemSelectable(const MenuItem& item);

// Message page of the expansion: a part needs the forged engine internals (career::PartPurchaseCheck -9).
constexpr uint32_t kForgedInternalsMessage = 0x80001000u;

// gtmenu/<lang>/gtmenudat.{idx,dat} + solodata.dat of one language: pages by id; ids with bit 31 set are message
// pages (0x800211FC: solodata page list entry id & 0x7FFFFFFF).
// The part kind (career::PartRow) the page sells, -1 for a page of none or of several.
int PartKindOfPage(const MenuPage& page);

class MenuPages {
public:
    struct ShowroomCar { // a car of the expansion's catalogue, for the showroom page of the game
        uint32_t id = 0;
        std::string name, make;
        uint32_t twin = 0; // the disc's own car that is the same: its dealer does not offer both
        int maker = 0, year = 0, mass = 0, drive = 0, gears = 0, price = 0;
    };
    // The two showrooms: the GT4 cars (also the first page of the plain lists) and our own builds; the Tuning Shop; the GT4 courses.
    static constexpr uint32_t kShowroomPage = 0x10000, kGaragePage = 0x1FFFF, kTuningPage = 0x1FFFE, kCircuitsPage = 0x1FFFD;
    static constexpr uint32_t kAdvertsPage = 0x1FFFC; // the used-car adverts
    static constexpr uint32_t kDynoPage = 0x1FFDB, kRimsPage = 0x1FFDA; // the map's doors of the dyno and, apart from the Body Shop's, of the wheels
    static constexpr uint32_t kSavePage = 0x1FFD9, kLoadPage = 0x1FFD8; // the map's doors of the memory card
    static constexpr uint32_t kAchievementsPage = 0x1FFD4; // a sign of ours on My Home
    static constexpr uint32_t kUnitsPage = 0x1FFD3; // ... another: the units
    static constexpr uint32_t kTwoPlayersPage = 0x1FFD2; // the map's door of the split-screen race
    static constexpr uint32_t kGameMenuPage = 0x1FFD5; // ... and of the program's own menu (F10)
    static constexpr uint32_t kServicePage = 0x1FFE8; // its service (gt2formats/car_wear.h)
    static constexpr uint32_t kGaugesPage = 0x1FFDF; // its electronics: the ECU, the gauges (gt2formats/gauge_parts.h), the boost controller, the driving aids
    static constexpr uint32_t kFuelPage = 0x1FFDE, kIgnitionPage = 0x1FFDD; // its fuel and ignition parts (gt2formats/fuel_parts.h)
    static constexpr uint32_t kIntakePage = 0x1FFD1, kTimingPage = 0x1FFD0, kWaterPumpPage = 0x1FFCF; // its intake, and the engine's timing kit and water pump (gt2formats/engine_extras.h)
    static constexpr bool ExtraPage(uint32_t id) { return id <= kIntakePage && id >= kWaterPumpPage; }
    static constexpr uint32_t kSetupPage = 0x1FFDC; // the settings of the garage car shown on kGarageCarPage
    static constexpr uint32_t kBackyardPage = 0x1FFD7; // its backyard mods (backyard_mods.h)
    static constexpr uint32_t kScannerPage = 0x1FFD6; // the scanner plugged into it
    static constexpr uint32_t kTuningDepartment = 0x1FFE0; // the eight departments behind the Tuning Shop's page
    static constexpr uint32_t kTuningEngine = kTuningDepartment + 2; // ... the engine's, which leads to fuel and ignition
    static constexpr uint32_t kWheelShopPage = 0x3B9; // the disc's: the makers of the wheel shop, the map's door leads here
    static constexpr uint32_t kGarageCarPage = 0x3A2;   // the disc's: a car of the garage, with Sell and Get In
    static constexpr uint32_t kMachineTestPage = 0x3A1; // the disc's: its sign on the map starts the quarter mile
    // The plain lists of the GT4 cars with each car's own page. The garage leads to a car's page: it goes back to the garage.
    static bool PlainPage(uint32_t id) { return id >= kShowroomPage && id < kDistrictPage; }
    static constexpr const char* kShowroomName = "GT4 Motors", *kGarageName = "Adrian's Garage";
    // A make's dealer: the disc's new cars and the GT4 cars in one list. The makes GT2 has no dealer for stand in a second
    // district of each city, a page of ours with a map of its own.
    static constexpr uint32_t kDistrictPage = 0x1E000, kDealerPage = 0x1F000;
    // + GT2's maker number: the used cars of a make. The disc's own lists of the Japanese makes open the same page.
    static constexpr uint32_t kUsedLotPage = 0x1F800;
    static constexpr uint32_t kUsedSignPage = 1117;   // the disc's: a dealer with used cars, for the look of the sign
    struct Dealer {
        std::string name;
        std::vector<uint32_t> cars; // the disc's
        std::vector<int> makers;    // GT4's numbers
        bool several = false;       // the page lists the makes
        int disc = -1;              // GT2's maker number, -1 for a sign of a district
        bool used = false;          // its used cars (used_lot.h)
        bool special = false;       // the older cars nobody sells in the paper, and the specials of the disc:
        std::vector<uint32_t> specials;
    };
    struct District {
        uint32_t city = 0;
        std::string name, picture; // picture: a GTMP file of the pack
    };
    const std::vector<District>& Districts() const { return districts_; }
    std::optional<Dealer> DealerOf(uint32_t page) const; // of a new-car list page of the disc, or of a sign of a district
    const std::vector<ShowroomCar>& ShowroomCars() const { return showroomCars_; }
    const std::string& ShowroomOwnBrand() const { return showroomOwn_; }
    void LoadShowroom(std::span<const uint8_t> catalogue); // gt4_expansion.json: fills the list above
    static MenuPages Load(const GtfsVolume& vol, const std::string& language = "usa");
    // The same from the files' bytes (gt4_expansion.json may be empty).
    static MenuPages From(std::vector<uint8_t> dat, std::vector<uint8_t> index, std::vector<uint8_t> solo, std::span<const uint8_t> catalogue);
    size_t Count() const { return index_.Count(); }
    void PlaceRaces(MenuPage& page) const;
    uint32_t Resolve(uint32_t id) const;         // message ids -> gtmenudat entry
    std::vector<uint8_t> Bytes(uint32_t id) const; // inflated page (id resolved)
    MenuPage DiscPage(uint32_t id) const; // as the disc has it
    MenuPage RacePage(uint32_t id) const; // the same with our races, or a page of ours (race_pages.h), not laid out yet
    MenuPage Page(uint32_t id) const;
    const SoloData& Solo() const { return solo_; }
    // The catalogue's own name of a part of its cars ("parts" of gt4_expansion.json).
    struct PartText {
        std::string name, text, picture; // picture: carparam/parts/<picture>.png
    };
    void SetPartText(uint32_t car, int kind, PartText text) { partTexts_[{car, kind}] = std::move(text); }
    const PartText* PartTextOf(uint32_t car, int kind) const; // null = the disc's own page sells it
private:
    MenuPackIndex index_;
    std::vector<uint8_t> dat_;
    SoloData solo_;
    std::map<uint32_t, MenuPage> expansionPages_;
    std::map<std::pair<uint32_t, int>, PartText> partTexts_;
    std::vector<ShowroomCar> showroomCars_;
    std::string showroomOwn_;
    std::vector<District> districts_;
    std::vector<Dealer> dealers_;          // the signs of the districts
    std::map<int, Dealer> discDealers_;    // by GT2 maker
    void LoadTuningShop();
    std::shared_ptr<const baked_page::Book> book_;
    bool LacksUsedCars(const MenuPage& front) const;
    std::optional<Dealer> SpecialsOf(const MenuPage& page) const; // the dealer whose SPECIAL sign leads to this page
    void AddUsedSign(MenuPage& front) const;
    void LoadDistricts(std::span<const uint8_t> catalogue);
    std::string showroomTitle_ = "GT4 Showroom";
    bool showroomDyno_ = false; // the first page offers the dyno
    void LoadExpansion(std::span<const uint8_t> bytes);
};

} // namespace gt2

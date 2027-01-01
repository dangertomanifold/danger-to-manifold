#include "showroom_page.h"
#include "game/career/movie_lines.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <tuple>
#include <utility>

#include "adverts_page.h"
#include "game/career/achievements.h"
#include "car_review.h"
#include "game/career/adverts.h"
#include "game/career/car_history.h"
#include "game/career/tuning.h"
#include "gt2formats/car_info.h"
#include "gt2formats/car_versions.h"
#include "gt2formats/car_prices.h"
#include "gt2formats/gtmode_tables.h"
#include "gt2formats/units.h"
#include "garage_room.h"
#include "page_canvas.h"

namespace gt2game {
using namespace gt2;
using namespace page;

namespace {
constexpr const char* kDrives[] = {"FR", "FF", "4WD", "MR", "RR"};
constexpr const char* kDriveNames[] = {"front engine, rear drive", "front-wheel drive", "four-wheel drive", "mid engine, rear drive", "rear engine, rear drive"};
constexpr const char* kSortNames[] = {"Name", "Year", "Power", "Price"};
constexpr int kTop = 76, kRow = 36, kRows = 14, kListTop = kTop + 44, kBottom = kListTop + kRow * kRows;
constexpr int kMakeX = 40, kMakeW = 230;
constexpr int kCards = 6, kCardW = 190, kCardGap = 12, kCardY = 514, kCardH = 138; // the hall's makes

std::string Fit(const font::Font& f, std::string s, int width) {
    s = gt2::lang::Tr(s);
    if (Canvas::Width(f, s) <= width) return s;
    while (!s.empty() && Canvas::Width(f, s + "...") > width) {
        s.pop_back();
        while (!s.empty() && (uint8_t(s.back()) & 0xC0) == 0x80) s.pop_back(); // no half characters
    }
    while (!s.empty() && s.back() == ' ') s.pop_back();
    return s + "...";
}

std::string Lower(std::string s) {
    for (char& ch : s) if (ch >= 'A' && ch <= 'Z') ch = char(ch + 32);
    return s;
}

int FirstRow(int selected, int count) { return std::clamp(selected - kRows / 2, 0, std::max(0, count - kRows)); }

void Scroll(Canvas& c, int x, int first, int count) {
    if (count <= kRows) return;
    const int height = kRow * kRows, bar = std::max(24, height * kRows / count);
    c.Box(x, kListTop, 4, height, kMainDark);
    c.Box(x, kListTop + (height - bar) * first / (count - kRows), 4, bar, Grey(90));
}

// The mark of a car from GT4: a blue plate.
void Badge(Canvas& c, int x, int y) {
    const auto& f = font::kSmall;
    c.Box(x, y, 40, 20, Rgb(40, 110, 220));
    c.Text(f, x + 20, y + (20 - f.height) / 2, "GT4", Grey(250), 1);
}
// ---- our own garage: glass over its picture, and the amber of the map's signs
void Glass(Canvas& c, int x, int y, int w, int h, double r, double dark) {
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
            const double dx = std::max({r - i - .5, i + .5 - (w - r), 0.0}), dy = std::max({r - j - .5, j + .5 - (h - r), 0.0});
            c.Blend(x + i, y + j, Rgb(6, 7, 9), dark * std::clamp(r - std::hypot(dx, dy) + .5, 0.0, 1.0));
        }
    c.Round(x, y, w, h, r, kMainDark, 2);
}

void Amber(Canvas& c, int x, int y, int w, int h, double r) {
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
            const double dx = std::max({r - i - .5, i + .5 - (w - r), 0.0}), dy = std::max({r - j - .5, j + .5 - (h - r), 0.0});
            c.Blend(x + i, y + j, Mix(Rgb(120, 184, 255), Rgb(78, 156, 255), double(j) / h), std::clamp(r - std::hypot(dx, dy) + .5, 0.0, 1.0));
        }
}

void AmberBar(Canvas& c, int x, int y, int w, int h) {
    for (int i = 0; i < w; i++) c.Box(x + i, y, 1, h, Mix(Rgb(30, 72, 136), Rgb(120, 184, 255), double(i) / std::max(1, w)));
}

void Shade(Canvas& c, int from, int to, double dark) { // darker towards `to`
    for (int y = from; y < to; y++)
        for (int x = 0; x < Canvas::W; x++) c.Blend(x, y, kBack, dark * std::min(1.0, 1.6 * (y - from) / (to - from)));
}

void Sticker(Canvas& c, const garage_room::Car& car, int x, int y, double strength) {
    for (int j = 0; j < car.height; j++)
        for (int i = 0; i < car.width; i++) {
            const uint32_t p = car.pixels[size_t(j * car.width + i)];
            c.Blend(x + i, y + j, p | 0xFF000000u, (p >> 24) / 255.0 * strength);
        }
}

void Arrow(Canvas& c, int x, int y, int to) { // more cards this way
    for (int k = 0; k < 11; k++) c.Box(x + to * k - to * 5, y - 11 + k, 1, 22 - 2 * k, kMain);
}

void BuyOnGlass(Canvas& c, int x, int right, int y, std::string_view price, uint32_t colour) { // Buy() with a ring that is really open
    const int cx = right - 38;
    c.Arc(cx, y, 31, 38, -181, 60, kMain), c.Arc(cx, y, 31, 38, 120, 181, kMain);
    c.Text(font::kMedium, cx + 2, y - 19, "BUY", kText, 1);
    c.Line(x, y + 30, cx - 58, y + 30, kMain, 3), c.Line(cx - 58, y + 30, cx - 34, y + 12, kMain, 3), c.Line(x, y + 30, x, y - 2, kMain, 3);
    c.Arc(x + 26, y + 8, 0, 15, -181, 181, kMain), c.Text(font::kSmall, x + 26, y - 5, "$", Grey(16), 1);
    c.Text(font::kMedium, cx - 60, y - 12, price, colour, 2);
}

void Tags(Canvas& c, std::string_view sub, std::string_view title) { // the head's tags; the sign on the wall is its name
    const auto& f = font::kSmall;
    const std::string name = Capitals(title);
    const int red = Canvas::W - Canvas::Width(f, name) - 84, x = red - Canvas::Width(f, sub) - 40;
    c.Round(x, 15, red - x + 30, 32, 16, Grey(100)), c.Text(f, x + 22, 18, sub, kText);
    c.Round(red - 3, 12, 400, 38, 19, kBack), c.Round(red, 15, 400, 32, 16, kTag);
    c.Text(f, red + 22, 18, name, kText);
}
} // namespace

int Showroom::Rows() { return kRows; }

Showroom::Showroom(career::GarageBlock& garage, const career::CareerData& data, const MenuPages& pages, bool own, const MenuPages::Dealer* dealer, const CarColorNames* colours, const Place& place, uint32_t day)
    : garage_(garage), data_(data), colours_(colours), title_(dealer ? dealer->used ? dealer->name + "  used cars" : dealer->special ? dealer->name + "  special cars" : dealer->name : own ? MenuPages::kGarageName : MenuPages::kShowroomName), wide_(own || (dealer && !dealer->several)), dealer_(dealer != nullptr), hall_(own && !dealer), used_(dealer && dealer->used), special_(dealer && dealer->special), days_(kUsedLotDays - int(day % kUsedLotDays)), day_(day) {
    closed_ = dealer && dealer->specials.empty() && DiscCarsOf(*dealer, data_, pages).empty() && // every car of the make withdrawn
        std::none_of(pages.ShowroomCars().begin(), pages.ShowroomCars().end(), [&](const auto& s) { return std::find(dealer->makers.begin(), dealer->makers.end(), s.maker) != dealer->makers.end(); });
    std::map<std::string, int> count;
    const auto shorten = [](Car& c, const std::string& make) {
        std::string s;
        for (const char ch : c.name) if (ch != ' ' || (!s.empty() && s.back() != ' ')) s += ch; // GT4 pads some names
        c.name = s;
        c.shortName = s.starts_with(make + " ") ? s.substr(make.size() + 1) : s;
    };
    std::vector<uint32_t> ofDisc;
    if (dealer) ofDisc = used_ || special_ ? DiscCarsOf(*dealer, data_, pages) : dealer->cars;
    if (special_)
        for (const uint32_t id : dealer->specials) if (!WithdrawnCar(id) && std::find(ofDisc.begin(), ofDisc.end(), id) == ofDisc.end()) ofDisc.push_back(id);
    const auto kept = [&](uint32_t id, const std::string& name, int year, int gears) { // the three lists of a dealer
        if (!dealer) return true;
        const bool first = std::find(dealer->specials.begin(), dealer->specials.end(), id) != dealer->specials.end();
        if (special_) return first || (!SoldNew(year) && !ForAdverts(data_, id, name, gears));
        return used_ ? SoldUsed(year) && !first && ForAdverts(data_, id, name, gears) : SoldNew(year);
    };
    if (dealer) // the disc's cars
        for (const uint32_t id : ofDisc) {
            const auto config = CatalogueCarConfig(data_.tables, id);
            const auto row = FindCatalogueRow(data_.tables, id);
            const auto* info = data_.cars.Find(id);
            if (!config || !row || !info) continue;
            const auto catalogue = CarCatalogueAt(data_.tables, *row);
            if (!kept(id, info->name, catalogue.year ? (catalogue.year < 30 ? 2000 : 1900) + catalogue.year : 0, -1)) continue;
            sim::CarParams record{};
            uint8_t figures[0x200]{};
            CarConfig built = *config;
            career::BuildMenuRecord(data_.tables, built, record);
            Car c;
            c.id = id, c.name = info->name, c.make = dealer->name, c.price = career::CataloguePrice(data_.tables, id);
            c.year = CarYear(id, info->name, catalogue.year ? (catalogue.year < 30 ? 2000 : 1900) + catalogue.year : 0);
            c.mass = record.weightKg, c.drive = std::min<int>(record.driveType, 4), c.gears = record.gearCount;
            c.power = career::CarPowerFigures(record, figures);
            shorten(c, dealer->name);
            cars_.push_back(std::move(c));
        }
    for (const auto& s : pages.ShowroomCars()) {
        const bool ours = s.make == pages.ShowroomOwnBrand();
        if (ours != own && !(ours && (used_ || special_) && s.name.starts_with(dealer->name + " "))) continue; // our own builds turn up second-hand
        if (dealer && !ours && (std::find(dealer->makers.begin(), dealer->makers.end(), s.maker) == dealer->makers.end() || s.twin)) continue;
        if (!kept(s.id, s.name, s.year, s.gears)) continue;
        Car c;
        c.id = s.id, c.name = s.name, c.make = own ? s.name.substr(0, s.name.find(' ')) : wide_ ? dealer->name : s.make, c.year = CarYear(s.id, s.name, s.year), c.mass = s.mass, c.drive = s.drive, c.gears = s.gears, c.price = s.price;
        c.gt4 = !ours;
        shorten(c, wide_ && c.name.starts_with(s.make + " ") ? s.make : c.make);
        if (auto config = CatalogueCarConfig(data_.tables, c.id)) {
            sim::CarParams record{};
            uint8_t figures[0x200]{};
            career::BuildMenuRecord(data_.tables, *config, record);
            c.power = career::CarPowerFigures(record, figures);
        } else continue; // not in the tables: nothing to buy
        cars_.push_back(std::move(c));
    }
    if (used_ && cars_.size() > 3) { // the lot has not got all of them, but never less than three
        std::vector<Car> away;
        for (const Car& c : cars_) if (!UsedOfferOf(c.id, c.price, c.price, day).here) away.push_back(c);
        std::erase_if(cars_, [&](const Car& c) { return !UsedOfferOf(c.id, c.price, c.price, day).here; });
        for (size_t i = 0; cars_.size() < 3; i++) cars_.push_back(away[i]);
    }
    if (used_ || special_)
        for (Car& c : cars_) {
            if (special_ && std::find(dealer->specials.begin(), dealer->specials.end(), c.id) != dealer->specials.end()) continue; // new, as on the disc
            const UsedOffer o = UsedOfferOf(c.id, c.price, prices::Used(c.id, c.price), day);
            if (used_) c.km = o.km, c.wear = o.wear;
            const auto* info = data_.cars.Find(c.id);
            c.newPrice = std::exchange(c.price, o.price), c.paint = info && !info->paintIds.empty() ? int(o.paint % info->paintIds.size()) : 0;
        }
    for (const Car& c : cars_) count[c.make]++;
    makes_.push_back({"All cars", int(cars_.size())});
    for (const auto& [name, n] : count) makes_.push_back({name, n});
    std::sort(makes_.begin() + 1, makes_.end(), [&](const Make& a, const Make& b) { return Lower(a.name) < Lower(b.name); });
    sort_ = std::clamp(place.sort, 0, int(kSorts) - 1), drive_ = place.drive;
    inHall_ = hall_;
    make_ = !dealer && makes_.size() > 1 ? 1 : 0;
    for (size_t i = 0; i < makes_.size(); i++)
        if (makes_[i].name == place.make) make_ = int(i);
    Build(place.car);
}

Showroom::Place Showroom::Where() const { return {CurrentMake().name, Current() ? Current()->id : 0, sort_, drive_}; }

void Showroom::Paints() {
    paint_ = 0;
    if (list_.empty()) return;
    Car& c = cars_[size_t(list_[size_t(car_)])];
    paint_ = std::max(0, c.paint);
    const auto* info = c.paints.empty() ? data_.cars.Find(c.id) : nullptr;
    if (!info) return;
    c.paints = info->paintIds, c.chips = info->chipColors;
    if (colours_)
        for (const uint16_t n : colours_->NameIndices(size_t(data_.cars.IndexOf(c.id)), c.paints.size())) c.paintNames.push_back(n < colours_->NameCount() ? colours_->Name(n) : "");
}

void Showroom::Build(uint32_t keep) {
    list_.clear();
    for (size_t i = 0; i < cars_.size(); i++)
        if ((make_ == 0 || cars_[i].make == CurrentMake().name) && (drive_ < 0 || cars_[i].drive == drive_)) list_.push_back(int(i));
    std::sort(list_.begin(), list_.end(), [&](int a, int b) {
        const Car &x = cars_[size_t(a)], &y = cars_[size_t(b)];
        const int kx = sort_ == kYear ? x.year : sort_ == kPower ? x.power : sort_ == kPrice ? x.price : 0;
        const int ky = sort_ == kYear ? y.year : sort_ == kPower ? y.power : sort_ == kPrice ? y.price : 0;
        const std::string nx = Lower(wide_ ? x.shortName : x.name), ny = Lower(wide_ ? y.shortName : y.name); // GT4 has whole names in capitals
        return std::tie(kx, nx, x.id) < std::tie(ky, ny, y.id);
    });
    car_ = 0;
    for (size_t i = 0; i < list_.size(); i++)
        if (cars_[size_t(list_[i])].id == keep) car_ = int(i);
    Paints();
    Quiet();
}

bool Showroom::MoveCar(int by) {
    if (list_.empty()) return false;
    const int to = std::clamp(car_ + by, 0, int(list_.size()) - 1);
    if (to == car_) return false;
    car_ = to;
    Paints();
    Quiet();
    return true;
}

bool Showroom::MoveMake(int by) {
    const int n = int(makes_.size());
    if (hall_) { // the salons, without a list of all the cars
        if (n < 3) return false;
        make_ = 1 + ((make_ - 1 + by) % (n - 1) + n - 1) % (n - 1);
    } else {
        if (wide_) return false;
        make_ = ((make_ + by) % n + n) % n;
    }
    Build(0);
    return true;
}

bool Showroom::MoveTile(int right, int down) {
    const int last = int(makes_.size()) - 1, to = make_ + right + down * kCards; // one row of cards; up and down turn it by a screenful
    if (to < 1 || to > last) return false;
    make_ = to;
    Build(0);
    return true;
}

bool Showroom::ShowNext() {
    if (!inHall_ || list_.size() < 2) return false;
    car_ = (car_ + 1) % int(list_.size());
    Paints();
    return true;
}

int Showroom::Owned(uint32_t id) const {
    int n = 0;
    for (int g = 0; g < garage_.count; g++) n += career::GarageCarAt(garage_, g).carId == id;
    return n;
}

bool Showroom::OpenSheet() {
    if (!Current() || inHall_) return false;
    sheet_ = true;
    Quiet();
    return true;
}

bool Showroom::Leave() {
    if (sheet_) {
        sheet_ = false;
        Quiet();
        return true;
    }
    if (!hall_ || inHall_) return false;
    inHall_ = true;
    drive_ = -1; // the next salon shows all it has
    Build(Current() ? Current()->id : 0);
    return true;
}

bool Showroom::MovePaint(int by) {
    const int n = Current() ? int(Current()->paints.size()) : 0;
    if (n < 2 || Current()->paint >= 0) return false;
    paint_ = ((paint_ + by) % n + n) % n;
    Quiet();
    return true;
}

void Showroom::NextSort() {
    sort_ = (sort_ + 1) % kSorts;
    Build(Current() ? Current()->id : 0);
}

void Showroom::NextDrive() {
    drive_ = drive_ >= 4 ? -1 : drive_ + 1;
    Build(Current() ? Current()->id : 0);
}

void Showroom::Accept() {
    const Car* c = Current();
    if (!c) return;
    if (bought_) {
        career::SelectCar(garage_, int16_t(garage_.count - 1));
        Quiet();
        message_ = "You are driving it now.";
        return;
    }
    bad_ = false;
    const int32_t check = career::CanBuy(garage_, c->price);
    if (check != 1) {
        asked_ = false, bad_ = true;
        if (check == -1) career::lines::Say(career::lines::kAfford);
        message_ = check == -2 ? "Your garage is full. Sell a car first." : "You need $" + Thousands(c->price - garage_.money) + " more.";
        return;
    }
    if (!asked_) {
        asked_ = true;
        message_ = "Buy for $" + Thousands(c->price) + "? Press again to confirm.";
        return;
    }
    auto sheet = std::make_unique<career::TuneSheet>();
    std::vector<uint8_t> scratch(0x400, 0);
    const uint8_t paint = c->paints.empty() ? 0 : c->paints[size_t(paint_)];
    if (career::BuyCar(garage_, c->id, paint, c->price, data_, *sheet, career::BuildScratch{scratch.data()}) != 1) {
        asked_ = false, bad_ = true, message_ = "The car could not be bought.";
        return;
    }
    career::lines::Bought(career::GarageCarAt(garage_, garage_.count - 1), c->price);
    if (c->km) {
        career::GarageCar& car = career::GarageCarAt(garage_, garage_.count - 1);
        const auto offer = UsedOfferOf(c->id, c->newPrice, c->price, day_);
        const bool diesel = DynoPartsOf(data_.tables, car.config).diesel;
        wear::Put(car.config, {.oil = .1, .engine = c->wear, .clutch = c->wear, .coils = diesel ? 0 : offer.coils, .injectors = offer.injectors});
        career::LoadCarSheet(*sheet, car, data_.tables);
        career::StoreCarSheet(car, *sheet, data_.tables, career::BuildScratch{scratch.data()});
        career::history::Entry arrived;
        arrived.kind = career::history::Entry::kArrived, arrived.day = day_, arrived.value = c->price, arrived.laps = c->km / 100, arrived.text = career::kWarrantyMark;
        career::history::Add(car, arrived);
        career::feats::AfterPurchase(car, false, false, false, false);
        const double driven = std::clamp(c->km / 90000.0, .1, .5); // the dealer fits new ones when they are half gone
        chassis::Wear worn{driven, driven * .9, driven * .8, driven * .4};
        const auto kit = career::ChassisKitOf(data_.tables, car);
        for (int i = 0; i < chassis::kMore; i++) if (kit.Has(i)) worn.more[size_t(i)] = std::min(.45, driven * (.5 + i % 3 * .15));
        career::history::KeepChassis(car, worn, day_);
    }
    asked_ = false, bought_ = true;
    if (garage_.currentCar < 0) {
        career::SelectCar(garage_, int16_t(garage_.count - 1));
        bought_ = false, message_ = "Bought. You are driving it now.";
    } else message_ = "Bought, it is in your garage. Press again to drive it now.";
}

std::vector<uint32_t> Showroom::DrawHall() const {
    Canvas c;
    c.money = garage_.money;
    c.px = garage_room::Picture(garage_room::kHall);
    const auto &small = font::kSmall, &medium = font::kMedium, &large = font::kLarge;
    const int makes = int(makes_.size()) - 1;
    Shade(c, 636, Canvas::H, .85);
    Tags(c, "Choose a make", title_);

    // What stands in the chosen salon; the car on the turntable is lit.
    constexpr int kX = 900, kW = 340, kY = 72, kH = 424, kNames = 10;
    if (makes) {
        Glass(c, kX, kY, kW, kH, 14, .74);
        const std::string& make = CurrentMake().name;
        int mine = 0;
        for (const int k : list_) mine += Owned(cars_[size_t(k)].id);
        const auto& f = Canvas::Width(large, make) <= kW - 40 ? large : medium;
        c.Text(f, kX + 20, kY + 38 - f.height / 2, Fit(f, make, kW - 40), kText);
        c.Text(small, kX + 20, kY + 70, Format(CurrentMake().cars == 1 ? "%d model" : "%d models", CurrentMake().cars), kDim);
        if (mine) c.Text(small, kX + kW - 20, kY + 70, Format("%d owned", mine), kGood, 2);
        c.Box(kX + 20, kY + 99, kW - 40, 2, kMain);
        const int count = int(list_.size()), first = std::clamp(car_ - kNames / 2, 0, std::max(0, count - kNames));
        for (int i = first, y = kY + 107; i < std::min(count, first + kNames); i++, y += 31) {
            const Car& car = cars_[size_t(list_[size_t(i)])];
            const bool on = i == car_;
            const std::string power = std::to_string(DisplayPower(car.power)) + " " + PowerWord();
            if (on) Amber(c, kX + 12, y - 1, kW - 24, 29, 6);
            if (Owned(car.id)) c.Arc(kX + kW - 104, y + 13, 0, 4, -181, 181, on ? Rgb(20, 90, 20) : kGood);
            c.Text(small, kX + 20, y, Fit(small, car.shortName, kW - 134), on ? Grey(10) : kText);
            c.Text(small, kX + kW - 20, y, power, on ? Grey(10) : kDim, 2);
        }
    } else c.Text(medium, 40, 90, "There are no cars here yet.", kDim);

    // The makes: signs in one row, each with a car of its own.
    const int first = std::clamp(make_ - 1 - kCards / 2, 0, std::max(0, makes - kCards)), shown = std::min(makes, kCards);
    const int left = 40 + (1200 - shown * kCardW - std::max(0, shown - 1) * kCardGap) / 2;
    for (int i = 0; i < shown; i++) {
        const Make& m = makes_[size_t(first + i + 1)];
        const bool on = first + i + 1 == make_;
        const int x = left + i * (kCardW + kCardGap), middle = x + kCardW / 2;
        if (on) Amber(c, x, kCardY, kCardW, kCardH, 12), c.cursor[0] = x + kCardW - 26, c.cursor[1] = kCardY + kCardH - 32;
        else Glass(c, x, kCardY, kCardW, kCardH, 12, .72);
        if (const auto* car = garage_room::CarOf(m.name)) Sticker(c, *car, middle - car->width / 2, kCardY + 74 - car->height, on ? 1 : .82);
        else c.Picture(font::kCar, middle - font::kCar.width / 2, kCardY + 30, on ? Grey(16) : Grey(150));
        c.Text(medium, middle, kCardY + 72, Fit(medium, m.name, kCardW - 16), on ? Grey(10) : kText, 1);
        c.Text(small, middle, kCardY + 107, Format(m.cars == 1 ? "%d model" : "%d models", m.cars), on ? Rgb(12, 34, 64) : kDim, 1);
    }
    if (first > 0) Arrow(c, left - 14, kCardY + kCardH / 2, -1);
    if (first + shown < makes) Arrow(c, left + shown * (kCardW + kCardGap) - kCardGap + 14, kCardY + kCardH / 2, 1);
    Footer(c, "{S}make     {A}enter     {Y}B-Spec driver     " + std::string(review::kOn ? "{View} check all cars     " : "") + "{X}leave");
    return std::move(c.px);
}

std::vector<uint32_t> Showroom::DrawSalon() const {
    Canvas c;
    c.px = garage_room::Picture(garage_room::kSalon);
    const auto &small = font::kSmall, &medium = font::kMedium, &large = font::kLarge;
    Shade(c, 636, Canvas::H, .85);
    for (int y = 0; y < 64; y++) // the head's name stands on the wall
        for (int x = 0; x < 520; x++) c.Blend(x, y, kBack, .8 * std::min(1.0, (520 - x) / 120.0));
    Header(c, CurrentMake().name, title_, garage_.money);

    // The list.
    constexpr int kX = 28, kW = 484, kPriceX = kX + kW - 26, kPowerX = kPriceX - 100, kYearX = kPowerX - 62, kNameX = kX + 24;
    Glass(c, kX, kTop - 4, kW, kBottom - kTop + 40, 14, .85);
    const auto head = [&](int x, const char* s, int by) { c.Text(small, x, kTop + 6, s, sort_ == by ? kMain : kDim, by == kName ? 0 : 2); };
    head(kNameX, "Car", kName), head(kYearX, "Year", kYear), head(kPowerX, PowerWord(), kPower), head(kPriceX, "$", kPrice);
    c.Box(kX + 16, kListTop - 6, kW - 32, 2, kMain);
    const int count = int(list_.size()), first = FirstRow(car_, count);
    for (int i = first; i < std::min(count, first + kRows); i++) {
        const Car& car = cars_[size_t(list_[size_t(i)])];
        const bool on = i == car_, afford = car.price <= garage_.money;
        const int y = kListTop + (i - first) * kRow;
        if (on) Amber(c, kX + 10, y, kW - 24, kRow - 3, 7), c.cursor[0] = kX + kW - 22, c.cursor[1] = y + kRow / 2;
        else if (i > first && i - 1 != car_) c.Box(kX + 20, y - 2, kW - 44, 1, Grey(48));
        if (Owned(car.id)) c.Box(kX + 14, y + 5, 4, kRow - 13, on ? Rgb(20, 90, 20) : kGood);
        const uint32_t ink = on ? Grey(10) : kText, faint = on ? Rgb(12, 30, 58) : kDim;
        c.Text(small, kNameX, y + 3, Fit(small, car.shortName, kYearX - 56 - kNameX), ink);
        c.Text(small, kYearX, y + 3, car.year ? std::to_string(car.year) : "-", faint, 2);
        c.Text(small, kPowerX, y + 3, std::to_string(DisplayPower(car.power)), faint, 2);
        c.Text(small, kPriceX, y + 3, Thousands(car.price), on ? afford ? Grey(10) : Rgb(150, 0, 0) : afford ? kText : Rgb(226, 122, 104), 2);
    }
    if (!count) c.Text(small, kNameX, kListTop + 6, "No car here has that drive.", kDim);
    Scroll(c, kX + kW - 8, first, count);
    c.Text(small, kNameX, kBottom + 6, std::string("Sorted by ") + kSortNames[sort_] + (drive_ < 0 ? "" : std::string(",  only ") + kDrives[drive_]), kDim);

    // The car's card under the turntable.
    if (const Car* car = Current()) {
        constexpr int kX = 540, kW = 700, kY = 446, kH = 212, kIn = kX + 20, kCol = 220;
        Glass(c, kX, kY, kW, kH, 14, .78);
        const bool owned = Owned(car->id) > 0;
        const auto& f = Canvas::Width(large, car->name) <= kW - (owned ? 170 : 40) ? large : medium;
        c.Text(f, kIn, kY + 32 - f.height / 2, Fit(f, car->name, kW - (owned ? 170 : 40)), kText);
        if (owned) Pill(c, kX + kW - 132, kY + 14, 112, 34, "In garage", false);
        // Its figures beside the best of the garage.
        int power = 1, mass = 1;
        double load = .1;
        const auto each = [&](const Car& k) { return LoadShown(k.mass, k.power); };
        for (const Car& k : cars_) power = std::max(power, k.power), mass = std::max(mass, k.mass), load = std::max(load, each(k));
        const auto bar = [&](int column, const char* what, const std::string& value, double part) {
            const int x = kIn + column * kCol, w = kCol - 20, y = kY + 66;
            c.Text(small, x, y, what, kDim), c.Text(small, x + w, y, value, kText, 2);
            c.Box(x, y + 29, w, 6, Grey(60)), AmberBar(c, x, y + 29, int(w * std::clamp(part, .02, 1.0)), 6);
        };
        bar(0, "Power", std::to_string(DisplayPower(car->power)) + " " + PowerWord(), double(car->power) / power);
        bar(1, "Weight", WeightText(car->mass), double(car->mass) / mass);
        bar(2, (std::string("Weight / ") + PowerWord()).c_str(), Format("%.1f ", each(*car)) + WeightWord(), each(*car) / load);
        const auto fact = [&](int column, const char* what, const std::string& value) {
            const int x = kIn + column * kCol;
            c.Text(small, x, kY + 108, what, kDim), c.Text(small, x + kCol - 20, kY + 108, value, kText, 2);
        };
        fact(0, "Year", car->year ? std::to_string(car->year) : "-");
        fact(1, "Drive", kDrives[car->drive]);
        fact(2, "Gearbox", car->gears > 0 ? std::to_string(car->gears) + "-speed" : "Racing");
        const int paints = int(car->paints.size());
        if (!message_.empty()) c.Text(small, kIn, kY + 146, Fit(small, message_, 430), bad_ ? kBad : asked_ ? kMain : kGood);
        else if (paints) { // the colours, the chosen one lifted
            const int step = std::min(30, 420 / paints);
            for (int i = 0; i < paints; i++) {
                const uint16_t v = size_t(i) < car->chips.size() ? car->chips[size_t(i)] : 0x4210;
                const auto wide = [](int k) { return k << 3 | k >> 2; };
                const int x = kIn + i * step, y = kY + 146, w = step - 5;
                c.Round(x, y, w, 24, 5, Rgb(wide(v & 31), wide(v >> 5 & 31), wide(v >> 10 & 31))), c.Round(x, y, w, 24, 5, Grey(120), 1);
                if (i == paint_) c.Round(x - 4, y - 4, w + 8, 32, 8, kMain, 3);
            }
        }
        const std::string colour = size_t(paint_) < car->paintNames.size() ? car->paintNames[size_t(paint_)] : "";
        if (paints) c.Text(small, kIn, kY + 178, Fit(small, colour.empty() ? Format("Colour %d / %d", paint_ + 1, paints) : colour, 430), kDim);
        BuyOnGlass(c, kX + kW - 250, kX + kW - 16, kY + 170, Thousands(car->price), car->price <= garage_.money ? kText : kBad);
    }
    Footer(c, (makes_.size() > 2 ? "{LB}{RB} make     " : "") + std::string("{U}car     {S}colour     {Y}sort     {View} drive     {A}look closer     {X}back"));
    return std::move(c.px);
}

std::vector<uint32_t> Showroom::DrawSheet() const {
    const Car& car = *Current();
    CarSheet s;
    s.id = car.id, s.make = car.make, s.name = car.shortName, s.whole = car.name, s.place = title_, s.gt4 = car.gt4 && dealer_, s.year = car.year;
    if (const std::string full = FullCarName(car.id, car.name); full != car.name) s.name = full.starts_with(s.make + " ") ? full.substr(s.make.size() + 1) : full;
    if (const auto config = CatalogueCarConfig(data_.tables, car.id))
        if (auto figures = FiguresOf(data_, *config, texts_)) s.factory = std::move(*figures);
    s.price = car.price, s.newPrice = car.newPrice, s.used = car.paint >= 0, s.owned = Owned(car.id), s.afford = car.price <= garage_.money, s.money = garage_.money;
    if (car.paint >= 0) s.chips = {size_t(paint_) < car.chips.size() ? car.chips[size_t(paint_)] : uint16_t(0x4210)}; // the one it wears
    else {
        s.chips = car.chips, s.paint = paint_;
        s.chips.resize(car.paints.size(), 0x4210);
    }
    s.paintName = size_t(paint_) < car.paintNames.size() ? car.paintNames[size_t(paint_)] : car.paints.empty() ? "" : Format("Colour %d / %d", paint_ + 1, int(car.paints.size()));
    s.message = message_, s.messageColour = bad_ ? kBad : asked_ ? kMain : kGood;
    if (message_.empty() && car.km) s.message = Format("Warranty: free repairs for %d km.", career::kWarrantyKm);
    s.hints = std::string(car.paint >= 0 || car.paints.size() < 2 ? "" : "{S}colour     ") + (list_.size() > 1 ? "{U}next car     " : "") + (bought_ ? "{A}drive it now     " : "{A}buy     ") + "{X}back";
    return DrawCarSheet(s);
}

std::vector<uint32_t> Showroom::Draw() const {
    if (sheet_ && Current()) return DrawSheet();
    if (hall_) return inHall_ ? DrawHall() : DrawSalon();
    Canvas c;
    Header(c, title_, make_ == 0 ? Format(makes_[0].cars == 1 ? "%d car" : "%d cars", makes_[0].cars) : Format(CurrentMake().cars == 1 ? "%s, %d car" : "%s, %d cars", CurrentMake().name.c_str(), CurrentMake().cars), garage_.money);
    const auto &small = font::kSmall, &medium = font::kMedium;

    if (!wide_) {
        c.Text(small, kMakeX, kTop + 6, "Make", kDim);
        const int firstMake = FirstRow(make_, int(makes_.size()));
        for (int i = 0; i < kRows && firstMake + i < int(makes_.size()); i++) {
            const Make& m = makes_[size_t(firstMake + i)];
            const bool on = firstMake + i == make_;
            const int y = kListTop + i * kRow;
            c.Box(kMakeX, y, kMakeW - 10, kRow - 4, on ? kMain : kPanel);
            const std::string n = std::to_string(m.cars);
            c.Text(small, kMakeX + 10, y + 3, Fit(small, m.name, kMakeW - 40 - Canvas::Width(small, n)), on ? Grey(8) : firstMake + i < 1 ? kText : Grey(205));
            c.Text(small, kMakeX + kMakeW - 20, y + 3, n, on ? Grey(8) : kDim, 2);
        }
        Scroll(c, kMakeX + kMakeW - 4, firstMake, int(makes_.size()));
    }

    // The columns of the list; the one it is sorted by is lit.
    const int kListX = wide_ ? kMakeX : 282, kListW = wide_ ? 744 : 502, kPriceX = kListX + kListW - 16, kPowerX = kPriceX - 110, kYearX = kPowerX - (wide_ ? 190 : 58);
    const int nameX = kListX + (dealer_ ? 58 : 10), nameW = kYearX - 52 - nameX;
    const auto head = [&](int x, const char* s, int by) { c.Text(small, x, kTop + 6, s, sort_ == by ? kMain : kDim, by == kName ? 0 : 2); };
    head(nameX, "Car", kName), head(kYearX, "Year", kYear), head(kPowerX, PowerWord(), kPower), head(kPriceX, "$", kPrice);
    if (wide_) c.Text(small, kYearX + 60, kTop + 6, "Drive", kDim, 2), c.Text(small, kYearX + 130, kTop + 6, WeightWord(), kDim, 2);
    const int first = FirstRow(car_, int(list_.size()));
    for (int i = 0; i < kRows && first + i < int(list_.size()); i++) {
        const Car& car = cars_[size_t(list_[size_t(first + i)])];
        const bool on = first + i == car_;
        const int y = kListTop + i * kRow;
        Row(c, kListX, y, kListW - 8, kRow - 4, on);
        bool owned = false;
        for (int g = 0; g < garage_.count; g++) owned |= career::GarageCarAt(garage_, g).carId == car.id;
        if (owned) c.Box(kListX, y, 4, kRow - 4, kGood);
        const std::string price = Thousands(car.price);
        if (dealer_ && car.gt4) Badge(c, kListX + 10, y + 6);
        c.Text(small, nameX, y + 3, Fit(small, make_ == 0 && !wide_ ? car.name : car.shortName, nameW), kText);
        c.Text(small, kYearX, y + 3, car.year ? std::to_string(car.year) : "-", kDim, 2);
        if (wide_) c.Text(small, kYearX + 60, y + 3, kDrives[car.drive], kDim, 2), c.Text(small, kYearX + 130, y + 3, std::to_string(car.mass), kDim, 2);
        c.Text(small, kPowerX, y + 3, std::to_string(DisplayPower(car.power)), kDim, 2);
        c.Text(small, kPriceX, y + 3, price, car.price <= garage_.money ? kText : Rgb(196, 116, 100), 2);
    }
    if (list_.empty()) c.Text(small, kListX + 10, kListTop + 6, cars_.empty() && closed_ ? "This dealer has closed down for good." : cars_.empty() ? "None here now. Look at the private adverts on the map: USED CARS." : "No car here has that drive.", kDim);
    Scroll(c, kListX + kListW - 4, first, int(list_.size()));

    ShowroomStand(c);
    if (const Car* car = Current()) {
        int y = kCarY + kCarH + 12;
        const auto& f = Canvas::Width(medium, car->name) <= kCarW ? medium : small;
        c.Text(f, kCarX, y + (medium.height - f.height) / 2, Fit(f, car->name, kCarW), kText);
        y += 46;
        if (dealer_ && car->gt4) Badge(c, kCarX + kCarW - 50, kCarY + 10);
        const auto fact = [&](int column, int row, const char* what, const std::string& value) {
            const int x = kCarX + column * 150, at = y + row * 58;
            c.Text(small, x, at, what, kDim), c.Text(small, x, at + 24, value, kText);
        };
        fact(0, 0, "Power", std::to_string(DisplayPower(car->power)) + " " + PowerWord());
        fact(1, 0, "Weight", WeightText(car->mass));
        fact(2, 0, "Year", car->year ? std::to_string(car->year) : "-");
        const int ps = std::max(1, car->power);
        fact(0, 1, "Drive", kDrives[car->drive]);
        fact(1, 1, "Gearbox", car->gears > 0 ? std::to_string(car->gears) + "-speed" : "Racing");
        fact(2, 1, (std::string("Weight / ") + PowerWord()).c_str(), Format("%.1f ", LoadShown(car->mass, ps)) + WeightWord());
        y += 122;
        if (car->paints.size() > (car->paint >= 0 ? 0u : 1u)) {
            const std::string name = size_t(paint_) < car->paintNames.size() ? car->paintNames[size_t(paint_)] : "";
            c.Text(small, kCarX, y, Fit(small, (car->paint >= 0 ? "Colour" : Format("Colour %d / %d", paint_ + 1, int(car->paints.size()))) + (name.empty() ? "" : "   " + name), kCarW), kSteel);
        }
        if (car->paint >= 0) c.Text(small, kCarX, y + 26, (car->km ? "Checked, " + Thousands(car->km) + " km     " : std::string()) + "New: $" + Thousands(car->newPrice), kDim);
        Buy(c, kCarX, kCarX + kCarW, 606, Thousands(car->price), car->price <= garage_.money ? kText : kBad);
    }
    if (!message_.empty()) c.Text(small, kListX, kBottom + 6, message_, bad_ ? kBad : asked_ ? kMain : kGood);
    else c.Text(small, kListX, kBottom + 6, std::string("Sorted by ") + kSortNames[sort_] + (drive_ < 0 ? "" : std::string("     Only ") + kDrives[drive_] + ": " + kDriveNames[drive_]), kDim);

    if (used_) c.Text(small, kListX + kListW - 8, kBottom + 6, Format(days_ == 1 ? "Other cars tomorrow" : "Other cars in %d days", days_), kDim, 2);
    Footer(c, (wide_ ? "" : "{LB}{RB} make     ") + std::string(used_ || special_ ? "{U}car     {LT}{RT} page     " : "{U}car     {LT}{RT} page     {S}colour     ") + "{Y}sort     {View} drive     " +
                  (other_.empty() ? "" : "{Start} " + other_ + "     ") + "{A}look closer     {X}leave");
    return std::move(c.px);
}

void ShowroomStand(Canvas& c, int height) {
    // The stand: a dark wall, a lit floor, the car itself comes from the 3D view.
    for (int y = 0; y < height; y++)
        for (int x = 0; x < Showroom::kCarW; x++) {
            const double u = (x - Showroom::kCarW / 2.0) / (Showroom::kCarW / 2.0), v = double(y) / height, horizon = .52;
            double light = v < horizon ? 16 + 26 * v / horizon * (1 - .6 * u * u) : 46 - 26 * (v - horizon);
            if (v >= horizon) light += 34 * std::exp(-(u * u * 2.2 + (v - .74) * (v - .74) * 26));
            c.px[size_t(Showroom::kCarY + y) * Canvas::W + size_t(Showroom::kCarX + x)] = Grey(int(light));
        }
    c.Frame(Showroom::kCarX, Showroom::kCarY, Showroom::kCarW, height, kMainDark, 2);
}

menu::MenuCarProjection ShowroomView(double aspect, int yaw, const Showroom::Cell& cell) {
    const double wide = 16.0 / 9;
    const double scaleX = std::min(1.0, wide / aspect) * std::max(1.0, aspect * .75) * .75, scaleY = std::min(1.0, aspect / wide) * std::max(1.0, 1 / (aspect * .75));
    const auto x = [&](double p) { return int16_t(std::lround(256 + (p - 640) * scaleX * 8 / 15)); };
    const auto y = [&](double p) { return int16_t(std::lround(240 + (p - 360) * scaleY * 2 / 3)); };
    MenuItem viewport;
    viewport.x0 = x(cell.x), viewport.x1 = x(cell.x + cell.w), viewport.y0 = y(cell.y), viewport.y1 = y(cell.y + cell.h);
    menu::MenuCarCamera camera;
    camera.pitch = 130, camera.yaw = int16_t(yaw);
    return menu::MenuCarProject(viewport, camera, true);
}

} // namespace gt2game

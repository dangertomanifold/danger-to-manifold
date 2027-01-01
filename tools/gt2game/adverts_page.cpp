#include "gt2formats/semi_auto.h"
#include "adverts_page.h"
#include "game/career/movie_lines.h"

#include <algorithm>
#include <cmath>
#include <map>

#include "game/career/achievements.h"
#include "game/career/tuning.h"
#include "gt2formats/backyard_mods.h"
#include "gt2formats/car_info.h"
#include "gt2formats/car_prices.h"
#include "gt2formats/car_versions.h"
#include "gt2formats/gtmode_tables.h"
#include "gt2formats/units.h"
#include "page_canvas.h"
#include "showroom_page.h"

namespace gt2game {
using namespace gt2;
using namespace page;

namespace {
std::set<uint32_t>& Inspected() { // for as long as the game runs
    static std::set<uint32_t> seen;
    return seen;
}
std::set<uint32_t>& Tried() { // driven round the block
    static std::set<uint32_t> seen;
    return seen;
}
std::set<uint32_t>& Scanned() {
    static std::set<uint32_t> seen;
    return seen;
}
constexpr const char* kSortNames[] = {"newest", "price", "year", "mileage"};
constexpr const char* kShowNames[] = {"All adverts", "Under $3,000", "Over $20,000", "Modified", "Stock", "Spares or repair"};
std::string MakeOf(const std::string& name) { // the first word, two for some
    for (const char* two : {"Alfa Romeo", "Aston Martin", "Land Rover", "De Tomaso"}) if (name.starts_with(two)) return two;
    return name.substr(0, name.find(' '));
}
std::string Lower(std::string s) {
    for (char& ch : s) if (ch >= 'A' && ch <= 'Z') ch = char(ch + 32);
    return s;
}
std::string Fit(const font::Font& f, std::string s, int width) {
    s = gt2::lang::Tr(s);
    if (Canvas::Width(f, s) <= width) return s;
    if (gt2::BriefGearbox(s) && Canvas::Width(f, s) <= width) return s;
    while (!s.empty() && Canvas::Width(f, s + "...") > width) {
        s.pop_back();
        while (!s.empty() && (uint8_t(s.back()) & 0xC0) == 0x80) s.pop_back(); // no half characters
    }
    return s + "...";
}
int Wrapped(Canvas& c, const font::Font& f, int x, int y, int width, std::string_view s, uint32_t colour, int bottom) { // returns the y below
    s = gt2::lang::Tr(s);
    while (!s.empty() && y + f.height <= bottom) {
        size_t end = s.size();
        while (end != std::string_view::npos && end > 0 && Canvas::Width(f, s.substr(0, end)) > width) end = s.rfind(' ', end - 1);
        if (end == std::string_view::npos || end == 0) end = s.size();
        c.Text(f, x, y, s.substr(0, end), colour);
        s.remove_prefix(std::min(s.size(), end + 1));
        y += f.height + 2;
    }
    return y;
}
int LinesOf(const font::Font& f, std::string_view s, int width) { // as Wrapped breaks them
    int n = 0;
    for (; !s.empty(); n++) {
        size_t end = s.size();
        while (end != std::string_view::npos && end > 0 && Canvas::Width(f, s.substr(0, end)) > width) end = s.rfind(' ', end - 1);
        if (end == std::string_view::npos || end == 0) end = s.size();
        s.remove_prefix(std::min(s.size(), end + 1));
    }
    return n;
}
// The seller's words in their quotes; what does not fit ends with dots.
int Quoted(Canvas& c, const font::Font& f, int x, int y, int width, std::string_view words, uint32_t colour, int bottom) {
    const int room = (bottom - y + 2) / (f.height + 2);
    if (room < 1) return y;
    std::string s = "\"" + std::string(gt2::lang::Tr(words)) + "\"";
    if (LinesOf(f, s, width) > room) {
        s.pop_back();
        do s.resize(s.rfind(' ')); while (LinesOf(f, s + "...\"", width) > room && s.find(' ') != s.npos);
        while (!s.empty() && (s.back() == '.' || s.back() == ',')) s.pop_back();
        s += "...\"";
    }
    return Wrapped(c, f, x, y, width, s, colour, bottom);
}
// A list of parts: whole names only, and how many more there are when they do not all fit.
int Names(Canvas& c, const font::Font& f, int x, int y, int width, const std::vector<std::string>& names, uint32_t colour, int bottom) {
    const int room = (bottom - y + 2) / (f.height + 2);
    for (size_t n = names.size(); n > 0; n--) {
        std::string list;
        for (size_t i = 0; i < n; i++) list += (i ? ", " : "") + std::string(gt2::lang::Tr(names[i]));
        if (n < names.size()) list += " " + std::string(gt2::lang::Tr(Format("and %d more", int(names.size() - n))));
        if (LinesOf(f, list, width) <= room) return Wrapped(c, f, x, y, width, list, colour, bottom);
    }
    if (room < 1 || names.empty()) return y;
    return c.Text(f, x, y, Fit(f, names[0], width), colour), y + f.height + 2;
}
} // namespace

bool ForAdverts(const career::CareerData& data, uint32_t car, const std::string& name, int gears) {
    constexpr int kCheapest = 2000, kDearest = 90000; // in the class of the tables: nobody sells a racing car in the paper
    const int table = career::ClassPrice(data.tables, car);
    if (table < kCheapest || table > kDearest) return false;
    if (gears >= 0) return gears >= 3 && name.find("oncept") == std::string::npos;
    const auto row = FindCatalogueRow(data.tables, car);
    return row && !CarCatalogueAt(data.tables, *row).raceCar;
}

std::vector<career::AdvertCar> AdvertCars(const career::CareerData& data, const MenuPages& pages) {
    std::vector<career::AdvertCar> cars;
    std::set<uint32_t> known;
    for (const auto& s : pages.ShowroomCars()) {
        known.insert(s.id);
        const bool own = s.make == pages.ShowroomOwnBrand();
        std::string name;
        for (const char ch : s.name) if (ch != ' ' || (!name.empty() && name.back() != ' ')) name += ch;
        const int table = career::ClassPrice(data.tables, s.id);
        if (s.twin || !ForAdverts(data, s.id, name, s.gears)) continue;
        cars.push_back({s.id, name, CarYear(s.id, name, s.year), s.price, prices::Used(s.id, table), own});
    }
    for (uint32_t i = 0; i < CarCatalogueCount(data.tables); i++) { // the disc's
        const auto row = CarCatalogueAt(data.tables, i);
        const auto* info = known.contains(row.spec.carId) || WithdrawnCar(row.spec.carId) ? nullptr : data.cars.Find(row.spec.carId);
        if (!info || !ForAdverts(data, row.spec.carId, info->name, -1) || !CatalogueCarConfig(data.tables, row.spec.carId)) continue;
        cars.push_back({row.spec.carId, info->name, CarYear(row.spec.carId, info->name, row.year ? (row.year < 30 ? 2000 : 1900) + row.year : 0), career::CataloguePrice(data.tables, row.spec.carId), prices::Used(row.spec.carId, int(row.price)), false});
    }
    return cars;
}

AdvertsPage::AdvertsPage(career::GarageBlock& garage, uint32_t day, const career::CareerData& data, const MenuPages& pages, PartName partName)
    : garage_(garage), day_(day), data_(data), partName_(std::move(partName)), cars_(AdvertCars(data, pages)) {
    ReadPaper();
    std::map<std::string, std::string> all;
    for (const auto& c : cars_) all.emplace(Lower(MakeOf(c.name)), MakeOf(c.name));
    for (const auto& [key, name] : all) wantedMakes_.push_back(name);
}

void AdvertsPage::ReadPaper() {
    adverts_ = career::AdvertsOn(day_, cars_, data_);
    make_ = show_ = 0;
    makes_ = {"All makes"};
    std::map<std::string, std::string> makes;
    for (const auto& a : adverts_) makes.emplace(Lower(MakeOf(a.name)), MakeOf(a.name));
    for (const auto& [key, name] : makes) makes_.push_back(name);
    Build(0);
}

int AdvertsPage::First() const { return std::clamp(selected_ - kRows / 2, 0, std::max(0, int(list_.size()) - kRows)); }

void AdvertsPage::Ready() {
    for (int i = First(), n = 0; i < int(list_.size()) && n < kRows; n++) {
        if (career::Complete(adverts_[size_t(list_[size_t(i)])], data_)) i++;
        else list_.erase(list_.begin() + i);
    }
    selected_ = std::clamp(selected_, 0, std::max(0, int(list_.size()) - 1));
}

void AdvertsPage::Build(uint32_t keep) {
    list_.clear();
    const std::string make = Lower(makes_[size_t(make_)]);
    for (size_t i = 0; i < adverts_.size(); i++) {
        const auto& a = adverts_[i];
        const bool fits = show_ == kBargains ? a.price < 3000 : show_ == kDream ? a.price > 20000 : show_ == kModded ? a.modded && !a.spares : show_ == kStock ? !a.modded && !a.spares : show_ == kSpares ? a.spares : true;
        if (fits && (!make_ || Lower(MakeOf(a.name)) == make)) list_.push_back(int(i));
    }
    const auto key = [&](int i) { const auto& a = adverts_[size_t(i)]; return sort_ == kPrice ? a.price : sort_ == kYear ? -a.year : sort_ == kKm ? a.km : a.answer ? -1 : a.since; };
    std::stable_sort(list_.begin(), list_.end(), [&](int a, int b) { return key(a) < key(b); });
    selected_ = 0;
    for (size_t i = 0; i < list_.size(); i++) if (adverts_[size_t(list_[i])].number == keep) selected_ = int(i);
    Ready(), Quiet();
}

void AdvertsPage::BuildWanted() {
    wantedList_.clear(), wantedCar_ = 0;
    if (wantedMakes_.empty()) return;
    const std::string make = Lower(wantedMakes_[size_t(wantedMake_)]);
    for (size_t i = 0; i < cars_.size(); i++) if (Lower(MakeOf(cars_[i].name)) == make) wantedList_.push_back(int(i));
    std::stable_sort(wantedList_.begin(), wantedList_.end(), [&](int a, int b) { return cars_[size_t(a)].name < cars_[size_t(b)].name; });
}
void AdvertsPage::OpenWanted() {
    if (const auto* a = Current()) // the make that is looked at
        for (size_t i = 0; i < wantedMakes_.size(); i++) if (Lower(wantedMakes_[i]) == Lower(MakeOf(a->name))) wantedMake_ = int(i);
    BuildWanted(), Quiet(), wantedOpen_ = true;
}
bool AdvertsPage::CloseWanted() {
    if (!wantedOpen_) return false;
    wantedOpen_ = false, Quiet();
    return true;
}
uint32_t AdvertsPage::ShownCar() const {
    if (wantedOpen_) return wantedList_.empty() ? 0 : cars_[size_t(wantedList_[size_t(wantedCar_)])].id;
    return Current() ? Current()->carId : 0;
}

void AdvertsPage::MoveOffer(int by) {
    const auto* a = Current();
    if (wantedOpen_ || !a || bought_.contains(a->number) || career::HungUp(a->number)) return;
    const int step = std::max(50, int(std::lround(a->asked / 40.0 / 50)) * 50), least = (a->asked * 2 / 5 + 49) / 50 * 50;
    const int to = std::max(least, (offer_ ? offer_ : a->price) + by * step);
    Quiet();
    if (a->firm) return void(message_ = "He does not haggle any more.");
    offer_ = to >= a->price ? 0 : to;
}

bool AdvertsPage::Move(int by) {
    if (wantedOpen_) {
        const int to = std::clamp(wantedCar_ + by, 0, std::max(0, int(wantedList_.size()) - 1));
        if (to == wantedCar_) return false;
        wantedCar_ = to, Quiet();
        return true;
    }
    const int to = std::clamp(selected_ + by, 0, std::max(0, int(list_.size()) - 1));
    if (to == selected_) return false;
    selected_ = to;
    Ready(), Quiet();
    return true;
}
bool AdvertsPage::MoveMake(int by) {
    if (wantedOpen_) {
        const int many = int(wantedMakes_.size());
        if (many < 2) return false;
        wantedMake_ = ((wantedMake_ + by) % many + many) % many;
        BuildWanted(), Quiet();
        return true;
    }
    const int n = int(makes_.size());
    if (n < 2) return false;
    make_ = ((make_ + by) % n + n) % n;
    Build(0);
    return true;
}
void AdvertsPage::NextSort() { if (wantedOpen_) return; sort_ = (sort_ + 1) % kSorts, Build(0); }
void AdvertsPage::NextShow() { if (wantedOpen_) return; show_ = (show_ + 1) % kShows, Build(0); }

void AdvertsPage::Inspect() {
    const auto* a = Current();
    if (wantedOpen_ || !a || bought_.contains(a->number) || career::HungUp(a->number)) return;
    asked_ = false, bad_ = false, said_.clear();
    if (Inspected().contains(a->number)) return;
    seen_.insert(a->number);
    if (Scanned().insert(a->number).second) return message_.clear();
    if (garage_.money < career::kInspection) {
        bad_ = true, message_ = "Not enough money.";
        return;
    }
    garage_.money -= career::kInspection;
    Inspected().insert(a->number);
    worn_ = std::max({a->wear.engine, a->wear.turbo, a->wear.clutch}) > .5;
    if (a->spares) return void(message_ = "Mechanic: the engine is dead. It needs the Workshop.");
    if (const auto faults = wear::FaultsOf(a->wear, DynoPartsOf(data_.tables, a->car.config)); !faults.empty()) {
        worn_ = true, message_ = "Mechanic: " + std::string(faults[0].name) + (faults.size() > 1 ? ", " + std::string(faults[1].label) : "") + ".";
        return;
    }
    message_ = worn_ ? "The mechanic shakes his head. See the figures." : "The mechanic says it is a decent car.";
}

bool AdvertsPage::CanDrive() {
    const auto* a = Current();
    if (wantedOpen_ || !a) return false;
    asked_ = worn_ = false, said_.clear(), bad_ = true;
    if (bought_.contains(a->number)) message_ = "It is yours. Race it.";
    else if (career::HungUp(a->number)) message_ = "He does not talk to you any more.";
    else if (a->spares) message_ = "It does not start. No test drive.";
    else return bad_ = false, message_.clear(), true;
    return false;
}

void AdvertsPage::Driven(bool wholeWay) {
    const auto* a = Current();
    if (!a) return;
    if (!wholeWay) return bad_ = true, void(message_ = "Once round the block shows more.");
    bad_ = false, Tried().insert(a->number);
    const auto felt = career::FeltOf(*a, data_);
    worn_ = !felt.empty(), message_ = felt.empty() ? "It drives well." : Format(felt.size() == 1 ? "You felt %d fault. He will hear about it." : "You felt %d faults. He will hear about them.", int(felt.size()));
}

void AdvertsPage::Left() const { // a liar was found out, and he keeps his car
    for (const auto& a : adverts_)
        if (seen_.contains(a.number) && a.ready && !a.honest && !a.spares && !bought_.contains(a.number)) career::feats::Unlock(career::feats::kNotToday);
}

void AdvertsPage::Accept() {
    if (wantedOpen_) {
        bad_ = false;
        const uint32_t car = ShownCar();
        if (!car) return;
        const auto placed = career::WantedOn(day_);
        const auto refuse = [&](std::string why) { asked_ = false, bad_ = true, message_ = std::move(why); };
        if (std::any_of(placed.begin(), placed.end(), [&](const auto& w) { return w.carId == car; })) return refuse("Your advert for it is in the paper.");
        if (placed.size() >= size_t(career::kWantedAtOnce)) return refuse(Format("The paper takes %d of your adverts at a time.", career::kWantedAtOnce));
        if (garage_.money < career::kWantedPrice) return refuse("Not enough money.");
        if (!asked_) return asked_ = true, void(message_ = Format("Advert for $%d? Press again to confirm.", career::kWantedPrice));
        asked_ = false;
        if (!career::PlaceWanted(garage_, car, day_)) return refuse("The paper did not take it.");
        message_ = "It is in. Sellers answer within a few days.";
        return;
    }
    auto* a = Current() ? &adverts_[size_t(list_[size_t(selected_)])] : nullptr;
    if (!a) return;
    bad_ = worn_ = false;
    if (career::HungUp(a->number)) return bad_ = true, void(message_ = "He does not talk to you any more.");
    if (offer_) { // first it is said
        if (offer_ > garage_.money) return bad_ = true, void(message_ = "You do not have that much.");
        const auto reply = career::Haggle(*a, offer_, Scanned().contains(a->number), Inspected().contains(a->number), data_, Tried().contains(a->number));
        offer_ = 0, said_ = reply.words, asked_ = false;
        const std::string now = "$" + Thousands(a->price);
        switch (reply.kind) {
        case career::Reply::kDeal: asked_ = true, message_ = "Deal at " + now + ". Press again to buy."; break;
        case career::Reply::kCounter: message_ = (a->firm ? "His last word: " : "He wants ") + now + "."; break;
        case career::Reply::kNo: message_ = (a->firm ? "It stays at " : "He still wants ") + now + "."; break;
        case career::Reply::kInsulted: bad_ = true, message_ = "He is offended. This car is gone."; break;
        }
        return;
    }
    if (bought_.contains(a->number)) {
        career::SelectCar(garage_, int16_t(garage_.count - 1));
        message_ = a->spares ? "It does not start. Take it to the Workshop." : "You are driving it now.";
        return;
    }
    const int32_t check = career::CanBuy(garage_, a->price);
    if (check != 1) {
        asked_ = false, bad_ = true;
        if (check == -1) career::lines::Say(career::lines::kAfford);
        message_ = check == -2 ? "Your garage is full. Sell a car first." : "You need $" + Thousands(a->price - garage_.money) + " more.";
        return;
    }
    if (!asked_) {
        asked_ = true, said_.clear();
        message_ = "Buy for $" + Thousands(a->price) + "? Press again to confirm.";
        return;
    }
    asked_ = false, said_.clear();
    if (career::BuyAdvert(garage_, *a, day_, data_) != 1) {
        bad_ = true, message_ = "The car could not be bought.";
        return;
    }
    career::lines::Bought(career::GarageCarAt(garage_, garage_.count - 1), a->price);
    career::feats::AfterPurchase(career::GarageCarAt(garage_, garage_.count - 1), a->spares, !a->honest && !a->spares, !wear::FaultsOf(a->wear, DynoPartsOf(data_.tables, a->car.config)).empty(), a->price < a->asked);
    bought_.clear(); // "once more" is for the last one only
    bought_.insert(a->number);
    Inspected().insert(a->number);
    if (garage_.currentCar < 0) career::SelectCar(garage_, int16_t(garage_.count - 1));
    message_ = a->spares ? "Yours now, on a trailer. It needs the Workshop." : "Yours now. Press again to drive it.";
}

int AdvertsPage::Facts(Canvas& c, int y, uint32_t car, const std::string& name, int year) const {
    constexpr const char* kDriven[] = {"rear-wheel drive", "front-wheel drive", "four-wheel drive", "mid engine, rear drive", "rear engine, rear drive"};
    constexpr int x = Showroom::kCarX, width = Showroom::kCarW, line = font::kSmall.height + 2;
    const auto& f = font::kSmall;
    std::string title = FullCarName(car, name);
    if (year && CarYear(0, title, 0) != year) title += ", " + std::to_string(year); // most names end with it
    y = Wrapped(c, f, x, y, width, title, kText, y + 2 * line);
    const auto config = CatalogueCarConfig(data_.tables, car);
    const auto facts = config ? FiguresOf(data_, *config, texts_) : std::nullopt;
    if (!facts) return y;
    const auto row = [&](const std::vector<std::pair<std::string, uint32_t>>& parts) { // side by side, closer when they are long
        int all = 0, gap = 18;
        for (const auto& [s, colour] : parts) all += Canvas::Width(f, gt2::lang::Tr(s));
        if (parts.size() > 1) gap = std::clamp((width - all) / int(parts.size() - 1), 8, 18);
        int at = x;
        for (const auto& [s, colour] : parts) {
            if (at >= x + width - 20) break;
            const std::string fitted = Fit(f, s, x + width - at);
            c.Text(f, at, y, fitted, colour), at += Canvas::Width(f, fitted) + gap;
        }
        y += line;
    };
    std::vector<std::pair<std::string, uint32_t>> engine;
    if (facts->cc) engine.emplace_back(facts->rotors ? std::to_string(facts->cc) + " x " + std::to_string(facts->rotors) + " cc" : Thousands(facts->cc) + " cc", kSteel);
    if (!facts->engine.empty()) engine.emplace_back(facts->engine, kSteel);
    if (!facts->air.empty() && facts->air != "Natural") engine.emplace_back(facts->air, kSteel);
    if (!engine.empty()) row(engine);
    std::vector<std::pair<std::string, uint32_t>> drive{{kDriven[facts->drive], Grey(200)}};
    const std::string box = BoxOf(car, name);
    if (facts->gears > 2 || box != "AUTOMATIC") drive.emplace_back(facts->gears ? std::to_string(facts->gears) + "-speed" : "Racing", Grey(200)); // a CVT has none to count
    if (!box.empty()) drive.emplace_back(box, box == "AUTOMATIC" ? kMain : Grey(200));
    row(drive);
    row({{WeightText(facts->mass), Grey(200)}, {facts->abs == abs::State::kNone ? "No ABS" : "ABS", facts->abs == abs::State::kNone ? kMain : Grey(200)}, {"Factory: " + std::to_string(DisplayPower(facts->power)) + " " + PowerWord(), Grey(200)}});
    return y + 3;
}

std::vector<uint32_t> AdvertsPage::Draw() const {
    Canvas c;
    const auto &small = font::kSmall, &medium = font::kMedium;
    if (wantedOpen_) return DrawWanted(c), std::move(c.px);
    const int answers = int(std::count_if(adverts_.begin(), adverts_.end(), [&](const auto& x) { return x.answer && !bought_.contains(x.number) && !career::HungUp(x.number); }));
    const int mine = int(career::WantedOn(day_).size());
    Header(c, "USED CARS", answers ? Format(answers == 1 ? "%d answer to your WANTED advert" : "%d answers to your WANTED adverts", answers) : mine ? std::string("Your WANTED advert is in the paper") : Format("%d private adverts, new ones every day", int(adverts_.size())), garage_.money);
    constexpr int kX = 40, kW = 740, kBar = 74, kTop = 110, kRow = 64, kSideX = Showroom::kCarX, kSideW = Showroom::kCarW;
    c.Text(small, kX + 4, kBar, "{LB}{RB}" + makes_[size_t(make_)], make_ ? kMain : kText);
    c.Text(small, kX + 246, kBar, std::string("{View}") + kShowNames[show_], show_ ? kMain : kText);
    c.Text(small, kX + 484, kBar, std::string("{Start}") + kSortNames[sort_], kText);
    c.Text(small, kX + kW - 14, kBar, list_.empty() ? "0" : Format("%d of %d", selected_ + 1, int(list_.size())), kDim, 2);
    const int first = First();
    for (int row = 0; row < kRows && first + row < int(list_.size()); row++) {
        const auto& a = adverts_[size_t(list_[size_t(first + row)])];
        const bool on = first + row == selected_, sold = bought_.contains(a.number), gone = career::HungUp(a.number);
        const int y = kTop + row * kRow;
        Row(c, kX, y, kW - 10, kRow - 6, on);
        const int right = kX + kW - 24;
        c.Text(small, kX + 14, y + 4, Fit(small, FullCarName(a.carId, a.name), a.since ? 520 : 460), kText);
        if (a.answer) c.Text(small, right - 110, y + 4, "WANTED", kMain, 2);
        else if (!a.since) c.Text(small, right - 110, y + 4, "NEW", kGood, 2);
        c.Text(small, right, y + 4, sold ? "SOLD" : gone ? "HUNG UP" : "$" + Thousands(a.price), sold ? kGood : gone ? kBad : a.price <= garage_.money ? kText : kBad, 2);
        const int mods = int(a.parts.size());
        c.Text(small, kX + 14, y + 30, (a.year ? std::to_string(a.year) + "    " : std::string()) + Thousands(a.km) + " km    " + std::to_string(DisplayPower(a.power)) + " " + PowerWord(), kDim);
        const int yard = int(a.backyard.size());
        const std::string said = a.spares ? "SPARES OR REPAIR" : yard ? (mods ? Format("%d + ", mods) : std::string()) + Format(yard == 1 ? "%d backyard mod" : "%d backyard mods", yard) : mods ? Format(mods == 1 ? "%d mod" : "%d mods", mods) : "stock";
        c.Text(small, right, y + 30, said, a.spares ? kBad : yard ? kMain : mods ? kSteel : kDim, 2);
    }
    if (list_.empty()) c.Text(medium, kX, kTop + 6, "No such adverts today.", kDim);
    if (const auto* a = Current(); a && !bought_.contains(a->number)) { // the talk with him, under the list
        constexpr int kTalk = 628;
        if (!said_.empty()) c.Text(small, kX + 4, kTalk, Fit(small, "\"" + said_ + "\"", kW - 20), bad_ ? kBad : kText);
        else if (offer_) c.Text(small, kX + 4, kTalk, "{S}Your offer: $" + Thousands(offer_) + "    he wants $" + Thousands(a->price) + "    {A}say it", kMain);
        else if (career::HungUp(a->number)) c.Text(small, kX + 4, kTalk, "He does not talk to you any more.", kDim);
        else if (a->price < a->asked) c.Text(small, kX + 4, kTalk, "$" + Thousands(a->price) + (a->firm ? " is his last word, down from $" : " now, down from $") + Thousands(a->asked), kGood);
        else c.Text(small, kX + 4, kTalk, a->firm ? "He does not haggle any more." : "{S}haggle: make a lower offer", kDim);
    }
    if (const int count = int(list_.size()); count > kRows) {
        const int height = kRow * kRows - 6, bar = std::max(24, height * kRows / count);
        c.Box(kX + kW - 4, kTop, 4, height, kLine), c.Box(kX + kW - 4, kTop + (height - bar) * first / (count - kRows), 4, bar, kMain);
    }

    ShowroomStand(c, kCarH);
    if (const auto* a = Current()) {
        const bool seen = Inspected().contains(a->number), scanned = seen || Scanned().contains(a->number);
        const int line = small.height + 2, barY = 572, scanY = barY - 2 * line - 6, bottom = scanned ? scanY - 4 : Tried().contains(a->number) ? barY - 4 : barY + 10;
        const int parts = int(!a->parts.empty()) + int(!a->backyard.empty());
        int y = Facts(c, Showroom::kCarY + kCarH + 8, a->carId, a->name, a->year);
        y = Quoted(c, small, kSideX, y, kSideW, a->words, Grey(160), std::min(bottom - parts * (line + 3), y + 3 * line)) + 3;
        std::vector<std::string> bought, made;
        for (int k : a->parts) bought.push_back(partName_(a->carId, k));
        for (int m : a->backyard) made.emplace_back(backyard::NameOf(m));
        if (!bought.empty()) {
            const int lines = scanned || !made.empty() ? 1 : 3;
            y = Names(c, small, kSideX, y, kSideW, bought, kSteel, std::min(bottom, y + lines * line)) + 3;
        }
        if (!made.empty()) Names(c, small, kSideX, y, kSideW, made, kMain, scanned ? std::min(bottom, y + line) : bottom);
        if (scanned) {
            int at = scanY;
            for (const auto& l : career::ScanOf(*a, data_)) c.Text(small, kSideX, at, Fit(small, l.text, kSideW), l.level == 2 ? kBad : l.level ? kMain : kGood), at += line;
        }
        if (seen) {
            const std::pair<const char*, double> marks[] = {{"Engine", a->wear.engine}, {"Clutch", a->wear.clutch}, {"Oil", a->wear.oil}, {"Turbo", a->wear.turbo}};
            const bool turbo = DynoPartsOf(data_.tables, a->car.config).Turbo();
            const std::pair<const char*, double> all[] = {marks[0], marks[1], marks[2], {a->chassis.old ? "Old tyres" : "Tyres", std::max(a->chassis.front, a->chassis.rear)}, {"Brakes", std::max(a->chassis.pads, a->chassis.discs)}, marks[3]};
            for (int i = 0; i < (turbo ? 6 : 5); i++) {
                const int x = kSideX + i % 3 * 152, at = barY + i / 3 * 30, good = int(std::lround((1 - all[i].second) * 100));
                const uint32_t colour = good >= 60 ? kGood : good >= 30 ? kWarn : kBad;
                c.Text(small, x, at, all[i].first, kDim);
                c.Text(small, x + 142, at, std::to_string(good) + "%", colour, 2);
                c.Box(x, at + 24, 142, 3, kLine), c.Box(x, at + 24, 142 * good / 100, 3, colour);
            }
            std::string list; // the others, only the bad ones
            for (const auto& n : chassis::NotesOf(a->chassis, DynoPartsOf(data_.tables, a->car.config).diesel))
                if (n.kind >= chassis::kFirstMore) list += (list.empty() ? "Worn: " : ", ") + std::string(chassis::MoreName(n.kind - chassis::kFirstMore, DynoPartsOf(data_.tables, a->car.config).diesel));
            if (message_.empty() && !list.empty()) c.Text(small, kSideX, 634, Fit(small, list, kSideW), kBad);
        } else if (Tried().contains(a->number)) {
            std::string list;
            for (const auto& f : career::FeltOf(*a, data_)) list += (list.empty() ? "Test drive: " : ", ") + f;
            Wrapped(c, small, kSideX, barY, kSideW, list.empty() ? "Test drive: nothing wrong" : list, list.empty() ? kGood : kBad, barY + 2 * line);
        } else c.Text(small, kSideX, barY + 14, scanned ? Format("{Y}call a mechanic, $%d", career::kInspection) : "{Y}plug in your scanner", kMain);
    }
    if (!message_.empty()) c.Text(small, kSideX, 634, Fit(small, message_, kSideW), bad_ ? kBad : asked_ || worn_ ? kMain : kGood);
    Footer(c, std::string("{U}car     {LT}{RT} page     {S}offer     ") + (offer_ ? "{A}say it" : "{A}buy") + "     {R3}test drive     {B}WANTED     {X}leave");
    return std::move(c.px);
}

void AdvertsPage::DrawWanted(Canvas& c) const {
    const auto& small = font::kSmall;
    Header(c, "WANTED", "Your own advert: the sellers come to you", garage_.money);
    constexpr int kX = 40, kW = 740, kTop = 110, kRow = 42, kLines = 12, kSideX = Showroom::kCarX, kSideW = Showroom::kCarW;
    const auto placed = career::WantedOn(day_);
    const int count = int(wantedList_.size()), first = std::clamp(wantedCar_ - kLines / 2, 0, std::max(0, count - kLines));
    if (!wantedMakes_.empty()) c.Text(small, kX + 4, 74, "{LB}{RB}" + wantedMakes_[size_t(wantedMake_)], kMain);
    c.Text(small, kX + kW - 14, 74, count ? Format("%d of %d", wantedCar_ + 1, count) : "0", kDim, 2);
    for (int row = 0; row < kLines && first + row < count; row++) {
        const auto& car = cars_[size_t(wantedList_[size_t(first + row)])];
        const int y = kTop + row * kRow;
        Row(c, kX, y, kW - 10, kRow - 4, first + row == wantedCar_);
        c.Text(small, kX + 14, y + 6, Fit(small, FullCarName(car.id, car.name), 560), kText);
        const bool mine = std::any_of(placed.begin(), placed.end(), [&](const auto& w) { return w.carId == car.id; });
        if (mine) c.Text(small, kX + kW - 24, y + 6, "in the paper", kMain, 2);
        else if (car.year) c.Text(small, kX + kW - 24, y + 6, std::to_string(car.year), kDim, 2);
    }
    if (count > kLines) {
        const int height = kRow * kLines - 4, bar = std::max(24, height * kLines / count);
        c.Box(kX + kW - 4, kTop, 4, height, kLine), c.Box(kX + kW - 4, kTop + (height - bar) * first / (count - kLines), 4, bar, kMain);
    }
    ShowroomStand(c, kCarH);
    int y = Showroom::kCarY + kCarH + 8;
    if (count) {
        const auto& car = cars_[size_t(wantedList_[size_t(wantedCar_)])];
        y = Facts(c, y, car.id, car.name, car.year);
        c.Text(small, kSideX, y, "Usually about $" + Thousands(int(std::lround(car.used / 100.0)) * 100), kDim), y += 34;
    }
    y = Wrapped(c, small, kSideX, y, kSideW, Format("Costs $%d. One to three people with this car answer within a few days. Some of them lie, as always.", career::kWantedPrice), Grey(200), 560) + 8;
    for (const auto& w : placed) {
        const auto car = std::find_if(cars_.begin(), cars_.end(), [&](const auto& x) { return x.id == w.carId; });
        const int n = int(std::count_if(adverts_.begin(), adverts_.end(), [&](const auto& a) { return a.answer && a.carId == w.carId; }));
        if (car == cars_.end() || y > 604) continue;
        const std::string say = n ? Format(n == 1 ? "%d answer" : "%d answers", n) : "no answer yet";
        c.Text(small, kSideX, y, Fit(small, FullCarName(car->id, car->name) + (car->year ? "  " + std::to_string(car->year) : ""), kSideW - 20 - Canvas::Width(small, say)), kMain), c.Text(small, kSideX + kSideW, y, say, n ? kGood : kDim, 2), y += 28;
    }
    if (!message_.empty()) c.Text(small, kSideX, 634, Fit(small, message_, kSideW), bad_ ? kBad : asked_ ? kMain : kGood);
    Footer(c, "{U}car     {LT}{RT} page     {LB}{RB} make     {A}place the advert     {X}back");
}

} // namespace gt2game

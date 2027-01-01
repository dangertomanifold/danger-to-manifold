#include "game/career/adverts.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <map>
#include <memory>
#include <random>
#include <sstream>
#include <stdexcept>

#include "game/career/advert_words.h"
#include "game/career/car_history.h"
#include "game/career/tuning.h"
#include "gt2formats/backyard_mods.h"
#include "gt2formats/car_info.h"
#include "gt2formats/dyno_tune.h"

namespace gt2::career {
namespace {
std::string Mark(uint32_t number) { return "advert " + std::to_string(number); }

class Dice { // the same everywhere, unlike the library's distributions
public:
    explicit Dice(uint32_t seed) : random_(seed) { random_.discard(8); }
    double Roll() { return random_() / 4294967296.0; }
    double Between(double a, double b) { return a + (b - a) * Roll(); }
    size_t Of(size_t n) { return std::min(n - 1, size_t(Roll() * double(n))); }
    template <class T, size_t N> T Pick(const T (&list)[N]) { return list[Of(N)]; }
private:
    std::mt19937 random_;
};

struct Bench { // one car, with money for everything
    explicit Bench(const CareerData& d) : data(d), garage(std::make_unique<GarageBlock>()), sheet(std::make_unique<TuneSheet>()), scratch(0x400, 0) {}
    bool Take(uint32_t id, uint8_t paint) {
        garage->count = 0, garage->money = 100000000;
        return BuyCar(*garage, id, paint, 0, data, *sheet, BuildScratch{scratch.data()}) == 1;
    }
    GarageCar& Car() { return GarageCarAt(*garage, 0); }
    bool Fit(int kind) {
        if (PartRow(data.tables, kind, Car().carId) < 0 || PartPurchaseCheck(*garage, 0, kind, data.tables) != 1) return false;
        BuyPart(*garage, 0, kind, data.tables);
        LoadCarSheet(*sheet, Car(), data.tables);
        return FitPart(*garage, 0, kind, Car().paint, *sheet, 0, data, BuildScratch{scratch.data()}) == 1;
    }
    void Store() {
        LoadCarSheet(*sheet, Car(), data.tables);
        StoreCarSheet(Car(), *sheet, data.tables, BuildScratch{scratch.data()});
    }
    const CareerData& data;
    std::unique_ptr<GarageBlock> garage;
    std::unique_ptr<TuneSheet> sheet;
    std::vector<uint8_t> scratch;
};

// Neighbours in the paper do not say the same: the number, not the dice, walks through a list.
template <size_t N> const char* Said(const char* const (&list)[N], uint32_t number, uint32_t salt) { return list[(number % 128 * 53 + number / 128 * 29 + salt * 17) % N]; }
constexpr size_t kLongest = 120; // three lines of the page

std::string Words(Dice& d, const Advert& a, bool turbo, bool honest) {
    const auto say = [&](std::string& s, const std::string& more) { if (s.size() + more.size() < (a.mapped > 0 ? kLongest * 5 / 6 : kLongest)) s += (s.empty() ? "" : " ") + more; };
    const uint32_t n = a.number;
    const bool tired = std::max({a.wear.engine, a.wear.clutch, turbo ? a.wear.turbo : 0.0}) > .5 || a.erased || a.realKm > a.km;
    std::string s;
    if (a.spares) {
        s = Said(words::kSpares, n, 0);
        if (d.Roll() < .5) say(s, Said(words::kEnds, n, 1));
        return s;
    }
    const bool gem = honest && a.wear.engine < .12 && a.wear.clutch < .12;
    if (gem || (!honest && d.Roll() < .15)) s = Said(words::kGems, n, 0); // a trap may sound like one
    else if (d.Roll() < .3) s = Said(words::kWorld, n, 0);
    else if (d.Roll() < .55) s = Said(words::kStarts, n, 0);
    else if (a.parts.empty()) s = a.year && a.year < 1980 ? Said(words::kClassic, n, 0) : Said(words::kStock, n, 0);
    else if (turbo && std::any_of(a.parts.begin(), a.parts.end(), [](int k) { return k >= 0x2E; })) s = Said(words::kTurbo, n, 0);
    else s = Said(words::kTuned, n, 0);
    if (a.mapped > 0) { // he always says so: instead of the start, or after it where there is room
        const std::string map = d.Roll() < .2 ? Said(words::kMapAny, n, 3) : a.mapped >= .6 || !honest ? Said(words::kMapGood, n, 3) : Said(words::kMapWeak, n, 3);
        if (d.Roll() < .5 || s.size() + map.size() >= kLongest * 2 / 3) s = map;
        else say(s, map);
    }
    if (tired && honest)
        say(s, a.wear.coils >= 1 ? "Misfires, needs a coil." : a.wear.injectors >= 1 ? "Runs rough, somebody said injector." : a.wear.engine >= std::max(a.wear.clutch, a.wear.turbo) ? "Burns a little oil, so the price is low." : a.wear.clutch >= a.wear.turbo ? "Needs a clutch soon." : "The turbo whistles louder than it should.");
    else if (honest && a.wear.coils >= 1) say(s, "Misfires, needs a coil.");
    else if (tired) say(s, Said(words::kLies, n, 2));
    if (d.Roll() < .7) say(s, d.Roll() < .22 ? Said(words::kWorldEnds, n, 1) : Said(words::kEnds, n, 1));
    return s;
}

// A beater whose owner knows somebody with a grinder. Works on the car of the bench.
std::string Tinker(Dice& d, Advert& a, GarageCar& car, const CarParamTables& t) {
    using namespace backyard;
    const uint32_t sold = Sold(t, car.config);
    std::vector<int> can;
    for (int m = 0; m < kMods; m++)
        if (sold & Bit(m)) can.push_back(m);
    for (size_t n = 1 + d.Of(4); n && !can.empty(); n--) {
        const size_t at = d.Of(can.size());
        const int m = can[at];
        can.erase(can.begin() + std::ptrdiff_t(at));
        if (Placebo(m)) SetPartBit(car.partsOwned, OwnedKind(m));
        else if (const int rival = RivalOf(m); rival < 0 || !(Fitted(t, car.config) & Bit(rival))) {
            CarConfig with = car.config;
            backyard::Fit(t, with, m, true);
            if (!(Active(t, with, DynoPartsOf(t, with)) & Bit(m))) continue; // he bought the real thing
            car.config = with;
        } else continue;
        a.backyard.push_back(m);
    }
    if (a.backyard.empty()) return {};
    const auto strain = StrainOf(DynoPartsOf(t, car.config));
    a.wear.engine = std::min(.95, a.wear.engine + .04 * (strain.engine - 1)), a.wear.turbo = a.wear.turbo > 0 ? std::min(.95, a.wear.turbo + .03 * (strain.turbo - 1)) : 0;

    static constexpr const char* kSays[kMods][2] = {
        {"Chipped. With one resistor.", "Remapped for 3 cents, ask me how."},
        {"Pump turned up, the smoke is normal.", "Smokes only when you press the pedal."},
        {"Timing set by ear by a specialist. Me.", "Engine tuned by ear."},
        {"More boost, special valve. Fish not included.", "Extra boost from an aquarium valve."},
        {"Boost set by hand. Do not touch the screw.", "Has a boost screw, ECU suspects nothing."},
        {"Racing intake sound.", "Goes WOOO when you floor it."},
        {"Sport intake, I drilled it myself.", "Airbox breathes better now, 14 holes."},
        {"Sport exhaust, handmade with a hacksaw.", "Neighbours know when I leave."},
        {"Lowered 40 mm. Do not ask how.", "Sport suspension, two coils less."},
        {"Weight reduction. Rear seats at my mum's.", "No rear seats, no spare, pure racing."},
        {"Stage 1, pulls like a train, bro.", "Mapped by a friend, he does phones too."},
        {"Drilled brake discs, race look.", "Discs drilled at home, stops better. So far."},
        {"EGR delete, eco friendly beer can.", "EGR blanked. The lamp is normal."},
        {"Free flow catalyst (empty).", "Decat, smells like racing."},
        {"Diff welded by my dad.", "Drift ready, do not park in tight spots."},
        {"Never overheats, fan on a switch.", "Extra switch: fan. Always leave it on."},
        {"Winter package: bricks in the boot.", "Bricks included in the price."},
        {"Cherry Bomb exhaust, a real classic.", "Cherry Bomb! Deaf neighbours a plus."},
        {"Cone filter, sounds like a turbo.", "Induction kit, chrome, free shipping."},
        {"Tuning box, 40 percent more power (the box says so).", "Chip tuning box from the internet. Smokes a bit."},
        {"Blow-off valve fitted (no turbo).", "Turbo sound, needs a new battery."},
        {"Fuel magnets fitted, saves 40%.", "Aligned fuel molecules."},
        {"RACING sticker, +5 hp.", "Rare RACING edition (sticker)."},
        {"NitroOBD2 inside, 35% more power.", "Performance chip, it blinks."},
        {"Turbo! (electric)", "Extra turbo from AliExpress, 12 V."},
        {"Big red brakes.", "BRAMBOO brakes, stops on a coin."}};
    std::string s = d.Roll() < .3 ? Said(words::kWorld, a.number, 0) : Said(words::kStarts, a.number, 0);
    for (size_t i = 0; i < std::min<size_t>(2, a.backyard.size()); i++) {
        const std::string says = d.Pick(kSays[a.backyard[i]]);
        if (!i || s.size() + says.size() < kLongest) s += " " + says;
    }
    const std::string end = Said(words::kEnds, a.number, 1);
    if (s.size() + end.size() < kLongest) s += " " + end;
    return s;
}
} // namespace

bool AdvertSold(uint32_t number) { return history::Known(Mark(number)); }

namespace {
struct Talk { int price = 0, tries = 0; char state = 'o'; }; // o open, f his last word, g gone
std::filesystem::path marketPath;
std::map<uint32_t, Talk> talks;
std::vector<Wanted> wanted;
// "H number price tries state ." and "W serial car day ."; a line cut short by a crash has no end.
void Keep(const std::string& line) {
    if (marketPath.empty()) return;
    std::error_code ignored;
    std::filesystem::create_directories(marketPath.parent_path(), ignored);
    std::ofstream out(marketPath, std::ios::app);
    out << line << " .\n";
    if (!out.flush()) throw std::runtime_error("cannot write " + marketPath.string());
}
void Remember(uint32_t number, const Talk& t) {
    talks[number] = t;
    Keep("H " + std::to_string(number) + " " + std::to_string(t.price) + " " + std::to_string(t.tries) + " " + t.state);
}
int Round50(double v) { return int(std::lround(v / 50) * 50); }
} // namespace

void SetMarketStore(const std::filesystem::path& path) {
    marketPath = path, talks.clear(), wanted.clear();
    std::ifstream in(path);
    for (std::string line; std::getline(in, line);) {
        std::istringstream words(line);
        std::string kind, end;
        words >> kind;
        if (kind == "H") {
            uint32_t number = 0;
            Talk t;
            if (words >> number >> t.price >> t.tries >> t.state >> end && end == ".") talks[number] = t;
        } else if (kind == "W") {
            Wanted w;
            std::string car;
            if (words >> w.serial >> car >> w.day >> end && end == "." && car.size() == 5) w.carId = PackCarId(car), wanted.push_back(w);
        }
    }
}

bool HungUp(uint32_t number) {
    const auto found = talks.find(number);
    return found != talks.end() && found->second.state == 'g';
}

std::vector<Wanted> WantedOn(uint32_t day) {
    std::vector<Wanted> out;
    for (const auto& w : wanted) if (day >= w.day && day < w.day + uint32_t(kWantedDays)) out.push_back(w);
    return out;
}

bool PlaceWanted(GarageBlock& g, uint32_t carId, uint32_t day) {
    if (g.money < kWantedPrice || WantedOn(day).size() >= size_t(kWantedAtOnce)) return false;
    const Wanted w{wanted.empty() ? 1 : wanted.back().serial + 1, carId, day};
    Keep("W " + std::to_string(w.serial) + " " + UnpackCarId(carId) + " " + std::to_string(day));
    g.money -= kWantedPrice, wanted.push_back(w);
    return true;
}

namespace {
constexpr uint32_t kMarket = 0x10000000u; // apart from the numbers of the old pages
constexpr int kSlots = 128;
// The seed of an advert's number has everything: the head and the car behind it throw their own dice.
uint32_t Seed(uint32_t number, uint32_t salt) { return number * 2654435761u + salt; }

// What the last owner bought, by the kind of man he is.
std::vector<int> Wishes(Dice& d, double kind, bool turboKit) {
    std::vector<int> wish;
    if (kind > .85) { // track days
        wish = {0x12, 1, 0x24, 0x15, 6, 0x1B, 4};
        if (d.Roll() < .5) wish.push_back(0x13);
    } else if (kind > .62) { // power
        const int stage = turboKit ? int(d.Of(3)) : 0;
        wish = {6, 0x1B, stage ? 4 : 3};
        if (turboKit) {
            if (stage == 2 && d.Roll() < .5) wish.push_back(9);
            wish.push_back(0x2E + stage), wish.push_back(0x10);
        } else wish.push_back(0x1E);
        wish.push_back(0x23);
    } else if (kind > .36) { // street
        for (int k : {0x1A, 0x23, 6, 10, 0x1D, 0x20}) if (d.Roll() < .55) wish.push_back(k);
    }
    return wish;
}

bool European(const std::string& name) {
    for (const char* m : {"BMW", "Mercedes", "Audi", "Volkswagen", "VW", "Opel", "Vauxhall", "Peugeot", "Renault", "Citro", "Alfa", "Fiat", "Lancia", "Volvo", "SAAB", "Saab", "MINI", "Mini", "Seat", "SEAT", "Skoda", "Jaguar", "Lotus", "TVR", "MG", "Rover", "Triumph", "Alpine", "RUF", "Pagani", "Aston", "Caterham"})
        if (name.starts_with(m)) return true;
    return false;
}

// Everything the list shows, without building the car. False when the car cannot be had.
bool Head(Advert& a, const AdvertCar& c, Dice& d, const CareerData& data) {
    const auto config = CatalogueCarConfig(data.tables, c.id);
    const auto* info = data.cars.Find(c.id);
    if (!config || !info) return false;
    a.carId = c.id, a.name = c.name, a.year = c.year;
    a.paint = info->paintIds.empty() ? 0 : int(d.Of(info->paintIds.size()));
    const auto stock = DynoPartsOf(data.tables, *config);
    const double fate = d.Roll();
    a.spares = fate < .1;
    const bool gem = fate > .94, diesel = dyno::Diesel(c.id);
    const double kind = d.Roll();
    int value = 0;
    for (int k : Wishes(d, kind, PartRow(data.tables, 0x2E, c.id) >= 0)) {
        if (k == 6 && stock.openEcu) continue; // it came with one
        uint32_t price = 0;
        if (PartRow(data.tables, k, c.id, &price) >= 0) a.parts.push_back(k), value += int(price);
    }
    const bool turbo = stock.Turbo() || std::any_of(a.parts.begin(), a.parts.end(), [](int k) { return k >= 0x2E; });
    const double age = c.year ? std::clamp((2005 - c.year) / 25.0, .1, 1.0) : .5;
    a.km = int(std::lround(std::clamp((25000 + 230000 * age * d.Between(.35, 1.1)) * (diesel ? 1.6 : 1) * (kind > .62 ? .75 : 1) * (gem ? .35 : 1), 9000.0, 420000.0) / 500) * 500);
    a.realKm = a.km;
    const double used = std::clamp(a.km / (diesel ? 420000.0 : 300000.0), 0.0, 1.0) * .55, hard = kind > .62 ? .25 : 0;
    const auto worn = [&](double base, double spread) { return std::clamp(base + d.Between(-.15, spread), 0.0, .95); };
    a.wear = {d.Between(.1, .95), worn(used + hard * .6, .35), turbo ? worn(used + hard, .4) : 0, worn(used + hard, .45)};
    Dice old(Seed(a.number, 5)); // apart from the others' dice: nobody mentions these
    a.wear.injectors = std::clamp(used * old.Between(.3, 2.2), 0.0, 1.0);
    if (!diesel) a.wear.coils = old.Roll() < .22 * used / .55 ? 1 : std::clamp(used * old.Between(.3, 1.7), 0.0, 13 / 15.);
    a.honest = d.Roll() < .6;
    if (gem) a.honest = true, a.wear = {d.Between(.05, .4), d.Between(0, .1), turbo ? d.Between(0, .15) : 0, d.Between(0, .1)};
    if (a.spares) { // the engine is gone, and seldom alone
        a.honest = true, a.wear.engine = 1, a.wear.oil = d.Between(.7, 1), a.wear.clutch = std::max(a.wear.clutch, d.Between(.2, .95));
        if (turbo) a.wear.turbo = std::max(a.wear.turbo, d.Between(.2, .95));
        if (!diesel && old.Roll() < .4) a.wear.coils = 1;
        if (old.Roll() < .4) a.wear.injectors = 1;
    }
    if (!a.honest) {
        a.erased = a.wear.coils >= 1 || a.wear.injectors >= wear::kClogged || a.wear.turbo >= .5;
        if (a.km > 90000 && d.Roll() < .4) a.km = int(std::lround(a.realKm * d.Between(.35, .65) / 500) * 500);
    }
    const double condition = a.honest ? 1 - .3 * a.wear.engine - .06 * a.wear.clutch - .06 * a.wear.turbo : .97; // a liar asks for a good car's money
    double car = std::min(c.used * (1.3 - .5 * std::min(1.0, a.km / 260000.0)) * condition * d.Between(.92, 1.08), c.price * .95);
    if (gem) car *= d.Between(.55, .8); // he does not know what it is worth
    if (a.spares) car = c.used * d.Between(.07, .2), value = value * 2 / 5;
    a.price = int(std::lround((std::max(car, a.spares ? 0 : c.used * .45) + value * d.Between(.3, .45)) / 50) * 50);
    if (Dice home(Seed(a.number, 77)); !a.spares && !gem && kind < .8 && backyard::Beater(data.tables, c.id) && home.Roll() < .65) {
        a.modded = a.tinkered = true; // Complete() finds out what he did
        if (home.Roll() < .5) a.price = int(std::lround(a.price * home.Between(1.05, 1.25) / 50) * 50); // he put work into it
    }
    a.asked = a.price = std::max(a.spares ? 150 : 500, a.price);
    a.mapped = !a.modded && !a.spares && !a.parts.empty() && d.Roll() < .2 ? d.Between(.25, 1) : 0; // most of them never saw a dyno
    a.modded |= !a.parts.empty();
    if (const auto said = talks.find(a.number); said != talks.end()) a.price = said->second.price, a.firm = said->second.state == 'f';
    return true;
}
constexpr uint32_t kAnswers = 0x20000000u; // + the serial of the WANTED advert * 8 + which
} // namespace

std::vector<Advert> AdvertsOn(uint32_t day, const std::vector<AdvertCar>& cars, const CareerData& data) {
    std::vector<Advert> out;
    std::vector<const AdvertCar*> own, rest;
    for (const auto& c : cars) (c.own ? own : rest).push_back(&c);
    if (cars.empty()) return out;
    out.reserve(size_t(kAdverts));
    for (uint32_t slot = 0; slot < uint32_t(kAdverts); slot++) {
        Dice place(slot * 40503u + 99);
        const uint32_t life = 3 + uint32_t(place.Of(7)), at = day + uint32_t(place.Of(life)); // days in the paper
        Advert a;
        a.number = kMarket + at / life * kSlots + slot, a.since = int(at % life);
        if (AdvertSold(a.number) || HungUp(a.number)) continue;
        Dice d(Seed(a.number, 12345));
        const bool ours = !own.empty() && (rest.empty() || d.Roll() < .2);
        if (Head(a, *(ours ? own : rest)[d.Of(ours ? own.size() : rest.size())], d, data)) out.push_back(std::move(a));
    }
    for (const auto& w : WantedOn(day)) { // one to three have such a car; the first writes soon
        const auto car = std::find_if(cars.begin(), cars.end(), [&](const AdvertCar& c) { return c.id == w.carId; });
        if (car == cars.end()) continue;
        Dice who(Seed(w.serial, 808));
        const uint32_t many = 1 + uint32_t(who.Of(3));
        for (uint32_t k = 0; k < many; k++) {
            const uint32_t from = w.day + 1 + uint32_t(who.Of(k ? 6 : 3));
            Advert a;
            a.number = kAnswers + w.serial * 8 + k, a.answer = true;
            if (day < from || AdvertSold(a.number) || HungUp(a.number)) continue;
            a.since = int(day - from);
            Dice d(Seed(a.number, 12345));
            if (Head(a, *car, d, data)) out.push_back(std::move(a));
        }
    }
    std::stable_sort(out.begin(), out.end(), [](const Advert& x, const Advert& y) { return x.since < y.since; });
    return out;
}

Reply Haggle(Advert& a, int offer, bool scanned, bool inspected, const CareerData& data, bool driven) {
    Talk t{a.price, 0, 'o'};
    if (const auto was = talks.find(a.number); was != talks.end()) t = was->second;
    const uint32_t say = a.number + uint32_t(t.tries) * 7;
    if (offer >= a.price) return {Reply::kDeal, Said(words::kDeals, say, 3)};
    if (a.firm) return {Reply::kNo, Said(words::kFirm, say, 3)};
    Dice d(Seed(a.number, 555));
    const double man = d.Roll(); // stubborn, ordinary or in need of the money
    double off = man < .2 ? d.Between(0, .03) : man < .8 ? d.Between(.06, .14) : d.Between(.15, .25);
    off += .01 * a.since;
    double found = 0;
    if (scanned) {
        const auto lines = ScanOf(a, data);
        for (const auto& l : lines) found += l.level == 2 ? .08 : l.level == 1 ? .05 : 0;
    }
    if (inspected) found += a.honest ? .02 : .2 * a.wear.engine + .06 * a.wear.clutch + .06 * a.wear.turbo;
    if (driven) found += std::min(.2, .04 * double(FeltOf(a, data).size()));
    if (!a.honest && found > 0) found += .08; // and he knows that he asks too much
    off += a.honest ? std::min(.06, found) : std::min(.35, found); // an honest man has counted it already
    const int least = std::max(a.spares ? 100 : 300, Round50(a.asked * (1 - std::min(.45, off))));
    t.tries++;
    Dice mood(Seed(a.number, 600 + uint32_t(t.tries)));
    Reply r;
    if (!a.honest && found > .15 && t.tries == 1 && Dice(Seed(a.number, 599)).Roll() < .15) t.state = 'g', r = {Reply::kInsulted, Said(words::kCaught, say, 3)};
    else if (offer >= least) t.price = offer, t.state = 'f', r = {Reply::kDeal, Said(words::kDeals, say, 3)};
    else if (const double share = double(offer) / least; share < .75 && mood.Roll() < .35 + (.75 - share) * 2) t.state = 'g', r = {Reply::kInsulted, Said(words::kInsulted, say, 3)};
    else {
        const int next = std::max(least, Round50(a.price - (a.price - least) * (share < .75 ? 0 : mood.Between(.4, .8))));
        if (t.tries >= 3 || a.price <= least) t.state = 'f';
        r = next < a.price ? Reply{Reply::kCounter, Said(words::kCounters, say, 3)} : Reply{Reply::kNo, t.state == 'f' ? Said(words::kFirm, say, 3) : Said(words::kNos, say, 3)};
        t.price = std::min(a.price, next);
    }
    Remember(a.number, t);
    a.price = t.price, a.firm = t.state == 'f';
    return r;
}

Warranty WarrantyOf(const GarageCar& car, const CareerData& data) {
    double driven = -1;
    for (const auto& e : history::Of(car)) {
        if (e.kind == history::Entry::kArrived) driven = e.text == kWarrantyMark ? 0 : -1;
        else if (e.kind == history::Entry::kRace && driven >= 0) driven += e.value / 10.0;
    }
    Warranty w;
    if (driven < 0 || driven >= kWarrantyKm) return w;
    w.left = int(std::ceil(kWarrantyKm - driven));
    if (const auto config = CatalogueCarConfig(data.tables, car.carId)) {
        const auto stock = DynoPartsOf(data.tables, *config), now = DynoPartsOf(data.tables, car.config);
        w.lost = now.backyard ? "backyard mods" : now.turboStage != stock.turboStage ? "another turbo" : (now.computer && !stock.computer) || (stock.factoryEcu && (!now.factoryEcu || dyno::Find(car.config.pad82))) ? "a tuned ECU" : now.cams != stock.cams || now.ports != stock.ports || now.forged != stock.forged ? "a tuned engine" : nullptr;
    }
    return w;
}

bool Complete(Advert& a, const CareerData& data) {
    if (a.ready) return true;
    const auto* info = data.cars.Find(a.carId);
    Bench bench(data);
    if (!info || !bench.Take(a.carId, info->paintIds.empty() ? 0 : info->paintIds[size_t(a.paint)])) return false;
    std::erase_if(a.parts, [&](int k) { return !bench.Fit(k); });
    const auto fitted = DynoPartsOf(data.tables, bench.Car().config);
    if (!fitted.Turbo()) a.wear.turbo = 0;
    if (a.parts.empty() || !fitted.computer || fitted.Mechanical()) a.mapped = 0;
    Dice d(Seed(a.number, 31));
    a.words = Words(d, a, fitted.Turbo(), a.honest);
    if (a.tinkered)
        if (Dice home(Seed(a.number, 78)); true)
            if (auto words = Tinker(home, a, bench.Car(), data.tables); !words.empty()) a.words = std::move(words);
    a.wear.code = !a.erased && wear::Dead(a.wear);
    wear::Put(bench.Car().config, a.wear);
    a.wear = wear::Of(bench.Car().config); // in the steps the car can keep
    bench.Store();
    if (Dice worn(Seed(a.number, 91)); true) { // nobody puts new tyres on a car he sells
        a.chassis = {worn.Between(.1, .95), worn.Between(.1, .95), worn.Between(.05, .95), worn.Between(.05, .85)};
        a.chassis.rear = std::clamp(a.chassis.front + worn.Between(-.2, .2), .0, 1.0);
        a.chassis.old = a.year && a.year < 1995 && worn.Roll() < .3;
        const auto kit = ChassisKitOf(data.tables, bench.Car());
        for (int i = 0; i < chassis::kMore; i++)
            if (const double used = worn.Between(.05, 1.0); kit.Has(i)) a.chassis.more[size_t(i)] = worn.Roll() < .25 ? used : used * .6; // one in four has never been looked at
    }
    a.car = bench.Car(), a.car.value = a.price, a.power = a.car.powerFlags & 0x3FFF;
    return a.ready = true;
}

Socket SocketOf(const std::string& name, int year, bool diesel) {
    const auto of = [&](std::initializer_list<const char*> makes) { return std::ranges::any_of(makes, [&](const char* m) { return name.starts_with(m); }); };
    const bool american = of({"Chevrolet", "Ford", "Dodge", "Plymouth", "Chrysler", "Buick", "Pontiac", "Cadillac", "Shelby", "Saleen", "Vector", "Mercury", "Panoz"});
    if (year >= (american ? 1996 : diesel ? 2004 : European(name) ? 2001 : 2000)) return Socket::kObd2;
    return !year || year >= (american ? 1984 : of({"BMW", "Mercedes"}) ? 1987 : 1989) ? Socket::kObd1 : Socket::kBlink;
}

const char* SocketName(Socket socket) { return socket == Socket::kObd2 ? "OBD2" : socket == Socket::kObd1 ? "OBD1" : "Blink codes"; }

std::vector<std::string> FeltOf(const Advert& a, const CareerData& data) {
    std::vector<std::string> out;
    for (const auto& n : chassis::NotesOf(a.chassis, DynoPartsOf(data.tables, a.car.config).diesel))
        if (!chassis::CheckEngine(n.kind)) out.push_back(n.title);
    if (a.wear.clutch > .6) out.push_back("Clutch slips");
    return out;
}

std::vector<ScanLine> ScanOf(const Advert& a, const CareerData& data) {
    const auto parts = DynoPartsOf(data.tables, a.car.config);
    const auto km = [](int v) { return (v >= 1000 ? std::to_string(v / 1000) + "," : "") + std::string(v >= 1000 && v % 1000 < 100 ? v % 1000 < 10 ? "00" : "0" : "") + std::to_string(v % 1000) + " km"; };
    Dice d(Seed(a.number, 404));
    std::vector<ScanLine> out;
    if (a.spares && d.Roll() < .4) return {{"No power at all. The scanner stays dark.", 2}};
    if (parts.carburettor || parts.pump) { // no computer in there
        if (a.spares) return {{"No computer in it. Compression test: nothing.", 2}};
        const int left = int(std::lround((1 - a.wear.engine) * 100));
        return {{"No computer in it. Compression test: " + std::to_string(left) + "%", left >= 60 ? 0 : left >= 30 ? 1 : 2}};
    }
    const Socket socket = SocketOf(a.name, a.year, parts.diesel);
    const bool obd = socket != Socket::kBlink;
    const std::string way = std::string(SocketName(socket)) + ": ";
    std::string codes;
    int found = 0;
    for (const auto& f : wear::FaultsOf(a.wear, parts))
        if (f.kind != wear::kService + 3 && (obd || f.kind == wear::kService + 4 || f.kind == wear::kService + 5) && (!a.spares || !found)) codes += (found++ ? ", " : "") + std::string(f.label);
    if (a.erased && found) {
        out.push_back(obd ? ScanLine{way + "codes erased " + std::to_string(2 + d.Of(30)) + " km ago!", 1} : ScanLine{"Blink codes: the memory is empty. Battery unplugged?", 1});
    } else if (found) out.push_back({way + codes, 2});
    else out.push_back({way + (obd ? "no fault codes" : "none"), 0});
    if (a.spares) out.push_back({"It finds only some faults on a dead car.", 1});
    if (socket == Socket::kObd1 && !a.spares) out.push_back({"It cannot check the mileage.", 3});
    else if (socket == Socket::kObd2 && a.realKm > a.km) out.push_back({"The ECU has counted " + km(a.realKm) + "!", 2});
    else if (socket == Socket::kObd2 && !a.spares) out.push_back({"The mileage is right.", 0});
    return out;
}

int BuyAdvert(GarageBlock& g, const Advert& a, uint32_t day, const CareerData& data) {
    auto sheet = std::make_unique<TuneSheet>();
    std::vector<uint8_t> scratch(0x400, 0);
    if (const int32_t bought = BuyCar(g, a.carId, a.car.paint, a.price, data, *sheet, BuildScratch{scratch.data()}); bought != 1) return bought;
    GarageCar& car = GarageCarAt(g, g.count - 1);
    car = a.car, car.value = a.price;
    if (a.mapped > 0) {
        const auto parts = DynoPartsOf(data.tables, car.config);
        const uint32_t seed = a.number + 1;
        std::array<double, dyno::kZones> amount{};
        Dice d(a.number * 40503u + 7);
        for (double& v : amount) v = std::clamp(a.mapped + d.Between(-.2, .2), 0.0, 1.05);
        dyno::Map map = dyno::Between(parts, dyno::BaseMap(parts, seed), dyno::BestMap(parts, seed), amount);
        map.parts = parts.Key();
        if (const uint16_t id = dyno::Save(dyno::Together(map, parts, map, nullptr, dyno::kNormal))) car.config.pad82 = id;
        LoadCarSheet(*sheet, car, data.tables);
        StoreCarSheet(car, *sheet, data.tables, BuildScratch{scratch.data()});
    }
    history::Entry e;
    e.kind = history::Entry::kArrived, e.day = day, e.value = a.price, e.laps = a.km / 100, e.position = a.realKm > a.km, e.text = Mark(a.number);
    history::Add(car, e);
    history::KeepChassis(car, a.chassis, day);
    return 1;
}

bool GiveWornTurbo(GarageBlock& g, uint32_t day, const CareerData& data) {
    const uint32_t id = PackCarId("zbc3n");
    const auto dying = [](const GarageCar& c) { return wear::Of(c.config).turbo >= .7; };
    for (int i = 0; i < g.count; i++)
        if (GarageCarAt(g, i).carId == id && dying(GarageCarAt(g, i))) return false;
    const auto* info = data.cars.Find(id);
    Bench bench(data);
    Advert a;
    a.paint = info && info->paintIds.size() > 1 ? 1 : 0;
    if (!info || info->paintIds.empty() || !bench.Take(id, info->paintIds[size_t(a.paint)])) return false;
    for (int k : {6, 0x1B, 4, 0x2F, 0x10, 0x23}) // exhaust, ECU, clutch, turbo stage 2, cooler, tyres
        if (bench.Fit(k)) a.parts.push_back(k);
    a.number = 0x40000000u + day, a.carId = id, a.km = 243000, a.mapped = .9;
    a.wear = {.35, .45, .92, .20}, a.chassis = {.3, .45, .4, .2};
    wear::Put(bench.Car().config, a.wear);
    bench.Store();
    a.car = bench.Car();
    if (BuyAdvert(g, a, day, data) != 1) return false;
    SelectCar(g, int16_t(g.count - 1));
    return true;
}

} // namespace gt2::career

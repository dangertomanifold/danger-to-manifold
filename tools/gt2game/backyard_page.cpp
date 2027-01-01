#include "backyard_page.h"

#include <algorithm>
#include <random>

#include "game/career/tuning.h"
#include "game/career/car_history.h"
#include "gt2formats/backyard_art.h"
#include "gt2formats/part_worn_art.h"
#include "gt2formats/backyard_events.h"
#include "gt2formats/backyard_mods.h"
#include "gt2formats/car_params.h"
#include "gt2formats/car_prices.h"
#include "gt2formats/dyno_tune.h"
#include "gt2formats/garage_words.h"
#include "gt2formats/gtmode_tables.h"
#include "gt2formats/png_reader.h"
#include "gt2formats/units.h"
#include "page_canvas.h"

namespace gt2game {
using namespace gt2;
using namespace page;
namespace {
struct Words {
    const char* price; int charge; const char *picture, *text, *done, *undone;
};
const Words kWords[backyard::kMods] = {
    {"$0.03", 0, "resistor", "One resistor on the fuel temperature sensor. The ECU thinks the diesel is hot and thin and injects more of it.", "The ECU now believes it is summer.", "Winter again."},
    {"$0.00", 0, "fuel-screw", "Turn the full-load screw on the injection pump. More fuel, more torque, more smoke behind you.", "The neighbours have closed their windows.", "Back to where the paint mark was. More or less."},
    {"$0.00", 0, "timing", "Loosen the distributor, turn it until it sounds good. It may even be good. Setting the car up on the dyno undoes it.", "Sounds good to me.", "Turned back. Probably."},
    {"$2.00", 2, "aquarium-valve", "A fish tank valve bleeds the wastegate hose. A little more boost, and the ECU knows nothing about it.", "The fish will be fine.", "The fish have their valve back."},
    {"$9.99", 10, "boost-screw", "A screw that lies to the ECU. Boost goes up and nobody corrects the fuel. The turbo spins faster than it was built for.", "One more turn. What could happen?", "Unscrewed. The turbo says thanks."},
    {"$0.00", 0, "flipped-lid", "The lid of the air cleaner upside down. More noise from the carburettor, not one more horsepower.", "It goes WOOO now.", "Quiet again."},
    {"$0.00", 0, "drilled-airbox", "Holes in the airbox. More intake noise, one horsepower, and all the dust you want.", "It breathes. Mostly dust.", "The holes are taped over."},
    {"$5.00", 5, "cut-silencer", "A hacksaw and twenty minutes. A lot of noise, hardly any power.", "Everybody knows when you come home.", "Welded back in. It nearly lines up."},
    {"$0.00", 0, "cut-springs", "Two coils off each spring. It sits lower and it handles worse.", "Low. Mind the speed bumps.", "Springs do not grow back. These are from the scrapyard."},
    {"$0.00", 0, "bare-interior", "Leave the rear seats and the spare wheel at home. 30 kg less. The only one here that really works.", "30 kg are standing in the hallway.", "The seats are back. Friends too."},
    {"$10.00", 10, "friends-map", "Flashed with a $10 cable. \"Pulls like a train, bro.\" Written for some other engine, so every car takes it differently.", "81%... 82%... done. Pulls like a train, bro.", "The stock file is back. He did make a backup."},
    {"$0.00", 0, "drilled-discs", "A pillar drill, two hours and no plan. They bite a little better, and one day they crack.", "14 holes. The pattern is modern art.", "Plain discs again. They will miss the wind."},
    {"$0.50", 0, "egr-blank", "A gasket cut from a beer can closes the EGR valve. A touch more torque low down. Some ECUs notice.", "Cheers.", "The EGR breathes soot again."},
    {"$0.00", 0, "gutted-cat", "Knock the honeycomb out with a hammer and a pipe. A few horsepower at the top, a bit more noise, and the smell.", "It is an empty can now. It rattles less.", "A used catalyst from a friend of a friend."},
    {"$0.00", 0, "welded-diff", "Dad's welder and a rainy Sunday. Both rear wheels always turn together: drifting for free, hopping round every slow corner.", "It chirps in every car park now.", "Another diff from the scrapyard."},
    {"$1.50", 2, "fan-switch", "The radiator's fan on a switch from an old lamp, always on. The engine stays cooler, the alternator takes a horsepower.", "It sounds like a hovercraft at the lights.", "The thermostat has its job back."},
    {"$0.00", 0, "bricks", "Forty kilos of bricks behind the rear axle. More grip to get going, more car to stop.", "From the neighbour's new wall.", "The neighbour has his wall back."},
    {"$25.00", 25, "cherry-bomb", "A short red glass pack from the days of mini skirts. Everybody hears it, the dyno does not.", "The whole street knows you are home.", "The old backbox is back, with new tape."},
    {"$8.99", 9, "cone-filter", "A chrome cone filter from China, free shipping. It breathes hot air and lets the dust through. No power, less torque, more noise.", "PSSSHHH. Well, nearly.", "The old airbox was not that bad."},
    {"$19.99", 20, "tuning-box", "It tells the ECU the rail pressure is low, so the pump gives more. More torque, more smoke, and the injectors hate it.", "Inside: one resistor and a blob of glue.", "The ECU hears the truth again."},
    {"$14.99", 15, "fake-blow-off", "A loudspeaker, a battery and a switch on the pedal. Psssht every time you lift, and no turbo anywhere.", "Psssht. Everybody looks. Nobody races you.", "Silence. And the dog can sleep again."},
    {"$9.99", 10, "fuel-magnets", "They line up the molecules. The box says +15% power and half the fuel.", "The fuel is now aligned.", "The magnets are on the fridge."},
    {"$1.00", 1, "boot-sticker", "+5 hp for every sticker. Ask anybody.", "It looks faster already.", "It took some paint with it."},
    {"$4.99", 5, "nitro-obd2", "Free shipping, 45 days. Plugs in and learns how you drive. Up to +35% power. Inside: four LEDs.", "It blinks. It must be working.", "It still blinks in the drawer."},
    {"$29.99", 30, "electric-turbo", "A 12 volt fan for the intake hose, from AliExpert. \"JDM RACING +30HP UNIVERSAL\".", "Bzzzzz.", "Now it dries your hair."},
    {"$12.99", 13, "caliper-covers", "Plastic covers for the calipers, red, the name nearly spelled right. Shorter braking distance in every photo.", "Held on with cable ties.", "One had fallen off anyway."},
};
const Words kPartWornWords = {"$40", career::kPartWornPrice, "part-worn", "Four different makes, one size, nearly. Half the tread and ten years past the date on the wall. They hold less than any new tyre, but they are round.", "Fitted by a man who took cash and has no sign.", ""};
const Words& WordsOf(int mod) { return mod < backyard::kMods ? kWords[mod] : kPartWornWords; }
using backyard::Placebo;
int EventMod(int item) { return std::min(item, int(backyard::kMods)); }
std::string Dollars(int cost) { return cost ? "$" + std::to_string(cost) : "free"; }
unsigned Dice() { static std::minstd_rand dice{std::random_device{}()}; return unsigned(dice()); } // for the talk only
using backyard::OwnedKind;

const PngImage& Drawing(const std::string& name) {
    static std::string kept;
    static PngImage image;
    if (kept != name) {
        const auto bytes = name == "part-worn" ? std::span<const uint8_t>(backyard_art::kPartWornPng) : backyard_art::Find(name);
        kept = name, image = bytes.empty() ? PngImage{} : DecodePng({bytes.begin(), bytes.end()});
    }
    return image;
}
const uint32_t kCard = Rgb(196, 156, 106), kCardDark = Rgb(158, 121, 78), kInk = Rgb(34, 30, 30), kInkDim = Rgb(92, 70, 48), kPen = Rgb(180, 34, 22), kGreenPen = Rgb(26, 96, 44);

int Wrapped(Canvas& c, const font::Font& f, int x, int y, int width, std::string_view s, uint32_t colour) {
    s = gt2::lang::Tr(s);
    while (!s.empty()) {
        size_t end = s.size();
        while (end != std::string_view::npos && end > 0 && Canvas::Width(f, s.substr(0, end)) > width) end = s.rfind(' ', end - 1);
        if (end == std::string_view::npos || end == 0) end = s.size();
        c.Text(f, x, y, s.substr(0, end), colour);
        s.remove_prefix(std::min(s.size(), end + 1));
        y += f.height + 4;
    }
    return y;
}
void Cardboard(Canvas& c, int x, int y, int w, int h, uint32_t colour) { // torn a little along its edges
    for (int j = 0; j < h; j++) {
        const auto torn = [&](int k) { return int((uint32_t(k / 3 + x * 7) * 2654435761u >> 28) / 4); };
        const int left = torn(j), right = torn(j + 999);
        for (int i = left; i < w - right; i++) c.Blend(x + i, y + j, j % 7 == 0 ? Mix(colour, kCardDark, .3) : colour, 1);
    }
}
} // namespace

const char* BackyardPage::Name(int mod) { return mod < backyard::kMods ? backyard::NameOf(mod) : "Part worn expired tyres"; }
const char* BackyardPage::PriceText(int mod) { return WordsOf(mod).price; }
int BackyardPage::Price(int mod) { return WordsOf(mod).charge; }

BackyardPage::BackyardPage(career::GarageBlock& garage, int slot, const career::CareerData& data, std::string carName, uint32_t day, int events) : garage_(garage), slot_(slot), data_(data), carName_(std::move(carName)), day_(day), events_(events) {
    const uint32_t id = Car().carId;
    beater_ = backyard::Beater(data_.tables, id);
    if (const auto row = FindCatalogueRow(data_.tables, id)) used_ = prices::Used(id, int(CarCatalogueAt(data_.tables, *row).price));
    if (!beater_ && !backyard::Fitted(data_.tables, Car().config)) return;
    beater_ = true;
    const uint32_t sold = backyard::Sold(data_.tables, Car().config);
    for (int m = 0; m < backyard::kMods; m++)
        if (sold & backyard::Bit(m)) items_.push_back({m});
    items_.push_back({kPartWorn});
    Refresh();
}

void BackyardPage::Refresh() {
    const auto& car = Car();
    const auto figures = [&](CarConfig config, int& power, int& torque, int& kg) {
        sim::CarParams record{};
        career::BuildMenuRecord(data_.tables, config, record);
        uint8_t f[0x200]{};
        kg = record.weightKg; // before the figures work on it
        career::CarPowerFigures(record, f);
        power = f[0] | f[1] << 8, torque = int(std::lround((f[4] | f[5] << 8) * .980665));
    };
    figures(car.config, power_, torque_, kg_);
    const auto parts = DynoPartsOf(data_.tables, car.config);
    luck_ = backyard::LuckOf(car.carId), turbo_ = parts.Turbo(), diesel_ = parts.diesel;
    const uint32_t fitted = backyard::Fitted(data_.tables, car.config);
    const auto loose = career::history::LooseNow(data_.tables, car);
    for (Item& it : items_) {
        it.trouble = 0;
        for (const auto& l : loose) if (l.known && l.mod == EventMod(it.mod)) it.trouble = l.trouble;
        it.works = true, it.power = power_, it.torque = torque_, it.kg = kg_;
        if (it.mod == kPartWorn) { it.on = career::history::ChassisOf(car).old && career::ChassisKitOf(data_.tables, car).tyres == 0; continue; }
        if (Placebo(it.mod)) { it.on = career::PartOwned(car, OwnedKind(it.mod)); continue; }
        it.on = fitted & backyard::Bit(it.mod);
        CarConfig other = car.config, with = car.config;
        backyard::Fit(data_.tables, other, it.mod, !it.on), backyard::Fit(data_.tables, with, it.mod, true);
        it.works = DynoPartsOf(data_.tables, with).backyard & backyard::Bit(it.mod);
        figures(other, it.power, it.torque, it.kg);
    }
}

bool BackyardPage::Move(int by) {
    const int to = std::clamp(selected_ + by, 0, std::max(0, int(items_.size()) - 1));
    if (Asking() || to == selected_) return false;
    selected_ = to, message_.clear(), mot_.clear(), bad_ = false;
    return true;
}

bool BackyardPage::Accept() {
    if (Asking()) return Choose(window_.selected);
    bad_ = false, mot_.clear();
    if (items_.empty()) return bad_ = true, false;
    const Item it = items_[size_t(selected_)];
    const Words& words = WordsOf(it.mod);
    if (it.trouble) {
        window_ = {backyard::kTrouble[it.trouble].name, std::string(Name(it.mod)) + ". " + backyard::kTrouble[it.trouble].text, {"Put it right, " + Dollars(backyard::kPutRight), it.mod == kPartWorn ? "Later" : "Take it off"}, 2, 0, true};
        return step_ = Step::kRepair, eventMod_ = EventMod(it.mod), false;
    }
    if (it.mod == kPartWorn && it.on) return bad_ = true, message_ = "They are on. The Workshop sells real ones.", false;
    if (!it.on && !it.works) return bad_ = true, message_ = "A real part does this job already.", false;
    if (!it.on && words.charge > garage_.money) return bad_ = true, message_ = "You cannot even afford this. Win a race.", false;
    if (it.on) return Fit(0);
    const int mod = EventMod(it.mod);
    const int event = career::history::HadEvent(Car(), mod, day_) ? -1 : backyard::EventFor(Car().carId, mod, day_, events_, career::history::LastEvent());
    if (event >= 0 && backyard::kEvents[event].when == backyard::kBeforeFitting) return Ask(event, mod), false;
    Fit(words.charge);
    if (event >= 0) Ask(event, mod);
    else if (Dice() % 5 < 3) mot_ = gt2::words::Pick(gt2::words::kMot[it.mod], Dice()); // only talk
    return true;
}

bool BackyardPage::Fit(int charge) {
    const Item it = items_[size_t(selected_)];
    const Words& words = WordsOf(it.mod);
    auto& car = Car();
    garage_.money -= charge;
    if (it.on) SetTrouble(EventMod(it.mod), backyard::kFine, false); // it comes off, and the mistake with it
    if (it.mod == kPartWorn) {
        std::vector<uint8_t> scratch(0x400, 0);
        career::RemovePart(garage_, slot_, 0x27, data_, career::BuildScratch{scratch.data()}); // on the road tyres' rims; the others lie in the garage
        auto worn = career::history::ChassisOf(car);
        worn.front = .5, worn.rear = .6, worn.old = true;
        career::history::KeepChassis(car, worn, day_);
    } else if (Placebo(it.mod)) {
        const int kind = OwnedKind(it.mod);
        car.partsOwned[kind >> 3] ^= uint8_t(1u << (kind & 7));
    } else {
        backyard::Fit(data_.tables, car.config, it.mod, !it.on);
        std::vector<uint8_t> scratch(0x400, 0); // the figures of the garage follow
        auto sheet = std::make_unique<career::TuneSheet>();
        career::LoadCarSheet(*sheet, car, data_.tables);
        career::StoreCarSheet(car, *sheet, data_.tables, career::BuildScratch{scratch.data()});
    }
    Refresh();
    message_ = it.on ? words.undone : words.done;
    return true;
}

void BackyardPage::SetTrouble(int mod, int trouble, bool known, int event) { // written at once
    auto loose = career::history::LooseNow(data_.tables, Car());
    std::erase_if(loose, [&](const auto& l) { return l.mod == mod; });
    if (trouble) loose.push_back({mod, trouble, known});
    career::history::KeepLoose(Car(), loose, day_, event, mod);
}

void BackyardPage::Ask(int event, int mod) {
    const auto& e = backyard::kEvents[event];
    step_ = Step::kEvent, event_ = event, eventMod_ = mod;
    window_ = {e.title, gt2::words::Pick(e.text, Dice()), {}, 0, 0, false};
    const int price = WordsOf(items_[size_t(selected_)].mod).charge;
    for (const auto& c : e.choices) {
        if (!c.label) continue;
        const int cost = c.cost == backyard::kFullPrice ? price : c.cost == backyard::kHalfPrice ? (price + 1) / 2 : c.cost;
        window_.choices[window_.count++] = std::string(c.label) + (c.cost == backyard::kFree ? "" : ", " + Dollars(cost));
    }
}

void BackyardPage::Tell(std::string title, std::string text, int trouble) {
    step_ = Step::kResult;
    window_ = {std::move(title), std::move(text), {"Lovely", ""}, 1, 0, trouble != 0};
    if (trouble) window_.text += std::string(" ") + backyard::kTrouble[trouble].name + ".", window_.choices[0] = "Put it right, " + Dollars(backyard::kPutRight), window_.choices[1] = "Later", window_.count = 2;
}

bool BackyardPage::PutRight(int mod) {
    if (garage_.money < backyard::kPutRight) return bad_ = true, message_ = "Not enough money for four bolts. Win a race.", false;
    garage_.money -= backyard::kPutRight;
    SetTrouble(mod, backyard::kFine, false);
    window_ = {}, step_ = Step::kNone;
    Refresh();
    message_ = gt2::words::Pick(backyard::kPutRightWords, Dice());
    return true;
}

bool BackyardPage::Choose(int choice) {
    bad_ = false;
    if (step_ == Step::kResult || step_ == Step::kRepair) {
        const bool off = step_ == Step::kRepair && choice == 1 && eventMod_ < backyard::kMods;
        if (window_.trouble && choice == 0) return PutRight(eventMod_);
        window_ = {}, step_ = Step::kNone;
        return off && Fit(0);
    }
    const auto& e = backyard::kEvents[event_];
    const auto& c = e.choices[choice];
    const int price = WordsOf(items_[size_t(selected_)].mod).charge;
    const int cost = c.cost == backyard::kFullPrice ? price : c.cost == backyard::kHalfPrice ? (price + 1) / 2 : c.cost;
    if (cost > garage_.money) return bad_ = true, message_ = "Not enough money for that. Win a race.", false;
    window_ = {}, step_ = Step::kNone;
    if (e.when == backyard::kBeforeFitting) Fit(cost);
    else garage_.money -= cost;
    const auto trouble = backyard::TroubleOf(c, eventMod_, Car().carId, day_); // once, and into the car's history
    SetTrouble(eventMod_, trouble, !c.later, event_);
    Refresh();
    const auto& said = trouble && !c.later ? c.bad : c.good;
    if (gt2::words::Count(said)) Tell(e.title, gt2::words::Pick(said, Dice()), c.later ? 0 : int(trouble));
    return true;
}

bool BackyardPage::Turn(int by) {
    const int to = std::clamp(window_.selected + by, 0, std::max(0, window_.count - 1));
    if (!Asking() || to == window_.selected) return false;
    return window_.selected = to, true;
}

bool BackyardPage::Back() {
    if (!Asking()) return false;
    if (step_ == Step::kEvent) return Choose(window_.count - 1), true; // the plain way
    window_ = {}, step_ = Step::kNone, bad_ = false;
    return true;
}

std::vector<uint32_t> BackyardPage::Draw() const {
    Canvas c;
    for (int y = 0; y < Canvas::H; y++) // the wall of a shed
        for (int x = 0; x < Canvas::W; x++) c.px[size_t(y) * Canvas::W + size_t(x)] = x % 160 < 3 ? Rgb(12, 9, 7) : Mix(Rgb(44, 33, 24), Rgb(30, 22, 16), ((x / 160) * 37 % 11 + (y * 3 + x / 9) % 13) / 24.0);
    Header(c, "Backyard Mods", carName_, garage_.money, true);
    const auto &small = font::kSmall, &medium = font::kMedium;
    if (!beater_) {
        Cardboard(c, 190, 220, 900, 230, kCard);
        c.Text(medium, 640, 250, "This car is too good for the backyard.", kInk, 1);
        c.Text(small, 640, 320, "Backyard mods are for old cars nobody spends money on:", kInkDim, 1);
        c.Text(small, 640, 352, Format("up to $%s used, model year %d or older, no race cars.", Thousands(backyard::kMostPrice).c_str(), backyard::kNewestYear), kInkDim, 1);
        if (used_ > 0) c.Text(small, 640, 394, "This one is worth $" + Thousands(used_) + " used.", kPen, 1);
        Footer(c, "{X}leave");
        return std::move(c.px);
    }
    constexpr int kListX = 40, kListW = 560, kTop = 78, kX = 640, kW = 600;
    const int row = std::min(56, 584 / std::max(1, int(items_.size())));
    for (size_t i = 0; i < items_.size(); i++) {
        const Item& it = items_[i];
        const bool on = int(i) == selected_;
        const int y = kTop + int(i) * row, text = y + (row - 5 - small.height) / 2;
        Cardboard(c, kListX, y, kListW, row - 5, on ? Rgb(232, 194, 132) : it.works || it.on ? kCard : kCardDark);
        if (on) c.Frame(kListX - 2, y - 2, kListW + 4, row - 1, kMain, 3), c.cursor[0] = kListX + kListW - 8, c.cursor[1] = y + row / 2;
        c.Text(small, kListX + 18, text, Name(it.mod), kInk);
        c.Text(small, kListX + kListW - 40, text, it.trouble ? it.trouble == backyard::kWeak ? "BACKWARDS" : "BODGED" : it.on ? it.works ? "ON THE CAR" : "NO USE NOW" : PriceText(it.mod), it.on ? it.works && !it.trouble ? kGreenPen : kPen : kInkDim, 2);
    }
    const Item& it = items_[size_t(selected_)];
    const Words& words = WordsOf(it.mod);
    if (const PngImage& p = Drawing(words.picture); p.width) {
        for (int y = 0; y < std::min<int>(p.height, 372); y++)
            for (int x = 0; x < std::min<int>(p.width, kW); x++) {
                const uint8_t* s = &p.rgba[(size_t(y) * p.width + size_t(x)) * 4];
                c.px[size_t(kTop + y) * Canvas::W + size_t(kX + x)] = Rgb(s[0], s[1], s[2]);
            }
        for (int side : {0, 1}) c.Box(kX + 40 + side * 440, kTop - 8, 80, 22, Rgb(206, 198, 170)); // tape
    }
    if (!mot_.empty()) { // the tester's slip, over the foot of the drawing
        const uint32_t slip = Rgb(238, 232, 206);
        c.Box(kX + 26, kTop + 252, kW - 40, 112, Rgb(20, 16, 12)), c.Box(kX + 20, kTop + 246, kW - 40, 112, slip), c.Box(kX + 20, kTop + 246, 8, 112, kPen);
        c.Text(small, kX + 44, kTop + 254, "The MOT tester says", kPen), c.Box(kX + 44, kTop + 283, kW - 88, 2, kInkDim);
        Wrapped(c, small, kX + 44, kTop + 291, kW - 88, "\"" + mot_ + "\"", kInk);
    }
    c.Round(kX - 6, kTop + 380, kW + 12, 200, 9, kText), c.Round(kX - 4, kTop + 382, kW + 8, 196, 7, kPanel);
    int y = Wrapped(c, small, kX + 10, kTop + 390, kW - 20, words.text, kText) + 4;
    // What it does, as it really is.
    std::string figures = Format("%d > %d %s", DisplayPower(it.on ? it.power : power_), DisplayPower(it.on ? power_ : it.power), PowerWord()) + Format("     %d > %d Nm", it.on ? it.torque : torque_, it.on ? torque_ : it.torque);
    if (it.kg != kg_) figures += Format("     %d > %d %s", DisplayWeight(it.on ? it.kg : kg_), DisplayWeight(it.on ? kg_ : it.kg), WeightWord());
    const int now = it.on ? it.power : power_, then = it.on ? power_ : it.power;
    c.Text(small, kX + 10, y, "On the dyno: ", kDim), c.Text(small, kX + 160, y, figures, !it.works && !it.on ? kDim : then > now ? kGood : then < now ? kBad : kWarn), y += 30;
    dyno::Parts alone;
    alone.backyard = it.mod == kPartWorn || Placebo(it.mod) ? 0 : backyard::Bit(it.mod), alone.luck = luck_, alone.diesel = diesel_, alone.factoryTurbo = turbo_;
    const auto strain = backyard::StrainOf(alone);
    std::string wear;
    if (strain.engine < 1) wear = Format("nothing, the engine wears %.0f%% slower", (1 - strain.engine) * 100);
    if (strain.engine > 1) wear = Format("engine wears %.3gx faster", strain.engine);
    if (it.mod == kPartWorn) wear = Format("%d%% less grip, and they are half gone already", chassis::GripLoss(.6, true));
    if (it.mod == backyard::kSprings) wear = "4% less grip";
    if (it.mod == backyard::kDrilled) wear = Format("they crack one day, new ones $%d", backyard::kDiscsPrice);
    if (it.mod == backyard::kEgr) wear = luck_ != backyard::kGood ? "the Check Engine lamp stays on" : "nothing, this ECU is asleep";
    if (it.mod == backyard::kCat) wear = "it stinks";
    if (it.mod == backyard::kWeld) wear = "it fights you in slow corners";
    if (strain.turbo > 1 && turbo_) wear += (wear.empty() ? "" : ", ") + Format("turbo %.3gx", strain.turbo);
    if (strain.injectors > 1) wear += (wear.empty() ? "" : ", ") + Format("injectors %.3gx", strain.injectors);
    c.Text(small, kX + 10, y, "What it costs: ", kDim), c.Text(small, kX + 160, y, wear.empty() ? "nothing breaks" : wear, wear.empty() ? kDim : kWarn);
    if (!message_.empty()) c.Text(small, kX + 10, 627, message_, bad_ ? kBad : kMain);
    else if (!it.works) c.Text(small, kX + 10, 627, "A real part on the car does this job already.", kWarn);
    if (Asking()) { // a sheet of cardboard over it all
        for (auto& p : c.px) p = Mix(p, Rgb(10, 8, 6), .62);
        constexpr int w = 780, h = 318, x = (Canvas::W - w) / 2, top = 190;
        c.Box(x + 10, top + 10, w, h, Rgb(8, 6, 5)), Cardboard(c, x, top, w, h, kCard);
        for (int side : {0, 1}) c.Box(x + 60 + side * (w - 210), top - 10, 90, 24, Rgb(206, 198, 170)); // tape
        c.Text(medium, 640, top + 24, window_.title, window_.trouble ? kPen : kInk, 1);
        Wrapped(c, small, x + 50, top + 88, w - 100, window_.text, kInk);
        const int bw = 320, gap = 30, first = (Canvas::W - window_.count * bw - (window_.count - 1) * gap) / 2;
        for (int i = 0; i < window_.count; i++) {
            const int bx = first + i * (bw + gap), by = top + h - 82;
            const bool on = i == window_.selected;
            c.Box(bx, by, bw, 50, on ? Rgb(232, 194, 132) : kCardDark), c.Frame(bx, by, bw, 50, on ? kMain : kInkDim, on ? 4 : 2);
            c.Text(small, bx + bw / 2, by + (50 - small.height) / 2, window_.choices[i], kInk, 1);
            if (on) c.cursor[0] = bx + bw - 14, c.cursor[1] = by + 34;
        }
        if (bad_) c.Text(small, 640, top + h + 14, message_, kCoin, 1);
        Footer(c, step_ == Step::kEvent ? "{A}choose     {X}" + window_.choices[window_.count - 1] : "{A}choose     {X}close");
        return std::move(c.px);
    }
    Footer(c, it.trouble ? "{U}choose     {A}put it right     {X}leave" : it.on && it.mod == kPartWorn ? "{U}choose     {X}leave" : it.on ? "{U}choose     {A}undo     {X}leave" : "{U}choose     {A}do it     {X}leave");
    return std::move(c.px);
}
} // namespace gt2game

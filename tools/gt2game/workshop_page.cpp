#include "workshop_page.h"

#include <random>

#include <algorithm>
#include <cmath>
#include <memory>

#include "game/career/car_history.h"
#include "game/career/tuning.h"
#include "gt2formats/semi_auto.h"
#include "gt2formats/car_params.h"
#include "gt2formats/gtmode_tables.h"
#include "gt2formats/units.h"
#include "page_canvas.h"

namespace gt2game {
using namespace gt2;
using namespace page;
namespace {
constexpr int kOil = wear::kService, kClutch = kOil + 1, kTurbo = kOil + 2, kEngine = kOil + 3, kCoils = kOil + 4, kInjectors = kOil + 5, kScanner = wear::kScanner;
bool OfChassis(int kind) { return kind >= chassis::kTyres && kind < chassis::kFirstMore + chassis::kMore; }
bool OfMore(int kind) { return kind >= chassis::kFirstMore && OfChassis(kind); }
constexpr double kMended = .1; // what a rebuild leaves of the wear of the others
constexpr int kRows = 10;      // on the screen
wear::Wear Mended(wear::Wear w, int kind, bool fresh) {
    wear::Part(w, kind) = fresh ? 0 : wear::kRebuilt;
    if (kind == kEngine) w.oil = 0; // it gets fresh oil
    return w;
}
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
} // namespace

std::string WorkshopPage::Name(int kind, const dyno::Parts& parts) {
    switch (kind) {
    case kOil: return "Oil and filter";
    case kClutch: return "Clutch";
    case kTurbo: return "Turbo";
    case kEngine: return "Engine";
    case kCoils: return "Ignition coils";
    case kScanner: return "OBD scanner";
    case chassis::kTyres: return "Tyres";
    case chassis::kPads: return "Brake pads";
    case chassis::kDiscs: return "Brake discs";
    default: if (OfMore(kind)) return chassis::MoreName(kind - chassis::kFirstMore, parts.diesel); return parts.carburettor ? "Carburettor jets" : "Injectors";
    }
}

WorkshopPage::WorkshopPage(career::GarageBlock& garage, int slot, const career::CareerData& data, std::string carName, bool scanner, uint32_t day) : garage_(garage), slot_(slot), data_(data), carName_(std::move(carName)), day_(day), scanner_(scanner) {
    parts_ = DynoPartsOf(data_.tables, Car().config);
    km_ = int(std::lround(career::history::Km(Car())));
    for (const int kind : {kCoils, kInjectors, kEngine, kTurbo, kClutch, kOil})
        if ((kind != kCoils || !parts_.diesel) && (kind != kTurbo || parts_.Turbo())) items_.push_back({kind});
    if (!scanner_) for (const int kind : {chassis::kTyres, chassis::kPads, chassis::kDiscs}) items_.push_back({kind});
    kit_ = career::ChassisKitOf(data_.tables, Car());
    for (int i = 0; i < chassis::kMore; i++) // the ECU knows the fuel pump, the glow plugs and the boost
        if (kit_.Has(i) && (!scanner_ || (chassis::CheckEngine(chassis::kFirstMore + i) && !parts_.carburettor))) items_.push_back({chassis::kFirstMore + i});
    if (!parts_.carburettor && !parts_.pump) items_.push_back({kScanner});
    Refresh();
    const auto notes = chassis::NotesOf(chassis_, kit_.diesel);
    const int first = !faults_.empty() ? faults_[0].kind : !notes.empty() ? notes[0].kind : 0; // what it came for
    for (size_t i = 0; i < items_.size(); i++)
        if (items_[i].kind == first) selected_ = int(i);
    Remark();
}

std::string WorkshopPage::Joke(const gt2::words::Say& list) {
    static std::minstd_rand dice{std::random_device{}()};
    return gt2::words::Pick(list, unsigned(dice()));
}

const gt2::words::JobWords& WorkshopPage::WordsFor(int kind) const {
    using namespace gt2::words;
    const int more = kind - chassis::kFirstMore;
    return kWorkshop[OfMore(kind) ? more == chassis::kPlugs && kit_.diesel ? int(kJobGlow) : kJobGearbox + more
                     : kind == chassis::kTyres ? int(kJobTyres) : kind == chassis::kPads ? int(kJobPads) : kind == chassis::kDiscs ? int(kJobDiscs)
                     : kind == kScanner ? int(kJobScanner) : kind == kInjectors ? parts_.carburettor ? int(kJobJets) : int(kJobInjectors) : kJobOil + (kind - kOil)];
}

void WorkshopPage::Remark(bool done) { // only talk
    if (items_.empty()) return;
    const Item& it = items_[size_t(selected_)];
    const auto& words = WordsFor(it.kind);
    const bool broken = std::ranges::find(faults_, it.kind, &wear::Fault::kind) != faults_.end() || (it.kind == chassis::kTyres && chassis_.old);
    std::string& said = said_[it.kind];
    if (done || said.empty()) said = Joke(done ? words.done : broken || it.used > .4 ? words.worn : it.used > .2 ? gt2::words::kWorkshopUsed : words.fine);
    quote_ = said;
}

void WorkshopPage::Refresh() {
    const auto& car = Car();
    const wear::Wear now = wear::Of(car.config);
    const auto power = [&](const wear::Wear& w) {
        CarConfig c = car.config;
        wear::Put(c, w);
        sim::CarParams record{};
        career::BuildMenuRecord(data_.tables, c, record);
        uint8_t figures[0x200]{};
        career::CarPowerFigures(record, figures);
        return figures[0] | figures[1] << 8;
    };
    warranty_ = career::WarrantyOf(car, data_);
    uint32_t value = 0;
    if (const auto row = FindCatalogueRow(data_.tables, car.carId)) value = CarCatalogueAt(data_.tables, *row).price;
    faults_ = wear::FaultsOf(now, parts_), power_ = power(now);
    chassis_ = career::history::ChassisOf(car);
    for (Item& it : items_) {
        if (OfMore(it.kind)) {
            it.used = chassis_.more[size_t(it.kind - chassis::kFirstMore)];
            it.fresh = it.used < .005 ? 0 : career::MorePrice(data_.tables, car, it.kind, false);
            it.rebuild = it.used >= .2 && it.used < 1 - wear::kBeyond ? career::MorePrice(data_.tables, car, it.kind, true) : 0;
            it.powerRebuilt = it.powerFresh = power_;
            continue;
        }
        if (OfChassis(it.kind)) {
            it.used = it.kind == chassis::kTyres ? std::max(chassis_.front, chassis_.rear) : it.kind == chassis::kPads ? chassis_.pads : chassis_.discs;
            it.fresh = it.used < .005 && !(it.kind == chassis::kTyres && chassis_.old) ? 0 : career::ChassisPrice(data_.tables, car, it.kind);
            it.rebuild = it.kind == chassis::kDiscs && it.used >= .15 && it.used < .9 ? career::TurnedDiscsPrice(data_.tables, car) : 0;
            it.powerRebuilt = it.powerFresh = power_;
            continue;
        }
        if (it.kind == kScanner) {
            wear::Wear cleared = now;
            cleared.code = false, it.used = now.code, it.powerRebuilt = power(cleared);
            continue;
        }
        const int part = career::FittedPartPrice(data_.tables, car.carId, parts_, it.kind);
        wear::Wear copy = now;
        it.used = wear::Part(copy, it.kind);
        it.rebuild = wear::RebuildPrice(it.kind, value, parts_, now, part), it.fresh = it.used < .005 ? 0 : wear::NewPrice(it.kind, value, parts_, part);
        if (it.rebuild >= it.fresh) it.rebuild = 0;
        // What breaks is the dealer's; oil and the clutch are the driver's.
        it.covered = warranty_.left && !warranty_.lost && it.kind != kOil && it.kind != kClutch && std::ranges::find(faults_, it.kind, &wear::Fault::kind) != faults_.end();
        if (it.covered) it.rebuild = 0;
        it.powerRebuilt = power(Mended(now, it.kind, false)), it.powerFresh = power(Mended(now, it.kind, true));
    }
}

void WorkshopPage::Store() {
    auto& car = Car();
    std::vector<uint8_t> scratch(0x400, 0); // the figures of the garage follow
    auto sheet = std::make_unique<career::TuneSheet>();
    career::LoadCarSheet(*sheet, car, data_.tables);
    career::StoreCarSheet(car, *sheet, data_.tables, career::BuildScratch{scratch.data()});
    Refresh();
}

bool WorkshopPage::Move(int by) {
    const int to = std::clamp(selected_ + by, 0, int(items_.size()) - 1);
    if (to == selected_) return false;
    selected_ = to, message_.clear(), bad_ = false, asked_ = 0, Remark();
    return true;
}

bool WorkshopPage::ClearCodes() {
    wear::Wear now = wear::Of(Car().config);
    bad_ = true, asked_ = 0;
    if (parts_.carburettor || parts_.pump) return message_ = "There is no computer in this car. Nothing to clear.", false;
    if (!now.code && std::any_of(faults_.begin(), faults_.end(), [](const wear::Fault& f) { return f.kind == wear::kBlanked; })) return message_ = "EGR code. It comes straight back: there is a beer can in there.", false;
    if (!now.code) return message_ = "No fault codes stored.", false;
    if (wear::Dead(now)) return message_ = "The code comes straight back. Mend the part first.", false;
    now.code = bad_ = false, message_ = "Code cleared. The ECU gives full power again.";
    wear::Put(Car().config, now), Store();
    return true;
}

bool WorkshopPage::MendChassis(int kind, bool fresh) {
    if (kind == chassis::kTyres) chassis_.front = chassis_.rear = 0, chassis_.old = false;
    else if (kind == chassis::kPads) chassis_.pads = 0;
    else if (OfMore(kind)) chassis_.more[size_t(kind - chassis::kFirstMore)] = fresh ? 0 : kMended;
    else chassis_.discs = fresh ? 0 : .1;
    career::history::KeepChassis(Car(), chassis_, day_);
    Refresh();
    message_ = OfMore(kind) ? fresh ? "Done. As good as new." : "Rebuilt. Not new, but healthy." : kind == chassis::kTyres ? "Done. Four new tyres." : kind == chassis::kPads ? "Done. New pads, front and rear." : fresh ? "Done. New discs." : "Done. The discs run true again.";
    return true;
}

bool WorkshopPage::Accept(bool fresh) {
    const bool done = Work(fresh);
    if (done) Remark(true);
    return done;
}

bool WorkshopPage::Work(bool fresh) {
    const Item it = items_[size_t(selected_)];
    const int price = fresh ? it.fresh : it.rebuild, ask = fresh ? 2 : 1;
    bad_ = true;
    if (scanner_ || it.kind == kScanner) return ClearCodes();
    if (it.covered) {
        bad_ = false;
        if (!fresh) return message_ = "The warranty fits a new one, free.", false;
        if (asked_ != 2) return asked_ = 2, message_ = "Under warranty: a new one, free. Press again to confirm.", false;
        asked_ = 0;
        wear::Put(Car().config, Mended(wear::Of(Car().config), it.kind, true)), Store();
        const bool code = wear::LimpMode(wear::Of(Car().config), parts_);
        return message_ = code ? "Done, the dealer pays. Now clear the code with the OBD scanner." : "Done. The dealer pays.", true;
    }
    if (!price) {
        asked_ = 0;
        message_ = !it.fresh ? "This one is as good as new." : it.kind == chassis::kTyres ? "Tyres cannot be rebuilt. Fit new ones." : it.kind == chassis::kPads ? "Pads cannot be rebuilt. Fit new ones." : OfMore(it.kind) && !career::MorePrice(data_.tables, Car(), it.kind, true) ? "These cannot be rebuilt. Only new ones help." : it.kind == kCoils ? "Coils cannot be rebuilt. Fit new ones." : it.kind == kInjectors && it.used < .1 ? "They are clean. Only new ones are better." : it.kind == kOil ? "Old oil is only good for a new change." : it.used > .5 ? "Too far gone for a rebuild." : "It does not need a rebuild yet.";
        return false;
    }
    if (price > garage_.money) return asked_ = 0, message_ = Joke(gt2::words::kWorkshopBroke), false;
    bad_ = false;
    if (asked_ != ask) return asked_ = ask, message_ = std::string(fresh ? it.kind == kOil ? "Change it for $" : OfChassis(it.kind) && !OfMore(it.kind) ? it.kind == chassis::kTyres ? "A new set for $" : "New ones for $" : "Fit a new one for $" : it.kind == chassis::kDiscs ? "Turn them for $" : it.kind == kInjectors ? "Clean them for $" : "Rebuild it for $") + Thousands(price) + "? Press again to confirm.", false;
    asked_ = 0, garage_.money -= price;
    if (OfChassis(it.kind)) return MendChassis(it.kind, fresh);
    auto& car = Car();
    wear::Put(car.config, Mended(wear::Of(car.config), it.kind, fresh));
    Store();
    if (const wear::Wear now = wear::Of(car.config); wear::LimpMode(now, parts_) && !wear::Dead(now)) return message_ = "Done. Now clear the code with the OBD scanner, or the limp mode stays.", true;
    message_ = fresh ? "Done. As good as new." : it.kind == kInjectors ? "Cleaned. Good for a long while." : "Rebuilt. Not new, but healthy.";
    return true;
}

std::vector<uint32_t> WorkshopPage::DrawScanner() const {
    Canvas c;
    const auto &small = font::kSmall, &medium = font::kMedium;
    const bool computer = !parts_.carburettor && !parts_.pump, stored = wear::Of(Car().config).code;
    const auto row = FindCatalogueRow(data_.tables, Car().carId);
    const int short_ = row ? CarCatalogueAt(data_.tables, *row).year : 0, year = !short_ ? 0 : short_ >= 50 ? 1900 + short_ : 2000 + short_;
    Header(c, "OBD SCANNER", computer ? career::SocketName(career::SocketOf(PlainCarName(carName_), year, parts_.diesel)) : "No computer in this car", garage_.money);
    c.Text(medium, 40, 76, carName_, kText);
    c.Text(small, 60 + Canvas::Width(medium, carName_), 83, Thousands(km_) + " km", kDim);
    c.Text(small, 54, 128, "System", kMain), c.Text(small, 262, 128, computer ? "Live data" : "Compression, plugs", kMain), c.Text(small, 786, 128, "Code", kMain, 2);
    constexpr int kTop = 160;
    const int kRow = RowHeight();
    const auto notes = chassis::NotesOf(chassis_, kit_.diesel);
    for (size_t i = 0; i < items_.size(); i++) {
        const Item& p = items_[i];
        const bool on = int(i) == selected_;
        const int y = kTop + int(i) * kRow, left = std::clamp(int((1 - p.used) * 100 + 1e-6), 0, 100), text = y + (kRow - 32) / 2, bar = y + kRow / 2 - 6;
        Row(c, 40, y, 760, kRow - 6, on, false);
        if (on) c.cursor[0] = 792, c.cursor[1] = y + kRow / 2 + 1;
        c.Text(small, 54, text, p.kind == kScanner ? "ECU memory" : Name(p.kind, parts_), kText);
        const auto fault = std::ranges::find_if(faults_, [&](const auto& f) { return f.kind == p.kind; });
        if (p.kind != kScanner) {
            const uint32_t colour = left >= 60 ? kGood : left >= 30 ? kWarn : kBad;
            c.Box(262, bar, 150, 10, kLine), c.Box(262, bar, 150 * left / 100, 10, colour);
            c.Text(small, 488, text, left || p.kind != kCoils ? std::to_string(left) + "%" : "dead", colour, 2);
        } else c.Text(small, 262, text, stored ? "Fault code stored" : "Empty", stored ? kBad : kGood);
        if (fault != faults_.end()) c.Text(small, 786, text, fault->label, fault->lamp > 1 ? kBad : kMain, 2);
        else if (std::ranges::find(notes, p.kind, &chassis::Note::kind) != notes.end()) c.Text(small, 786, text, p.kind == chassis::kFirstMore + chassis::kCooler ? "BOOST LEAK" : p.kind == chassis::kFirstMore + chassis::kPump ? "FUEL LOW" : kit_.diesel ? "GLOW PLUGS" : "MISFIRE", kMain, 2);
        else if (p.kind == kScanner) c.Text(small, 786, text, stored ? "STORED" : "OK", stored ? kBad : kGood, 2);
        else c.Text(small, 786, text, left < 40 ? p.kind == kOil ? "OLD" : "WORN" : "OK", left < 40 ? kWarn : kGood, 2);
    }
    constexpr int kX = 842, kRight = 1218;
    const Item& it = items_[size_t(selected_)];
    const auto fault = std::ranges::find(faults_, it.kind, &wear::Fault::kind);
    Panel(c, 820, 80, 420, 352);
    c.Text(small, kX, 92, it.kind == kScanner ? "ECU memory" : Name(it.kind, parts_), kMain), c.Box(kX, 121, kRight - kX, 2, kMainDark);
    int y = 134;
    if (fault != faults_.end()) {
        const uint32_t colour = fault->lamp > 1 ? kBad : kMain;
        c.Arc(1196, 104, 0, 9, -181, 181, colour);
        c.Text(small, kX, y, fault->name, colour);
        y = Wrapped(c, small, kX, y + 34, kRight - kX, fault->text, Grey(214)) + 10;
        Wrapped(c, small, kX, y, kRight - kX, it.kind == kScanner ? "{A}clears it." : fault->cure, kText);
    } else if (const auto n = std::ranges::find(notes, it.kind, &chassis::Note::kind); n != notes.end()) {
        c.Text(small, kX, y, n->title, kMain);
        y = Wrapped(c, small, kX, y + 34, kRight - kX, n->text, Grey(214)) + 10;
        Wrapped(c, small, kX, y, kRight - kX, n->cure, kText);
    } else Wrapped(c, small, kX, y, kRight - kX, it.kind == kScanner && stored ? "A code is stored. While it is there, the ECU stays in limp mode." : it.kind == kScanner ? "No codes stored." : it.used > .6 ? it.kind == kOil ? "No fault, but it is old. Fresh oil is cheap." : "No fault yet, but it is worn." : "Nothing to complain about.", Grey(214));
    Panel(c, 820, 446, 420, 204);
    c.Text(small, kX, 458, "Repairs", kMain), c.Box(kX, 487, kRight - kX, 2, kMainDark);
    Wrapped(c, small, kX, 498, kRight - kX, warranty_.left && !warranty_.lost ? Format("The Workshop on the map repairs it. The dealer's warranty still runs for %d km.", warranty_.left) : std::string("The scanner only reads and clears codes. The Workshop on the map repairs the car."), Grey(214));
    if (!message_.empty()) c.Text(small, 54, 606, message_, bad_ ? kBad : kGood);
    Footer(c, std::string("{U}system     ") + (computer ? "{A}clear codes     " : "") + "{X}leave");
    return std::move(c.px);
}

int WorkshopPage::Top() const { return std::clamp(selected_ - kRows / 2, 0, std::max(0, int(items_.size()) - kRows)); }


std::vector<uint32_t> WorkshopPage::Draw() const {
    if (scanner_) return DrawScanner();
    Canvas c;
    const auto &small = font::kSmall, &medium = font::kMedium;
    Header(c, "WORKSHOP", "Repairs and service", garage_.money);
    const int top = Top();
    c.Text(medium, 40, 76, carName_, kText);
    c.Text(small, 60 + Canvas::Width(medium, carName_), 83, Thousands(km_) + " km", kDim);
    c.Text(small, 54, 128, "Part", kMain), c.Text(small, 262, 128, "Condition", kMain), c.Text(small, 640, 128, "Rebuild", kMain, 2), c.Text(small, 786, 128, "New part", kMain, 2);
    constexpr int kTop = 160;
    const int kRow = RowHeight();
    if (top + kRows < int(items_.size()) && message_.empty()) c.Text(small, 420, 602, "more below", kDim, 1);
    for (size_t i = size_t(top); i < items_.size() && int(i) < top + kRows; i++) {
        const Item& p = items_[i];
        const bool on = int(i) == selected_;
        const int y = kTop + (int(i) - top) * kRow, left = std::clamp(int((1 - p.used) * 100 + 1e-6), 0, 100), text = y + (kRow - 32) / 2, bar = y + kRow / 2 - 6;
        const uint32_t colour = left >= 60 ? kGood : left >= 30 ? kWarn : kBad;
        Row(c, 40, y, 760, kRow - 6, on, false);
        if (on) c.cursor[0] = 792, c.cursor[1] = y + kRow / 2 + 1;
        c.Text(small, 54, text, Name(p.kind, parts_), kText);
        if (p.kind == kScanner) {
            c.Text(small, 262, text, p.used > 0 ? "Fault code stored" : "No codes", p.used > 0 ? kBad : kGood);
            c.Text(small, 786, text, p.used > 0 ? "clear" : "-", p.used > 0 ? kText : Grey(96), 2);
            continue;
        }
        c.Box(262, bar, 150, 10, kLine), c.Box(262, bar, 150 * left / 100, 10, colour);
        c.Text(small, 488, text, left || p.kind != kCoils ? std::to_string(left) + "%" : "dead", colour, 2);
        const auto price = [&](int x, int v) { c.Text(small, x, text, v ? "$" + Thousands(v) : "-", !v ? Grey(96) : v <= garage_.money ? kText : kBad, 2); };
        price(640, p.rebuild);
        if (p.covered) c.Text(small, 786, text, "warranty", kGood, 2);
        else price(786, p.fresh);
    }
    const Item& it = items_[size_t(selected_)];
    const auto fault = std::ranges::find(faults_, it.kind, &wear::Fault::kind);
    constexpr int kX = 842, kRight = 1218;
    Panel(c, 820, 80, 420, 352);
    c.Text(small, kX, 92, Name(it.kind, parts_), kMain), c.Box(kX, 121, kRight - kX, 2, kMainDark);
    int y = 134;
    if (fault != faults_.end()) {
        const uint32_t colour = fault->lamp > 1 ? kBad : kMain;
        c.Arc(1196, 104, 0, 9, -181, 181, colour);
        c.Text(small, kX, y, fault->lamp > 1 ? "STOP ENGINE" : "CHECK ENGINE", colour), c.Text(small, kX, y + 28, fault->name, colour);
        y = Wrapped(c, small, kX, y + 62, kRight - kX, fault->text, Grey(214));
    } else if (OfChassis(it.kind)) {
        const auto notes = chassis::NotesOf(chassis_, kit_.diesel);
        if (const auto n = std::ranges::find(notes, it.kind, &chassis::Note::kind); n != notes.end()) {
            c.Text(small, kX, y, n->title, kBad);
            y = Wrapped(c, small, kX, y + 34, kRight - kX, n->text, Grey(214));
        } else y = Wrapped(c, small, kX, y, kRight - kX, WordsFor(it.kind).text, Grey(214));
    } else {
        y = Wrapped(c, small, kX, y, kRight - kX, WordsFor(it.kind).text, Grey(214));
    }
    y += 10;
    const auto line = [&](std::string_view what, const std::string& value, uint32_t colour) { c.Text(small, kX, y, what, kDim), c.Text(small, kRight, y, value, colour, 2), y += 30; };
    const auto powers = [&](int then) { return Format("%d > %d %s", DisplayPower(power_), DisplayPower(then), PowerWord()); };
    if (OfMore(it.kind)) {
        const auto s = chassis::SymptomsOf(chassis_, kit_);
        const int part = it.kind - chassis::kFirstMore;
        const std::pair<const char*, int> now[] = {{"Shifts that grind", s.grind}, {"Lock lost", s.lock}, {"Vibration", s.shake}, {"Damping lost", s.dampers}, {"Power lost", chassis::SymptomsOf({.more = {0, 0, 0, 0, chassis_.more[chassis::kExhaust]}}, kit_).drag}, {"Boost lost", s.leak}, {"Fuel short at the top", s.pump}, {kit_.diesel ? "Weaker when cold" : "Sparks lost", s.plugs + s.cold}};
        line(now[part].first, Format("%d%%", now[part].second), now[part].second < 5 ? kGood : now[part].second < 20 ? kWarn : kBad);
    } else if (OfChassis(it.kind)) {
        const auto left = [](double used) { return std::to_string(std::clamp(int((1 - used) * 100 + 1e-6), 0, 100)) + "%"; };
        const auto tone = [](int loss, int warn) { return loss < warn ? kGood : loss < 2 * warn ? kWarn : kBad; };
        if (it.kind == chassis::kTyres) {
            line("Tread, front / rear", left(chassis_.front) + " / " + left(chassis_.rear), kText);
            const int front = chassis::GripLoss(chassis_.front, chassis_.old), rear = chassis::GripLoss(chassis_.rear, chassis_.old);
            line("Grip lost", Format("%d%% / %d%%", front, rear), tone(std::max(front, rear), 6));
        } else line("Brakes lost, cold", Format("%d%%", chassis::BrakeLoss(chassis_)), tone(chassis::BrakeLoss(chassis_), 15));
    }
    if (it.rebuild) {
        CarConfig after = Car().config; // the save rounds it
        wear::Put(after, Mended(wear::Of(after), it.kind, false));
        wear::Wear w = wear::Of(after);
        line(it.kind == chassis::kDiscs ? "After turning" : it.kind == kInjectors ? "After cleaning" : "After a rebuild", it.kind == chassis::kDiscs || OfMore(it.kind) ? "90%" : Format("%d%%", int((1 - wear::Part(w, it.kind)) * 100 + 1e-6)), kGood);
    }
    if (it.fresh && (it.powerFresh != power_)) line(it.rebuild ? "Power, rebuilt" : "Power", powers(it.rebuild ? it.powerRebuilt : it.powerFresh), kGood);
    if (it.kind == kScanner) { if (it.used > 0 && it.powerRebuilt != power_) line("Power", powers(it.powerRebuilt), kGood); }
    else if (!it.fresh) line("Condition", "like new", kGood);
    Panel(c, 820, 446, 420, 204);
    if (warranty_.left) {
        c.Text(small, kX, 458, "Dealer's warranty", kMain), c.Box(kX, 487, kRight - kX, 2, kMainDark);
        Wrapped(c, small, kX, 498, kRight - kX, warranty_.lost ? std::string("Void: ") + warranty_.lost + ". Take it off and the warranty is back." : Format("%d km left. New parts for what breaks, free. Not for oil and the clutch. Tuning ends it.", warranty_.left), warranty_.lost ? kMain : Grey(214));
    } else {
        c.Text(small, kX, 458, "The mechanic says", kMain), c.Box(kX, 487, kRight - kX, 2, kMainDark);
        Wrapped(c, small, kX, 498, kRight - kX, "\"" + quote_ + "\"", Grey(214));
    }
    if (!message_.empty()) c.Text(small, 54, 606, message_, bad_ ? kBad : asked_ ? kMain : kGood);
    Footer(c, it.kind == kScanner ? "{U}part     {A}clear codes     {X}leave" : it.kind == kOil ? "{U}part     {Y}change     {X}leave" : it.kind == chassis::kTyres || it.kind == chassis::kPads ? "{U}part     {Y}new set     {X}leave" : OfMore(it.kind) && !career::MorePrice(data_.tables, Car(), it.kind, true) ? "{U}part     {Y}new part     {X}leave" : it.kind == chassis::kDiscs ? "{U}part     {A}turn     {Y}new discs     {X}leave" : it.kind == kInjectors ? "{U}part     {A}clean     {Y}new part     {X}leave" : "{U}part     {A}rebuild     {Y}new part     {X}leave");
    return std::move(c.px);
}
} // namespace gt2game

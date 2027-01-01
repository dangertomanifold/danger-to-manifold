#include "gt2formats/manual_swap.h"
#include "gt2formats/semi_auto.h"
#include "body_page.h"

#include <algorithm>
#include <cmath>
#include <memory>

#include "game/career/tuning.h"
#include "gt2formats/special_paint.h"
#include "gt2formats/car_info.h"
#include "gt2formats/car_wear.h"
#include "gt2formats/gtmode_tables.h"
#include "garage_room.h"
#include "page_canvas.h"
#include "showroom_page.h"
#include "wheel_page.h"

namespace gt2game {
using namespace gt2;
using namespace page;

namespace {
constexpr int kRacingPart = 0x22, kKit = 0x40; // one purchase opens every body; the kits' names are parts 0x40 + stage
constexpr int kTop = 76, kLeft = 40, kWide = 744, kBottom = 624, kColumns = 3, kGap = 8;
constexpr int kDoorTop = 84, kDoorW = 366, kDoorH = 266, kDoorGap = 12, kBodyH = 44; // the doors: pictures, two in a row

uint32_t ChipColour(uint16_t c) { // 15 bits, red lowest
    const auto wide = [](int v) { return v << 3 | v >> 2; };
    return Rgb(wide(c & 31), wide(c >> 5 & 31), wide(c >> 10 & 31));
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

int Wrapped(Canvas& c, const font::Font& f, int x, int y, int width, std::string_view text, uint32_t colour, int pitch) { // the y after the last line
    std::string line;
    for (std::string_view left = gt2::lang::Tr(text); !left.empty();) {
        const size_t end = std::min(left.find(' '), left.size());
        const std::string longer = line.empty() ? std::string(left.substr(0, end)) : line + " " + std::string(left.substr(0, end));
        if (Canvas::Width(f, longer) > width) c.Text(f, x, y, line, colour), y += pitch, line = left.substr(0, end);
        else line = longer;
        left.remove_prefix(std::min(end + 1, left.size()));
    }
    c.Text(f, x, y, line, colour);
    return y + pitch;
}

void Swatches(Canvas& c, const std::vector<BodyShop::Colour>& colours, int top, int selected, int fitted) {
    const auto& small = font::kSmall;
    const int count = int(colours.size()), rows = (count + kColumns - 1) / kColumns;
    if (!rows) return;
    const int pitch = std::clamp((kBottom - 8 - top) / rows, 30, 76), h = pitch - 6, w = (kWide - (kColumns - 1) * kGap) / kColumns;
    for (int i = 0; i < count; i++) {
        const auto& colour = colours[size_t(i)];
        const int x = kLeft + i % kColumns * (w + kGap), y = top + i / kColumns * pitch, chip = h < 40 ? h : std::min(64, h * 3 / 2); // the long lists leave the room to the names
        const bool on = i == selected;
        Row(c, x, y, w, h, on, false);
        c.Round(x + 7, y + 5, chip, h - 10, 6, colour.chip), c.Round(x + 7, y + 5, chip, h - 10, 6, Grey(130), 1);
        c.Text(small, x + chip + 18, y + (h - small.height) / 2, Fit(small, colour.name, w - chip - 26), kText);
        if (i == fitted) c.Box(x, y, 4, h, kGood);
        if (on) c.cursor[0] = x + w - 28, c.cursor[1] = y + h / 2;
    }
}

// ---- the doors' pictures

namespace doors {
#include "body_doors.inc"
}
using garage_room::Decode;
using Picture = garage_room::Car;

const Picture& KitArt(const std::string& photo) { // by the kit's photo in the pack
    static const Picture e46 = Decode(doors::kKitE46Png, doors::kKitE46Bytes, 0), sedan = Decode(doors::kKitSedanPng, doors::kKitSedanBytes, 0),
                         coupe = Decode(doors::kKitCoupePng, doors::kKitCoupeBytes, 0), ae86 = Decode(doors::kKitAe86Png, doors::kKitAe86Bytes, 0);
    return photo.find("gt-sedan") != photo.npos ? sedan : photo.find("gt-coupe") != photo.npos ? coupe : photo.find("ae86") != photo.npos ? ae86 : e46;
}

// Sample bonnets in the car's own colours, the present one in the middle. The picture is stored as light: what black paint
// gives back, and what white paint adds to that, both as the square root of a sixth.
Picture PaintArt(const std::vector<BodyShop::Colour>& colours, int present, int width) {
    static const Picture base = Decode(doors::kPaintBasePng, doors::kPaintBaseBytes, 0), gain = Decode(doors::kPaintGainPng, doors::kPaintGainBytes, 0);
    constexpr double kMost = 6, kPitch = 122, kLight = .95; // pixels from one bonnet to the next
    constexpr int kSteps = 2048;
    static const std::vector<uint8_t> film = [] { // the square root of light to a pixel, highlights rolled off
        std::vector<uint8_t> out(kSteps + 1);
        for (int i = 0; i <= kSteps; i++) {
            const double r = double(i) / kSteps, x = r * r * kMost * kLight, y = std::clamp(x * (2.51 * x + .03) / (x * (2.43 * x + .59) + .14), 0.0, 1.0);
            out[size_t(i)] = uint8_t(255 * (y <= .0031308 ? y * 12.92 : 1.055 * std::pow(y, 1 / 2.4) - .055) + .5);
        }
        return out;
    }();
    const auto linear = [](uint32_t v) { const double s = v / 255.0; return s <= .04045 ? s / 12.92 : std::pow((s + .055) / 1.055, 2.4); };
    Picture out{width, base.height, std::vector<uint32_t>(size_t(width) * size_t(base.height))};
    // Beside the present colour stand those least like it and like each other.
    std::vector<uint32_t> cards;
    if (!colours.empty()) cards.push_back(colours[size_t(std::clamp(present, 0, int(colours.size()) - 1))].chip);
    while (cards.size() < std::min<size_t>(7, colours.size())) {
        int best = -1;
        uint32_t next = 0;
        for (const auto& colour : colours) {
            int nearest = 1 << 30;
            for (const uint32_t card : cards) {
                int d = 0;
                for (int n = 0; n < 24; n += 8) { const int by = int(card >> n & 255) - int(colour.chip >> n & 255); d += by * by; }
                nearest = std::min(nearest, d);
            }
            if (nearest > best) best = nearest, next = colour.chip;
        }
        cards.push_back(next);
    }
    const int count = int(cards.size()), left = (base.width - width) / 2;
    for (int x = 0; x < width; x++) {
        const int k = int(std::floor((x + .5 - width / 2.0) / kPitch + .5));
        const uint32_t chip = count ? cards[size_t((k > 0 ? 2 * k - 1 : -2 * k) % count)] : Grey(120); // 0, right, left, right...
        const double paint[3] = {linear(chip & 255), linear(chip >> 8 & 255), linear(chip >> 16 & 255)};
        for (int y = 0; y < base.height; y++) {
            const size_t at = size_t(y) * size_t(base.width) + size_t(left + x);
            uint32_t pixel = 0;
            for (int n = 0; n < 3; n++) {
                const double a = (base.pixels[at] >> n * 8 & 255) / 255.0, b = (gain.pixels[at] >> n * 8 & 255) / 255.0;
                pixel |= uint32_t(film[size_t(std::min(1.0, std::sqrt(a * a + b * b * paint[n])) * kSteps)]) << n * 8;
            }
            out.pixels[size_t(y) * size_t(width) + size_t(x)] = pixel;
        }
    }
    return out;
}

// A door: its picture to the rounded edge, darker towards the words at the foot; the others stand in the dark.
void PutDoor(Canvas& c, const Picture& p, int x, int y, bool lit) {
    constexpr double r = 14;
    for (int j = 0; j < p.height; j++) {
        const double foot = std::clamp((j - (p.height - 124)) / 84.0, 0.0, 1.0), shade = (lit ? 1 : .62) * (1 - .86 * foot * foot * (3 - 2 * foot));
        for (int i = 0; i < p.width; i++) {
            const double dx = std::max({r - i - .5, i + .5 - (p.width - r), 0.0}), dy = std::max({r - j - .5, j + .5 - (p.height - r), 0.0});
            c.Blend(x + i, y + j, Mix(Raw(0), p.pixels[size_t(j) * size_t(p.width) + size_t(i)] | 0xFF000000u, shade), std::clamp(r + .5 - std::hypot(dx, dy), 0.0, 1.0));
        }
    }
    c.Round(x, y, p.width, p.height, r, lit ? kCoin : kText, lit ? 5 : 3);
}
} // namespace

BodyShop::BodyShop(career::GarageBlock& garage, int slot, const career::CareerData& data, const MenuPages& names, const CarColorNames* colours)
    : garage_(garage), slot_(slot), data_(data) {
    const career::GarageCar& owned = career::GarageCarAt(garage_, slot_);
    if (const auto* info = data_.cars.Find(owned.carId)) car_ = gt2::manual::NameOf(data_.tables, info->carId, owned.config, info->name);
    const auto add = [&](int stage, uint32_t model, std::string name) {
        Body b;
        b.stage = stage, b.model = model, b.name = std::move(name);
        if (const auto* info = data_.cars.Find(model)) {
            const size_t named = info->retailPaintCount ? info->retailPaintCount : info->paintIds.size(); // the disc's list ends there
            std::vector<uint16_t> words;
            if (colours) words = colours->NameIndices(size_t(data_.cars.IndexOf(model)), named);
            for (size_t i = 0; i < info->paintIds.size(); i++) {
                Colour colour;
                colour.id = info->paintIds[i];
                if (i < info->chipColors.size()) colour.chip = ChipColour(info->chipColors[i]);
                if (i < words.size() && words[i] < colours->NameCount()) colour.name = colours->Name(words[i]);
                if (colour.name.empty()) colour.name = Format(stage && !kits_ ? "Livery %d" : "Colour %d", int(i) + 1);
                b.colours.push_back(std::move(colour));
            }
        }
        bodies_.push_back(std::move(b));
    };
    auto sheet = std::make_unique<career::TuneSheet>();
    career::LoadCarSheet(*sheet, owned, data_.tables);
    const int racing = career::PartRow(data_.tables, kRacingPart, owned.carId) < 0 ? 0 : career::RacingBodyCount(*sheet);
    const auto* stock = names.PartTextOf(owned.carId, kKit);
    kits_ = stock != nullptr;
    if (racing && int32_t(sheet->racingModifyRow[0]) >= 0) {
        add(0, sheet->racingModify[0].modelId ? sheet->racingModify[0].modelId : owned.carId, stock ? stock->name : "Stock body");
        for (int i = 1; i <= racing; i++) {
            const auto* kit = names.PartTextOf(owned.carId, kKit + i);
            if (kit && kitPicture_.empty()) kitPicture_ = kit->picture;
            add(i, sheet->racingModify[i].modelId, kit ? kit->name : racing == 1 ? "Racing body" : Format("Racing body %d", i));
        }
    } else add(0, owned.modelId, "Stock body");
    Refresh();
}

void BodyShop::Refresh() {
    const uint32_t model = career::GarageCarAt(garage_, slot_).modelId;
    fitted_ = 0;
    for (size_t i = 0; i < bodies_.size(); i++) if (bodies_[i].model == model) fitted_ = int(i);
    body_ = fitted_, paint_ = PaintOnCar();
    parts_ = styling::PartsOf(model, kinds_.contains(model) ? kinds_[model] : 0);
    part_ = std::clamp(part_, 0, std::max(0, int(parts_.size()) - 1));
    option_ = parts_.empty() ? 0 : styling::Fitted(StylingOnCar(), Part());
    const bool last = !doors_.empty() && door_ + 1 == int(doors_.size());
    doors_ = {kPaint}; // the wheels have a shop of their own on the map
    if (bodies_.size() > 1) doors_.push_back(kBodies);
    if (!parts_.empty()) doors_.push_back(kStyling);
    doors_.push_back(kColours);
    if (last || door_ >= int(doors_.size())) door_ = int(doors_.size()) - 1;
    Quiet();
}

int BodyShop::PaintOnCar() const {
    const auto& list = bodies_[size_t(fitted_)].colours;
    for (size_t i = 0; i < list.size(); i++) if (list[i].id == uint8_t(career::GarageCarAt(garage_, slot_).paint)) return int(i);
    return 0;
}
uint32_t BodyShop::IconicOnCar() const { return special::NumberOf(career::GarageCarAt(garage_, slot_).paint); }

const std::vector<BodyShop::Colour>& BodyShop::IconicColours() {
    static const std::vector<Colour> shelf = [] {
        std::vector<Colour> out;
        for (const uint32_t n : special::kShelf) out.push_back({0, special::Of(n).rgb | 0xFF000000u, special::Of(n).name, n});
        return out;
    }();
    return shelf;
}

bool BodyShop::TakesIconic() const {
    const auto seen = plain_.find(Shown().model);
    return Shown().colours.size() > 1 && (seen == plain_.end() || !seen->second);
}

bool BodyShop::SameColour() const {
    if (Iconic()) return IconicOnCar() == IconicColours()[size_t(famous_)].number;
    return paint_ == PaintOnCar() && (room_ != kColours || !IconicOnCar());
}

int BodyShop::Paint() const {
    if (room_ == kDoors || room_ == kStyling) return int(special::Index(uint32_t(PaintOnCar()), IconicOnCar()));
    if (Iconic()) return int(special::Index(uint32_t(PaintOnCar()), TakesIconic() ? IconicColours()[size_t(famous_)].number : 0));
    // A body kit keeps the colour of the car; a livery is a colour of its own.
    const auto& list = Shown().colours;
    const bool kept = room_ == kBodies && (body_ == fitted_ || kits_) && size_t(paint_) < list.size() && list[size_t(paint_)].id == uint8_t(career::GarageCarAt(garage_, slot_).paint);
    return int(special::Index(uint32_t(paint_), kept ? IconicOnCar() : 0));
}

std::string BodyShop::ColourName() const {
    const uint32_t index = uint32_t(Paint()), number = special::IndexNumber(index);
    const auto& list = Shown().colours;
    return number ? special::Of(number).name : special::FactoryIndex(index) < list.size() ? list[special::FactoryIndex(index)].name : "";
}

bool BodyShop::TurnTab(int by) {
    if (room_ != kColours || (by > 0) == iconic_) return false;
    iconic_ = by > 0;
    Quiet();
    return true;
}

void BodyShop::Choose(int body) {
    body_ = body, paint_ = 0;
    if (body_ == fitted_) paint_ = PaintOnCar();
    else for (size_t i = 0; i < Shown().colours.size(); i++) if (Shown().colours[i].id == uint8_t(career::GarageCarAt(garage_, slot_).paint)) paint_ = int(i);
    Quiet();
}

bool BodyShop::Move(int dx, int dy) {
    if (room_ == kDoors) {
        // Two in a row; when their number is odd the last lies under both, two alone lie one above the other.
        const int count = int(doors_.size()), wide = count == 2 ? 1 : 2, row = door_ / wide, rows = (count + wide - 1) / wide;
        const int down = std::clamp(row + dy, 0, rows - 1), across = std::clamp(door_ % wide + dx, 0, wide - 1);
        const int to = std::min(down * wide + across, count - 1);
        return to == door_ ? false : (door_ = to, true);
    }
    if (room_ == kStyling) {
        if (dx) {
            const int count = int(Part().options.size()) + 1;
            option_ = (option_ + dx + count) % count;
            return Quiet(), true;
        }
        const int to = std::clamp(part_ + dy, 0, int(parts_.size()) - 1);
        return to == part_ ? false : (part_ = to, option_ = styling::Fitted(StylingOnCar(), Part()), Quiet(), true);
    }
    const int count = int(Shown().colours.size());
    if (room_ == kBodies) {
        if (dy) {
            const int to = std::clamp(body_ + dy, 0, int(bodies_.size()) - 1);
            return to == body_ ? false : (Choose(to), true);
        }
        if (count < 2 || !dx) return false;
        paint_ = ((paint_ + dx) % count + count) % count;
        Quiet();
        return true;
    }
    if (onTabs_) return dx ? TurnTab(dx) : dy > 0 && (!iconic_ || TakesIconic()) ? (onTabs_ = false, true) : false;
    int& cursor = iconic_ ? famous_ : paint_;
    const int to = cursor + dx + dy * kColumns;
    if (dy < 0 && to < 0) return onTabs_ = true;
    if (to < 0 || to >= (iconic_ ? int(IconicColours().size()) : count) || to == cursor) return false;
    cursor = to;
    Quiet();
    return true;
}

int BodyShop::Price() const {
    if (room_ == kStyling) return styling::Price(StylingOnCar(), Part(), option_);
    if (room_ == kBodies && !career::PartOwned(career::GarageCarAt(garage_, slot_), kRacingPart) && body_ != fitted_)
        return career::PartPrice(data_.tables, career::GarageCarAt(garage_, slot_).carId, kRacingPart);
    if (room_ == kBodies && body_ != fitted_) return 0; // paid for before
    return SameColour() || (Iconic() && !TakesIconic()) ? 0 : Iconic() ? kIconicRespray : kRespray;
}

bool BodyShop::Leave() {
    if (room_ == kDoors) return false;
    room_ = kDoors;
    Refresh();
    return true;
}

uint32_t BodyShop::StylingOnCar() const { return StylingBits(career::GarageCarAt(garage_, slot_).config); }
uint32_t BodyShop::Styling() const { return room_ == kStyling ? styling::With(StylingOnCar(), Part(), option_ ? Part().options[size_t(option_ - 1)].value : 0) : StylingOnCar(); }

void BodyShop::SetStylingKinds(uint32_t model, uint32_t kinds) {
    if (kinds_.contains(model) && kinds_[model] == kinds) return;
    kinds_[model] = kinds;
    if (model != career::GarageCarAt(garage_, slot_).modelId) return;
    const bool there = !parts_.empty();
    const auto kind = there ? Part().kind : styling::Kind::kCount;
    parts_ = styling::PartsOf(model, kinds);
    part_ = 0;
    for (size_t i = 0; i < parts_.size(); i++) if (parts_[i]->kind == kind) part_ = int(i);
    if (!there && !parts_.empty()) doors_.insert(doors_.end() - 1, kStyling), door_ += door_ + 2 == int(doors_.size());
}

BodyShop::Room BodyShop::FitPart() { // buys and fits the option under the cursor, or puts the stock one back
    auto& config = career::GarageCarAt(garage_, slot_).config;
    const styling::Part& part = Part();
    const uint32_t bits = StylingOnCar();
    if (option_ == styling::Fitted(bits, part)) {
        asked_ = bad_ = false, message_ = option_ ? "This is on your car." : "Your car has it like this.";
        return room_;
    }
    const int price = styling::Price(bits, part, option_);
    if (garage_.money < price) {
        Refuse("You need $" + Thousands(price - garage_.money) + " more.");
        return room_;
    }
    if (price && !asked_) {
        bad_ = false, asked_ = true, message_ = "Have it done for $" + Thousands(price) + "? Press again to confirm.";
        return room_;
    }
    garage_.money -= price;
    SetStylingBits(config, styling::Fit(bits, part, option_));
    asked_ = bad_ = false;
    message_ = option_ ? "Done." : part.back;
    return room_;
}

BodyShop::Room BodyShop::Accept() {
    if (room_ == kDoors) {
        const Room to = doors_[size_t(door_)];
        Quiet();
        if (to == kStyling) option_ = styling::Fitted(StylingOnCar(), Part());
        if (to != kPaint) room_ = to, Choose(fitted_);
        if (to == kColours) { // opens on the colour the car wears
            const auto& shelf = IconicColours();
            const uint32_t worn = IconicOnCar();
            iconic_ = worn != 0, onTabs_ = false, famous_ = 0;
            for (size_t i = 0; i < shelf.size(); i++) if (shelf[i].number == worn) famous_ = int(i);
        }
        return to;
    }
    if (room_ == kStyling) return FitPart();
    career::GarageCar& car = career::GarageCarAt(garage_, slot_);
    const Body& body = Shown();
    const bool swap = room_ == kBodies && body_ != fitted_;
    bad_ = false;
    if (Iconic() && !TakesIconic()) {
        Refuse("This body came in one paint only, and keeps it.");
        return room_;
    }
    if (body.colours.empty() || (!swap && SameColour())) {
        asked_ = false, message_ = room_ == kBodies ? "This body is on your car." : "This is the colour of your car.";
        return room_;
    }
    const int price = Price();
    if (swap && !career::PartOwned(car, kRacingPart)) {
        const int check = career::PartPurchaseCheck(garage_, slot_, kRacingPart, data_.tables);
        if (check != 1 && check != -1) {
            Refuse(check == -7 ? "Racing bodies need Weight Reduction, Stage 3 first. The Tuning Shop has it." : "This body does not fit the car.");
            return room_;
        }
    }
    if (garage_.money < price) {
        Refuse("You need $" + Thousands(price - garage_.money) + " more.");
        return room_;
    }
    if (!asked_) {
        asked_ = true, message_ = (swap ? price ? "Buy and fit for $" + Thousands(price) : "Fit this body" : "Respray for $" + Thousands(price)) + "? Press again to confirm.";
        return room_;
    }
    asked_ = false;
    const uint32_t index = uint32_t(Paint()), paint = special::With(body.colours[special::FactoryIndex(index)].id, special::IndexNumber(index));
    if (swap) {
        if (!career::PartOwned(car, kRacingPart)) {
            career::BuyPart(garage_, slot_, kRacingPart, data_.tables);
            wear::FreshPart(car.config, kRacingPart);
        }
        std::vector<uint8_t> scratch(0x400, 0);
        career::FitPartToCar(garage_, slot_, kRacingPart, paint, int16_t(body.stage), data_, career::BuildScratch{scratch.data()});
    } else {
        garage_.money -= price;
        car.paint = paint;
    }
    Refresh();
    message_ = swap ? "Fitted." : "Resprayed.";
    return room_;
}

void BodyShop::DrawDoors(Canvas& c) const {
    static const Picture spray = Decode(doors::kSprayPng, doors::kSprayBytes, 0), sprayWide = Decode(doors::kSprayWidePng, doors::kSprayWideBytes, 0), looks = Decode(doors::kStylingPng, doors::kStylingBytes, 0), race = Decode(doors::kRacePng, doors::kRaceBytes, 0);
    const auto &small = font::kSmall, &medium = font::kMedium;
    const auto& list = Shown().colours;
    const auto& car = career::GarageCarAt(garage_, slot_);
    auto cards = list; // the colour the car wears stands in the middle
    int worn = PaintOnCar();
    if (const uint32_t iconic = IconicOnCar()) worn = int(cards.size()), cards.push_back({0, special::Of(iconic).rgb | 0xFF000000u, "", iconic});
    for (size_t i = 0; i < doors_.size(); i++) {
        const Room to = doors_[i];
        const bool on = int(i) == door_;
        const bool alone = doors_.size() == 2 || (doors_.size() % 2 && i + 1 == doors_.size());
        const int across = doors_.size() == 2 ? 1 : 2;
        const int w = alone ? kWide : kDoorW, x = kLeft + int(i) % across * (kDoorW + kDoorGap), y = kDoorTop + int(i) / across * (kDoorH + kDoorGap);
        PutDoor(c, to == kPaint ? w == kWide ? sprayWide : spray : to == kColours ? PaintArt(cards, worn, w) : to == kStyling ? looks : kits_ ? KitArt(kitPicture_) : race, x, y, on);

        const int others = int(bodies_.size()) - 1;
        const char* title = to == kPaint ? "Wheel Paint" : to == kColours ? "Colour Change" : to == kStyling ? "Styling" : kits_ ? "Body Kits" : "Racing Bodies";
        const std::string what = to == kPaint ? "24 colours, gloss or matte"
                               : to == kColours ? list.size() < 2 ? std::string("This car has one colour") : TakesIconic() ? Format("%d factory, %d iconic", int(list.size()), int(IconicColours().size())) : Format("%d colours", int(list.size()))
                               : to == kStyling ? std::string("Parts for looks only")
                               : kits_ ? Format(others == 1 ? "%d kit" : "%d kits", others) : Format(others == 1 ? "%d body with its liveries" : "%d bodies with liveries", others);
        const int price = to == kPaint ? WheelShop::kPaintPrice : to == kColours && list.size() > 1 ? kRespray
                        : to == kBodies && !career::PartOwned(car, kRacingPart) ? career::PartPrice(data_.tables, car.carId, kRacingPart) : 0;
        const int foot = y + kDoorH - 14 - small.height;
        c.Text(medium, x + 18, foot - medium.height + 2, title, on ? kWhite : Raw(190));
        c.Text(small, x + 18, foot, what, on ? Raw(220) : Raw(150));
        if (price) c.Text(small, x + w - 18, foot, "$" + Thousands(price), on ? kCoin : Raw(150), 2);
        if (on) c.cursor[0] = x + w - 40, c.cursor[1] = y + kDoorH - 84;
    }
}

void BodyShop::DrawStyling(Canvas& c) const {
    const auto &small = font::kSmall, &medium = font::kMedium;
    const uint32_t bits = StylingOnCar();
    int y = kTop + 6;
    for (size_t i = 0; i < parts_.size(); i++) { // a place on the car, and what is there; under the cursor what could be there
        const styling::Part& part = *parts_[i];
        const bool here = int(i) == part_;
        const int fitted = styling::Fitted(bits, part), shown = here ? option_ : fitted;
        Row(c, kLeft, y, kWide, kBodyH - 6, here);
        c.Text(small, kLeft + 16, y + 6, part.name, here ? kText : kDim);
        if (fitted) c.Box(kLeft, y, 4, kBodyH - 6, kGood);
        const std::string look = shown ? part.options[size_t(shown - 1)].name : part.stock;
        c.Text(small, kLeft + kWide - 44, y + 6, here ? "< " + look + " >" : look, shown && shown == fitted ? kGood : here ? kText : kDim, 2);
        y += kBodyH;
    }
    y += 18;
    c.Text(medium, kLeft, y, option_ ? Part().options[size_t(option_ - 1)].name : (std::string(Part().name) + ": " + Part().stock).c_str(), kText), y += 44;
    if (option_) {
        y = Wrapped(c, small, kLeft, y, kWide, Part().options[size_t(option_ - 1)].text, kText, 28) + 8;
    }
    c.Text(small, kLeft, y, "Looks only: power, weight and grip stay the same.", kDim);
}

std::vector<uint32_t> BodyShop::Draw() const {
    Canvas c;
    const auto &small = font::kSmall, &medium = font::kMedium;
    const char* bodies = kits_ ? "Body Kits" : "Racing Bodies";
    Header(c, room_ == kDoors ? "Body Shop" : room_ == kColours ? "Colour Change" : room_ == kStyling ? "Styling" : bodies, car_, garage_.money);
    const auto& list = Shown().colours;
    const std::string colour = ColourName();

    if (room_ == kDoors) {
        DrawDoors(c);
        Footer(c, "{D}choose     {A}enter     {X}leave");
    } else if (room_ == kColours) {
        const auto& shelf = IconicColours();
        const int tab = (kWide - kGap) / 2;
        for (int i = 0; i < 2; i++) {
            const int x = kLeft + i * (tab + kGap);
            const bool open = iconic_ == (i == 1);
            Row(c, x, kTop, tab, 38, open && onTabs_, false);
            c.Text(small, x + 16, kTop + 6, i ? "Iconic colours" : "Factory colours", open ? kText : kDim);
            c.Text(small, x + tab - 16, kTop + 6, "$" + Thousands(i ? kIconicRespray : kRespray), open ? kMain : kMainDark, 2);
            if (open) c.Box(x, kTop + 38, tab, 3, kMain);
            if (open && onTabs_) c.cursor[0] = x + tab / 2, c.cursor[1] = kTop + 19;
        }
        const int tabs[2] = {c.cursor[0], c.cursor[1]}, top = kTop + 52;
        if (!iconic_) Swatches(c, list, top, onTabs_ ? -1 : paint_, IconicOnCar() ? -1 : PaintOnCar());
        else if (TakesIconic()) Swatches(c, shelf, top, onTabs_ ? -1 : famous_, int(std::find_if(shelf.begin(), shelf.end(), [&](const Colour& o) { return o.number == IconicOnCar(); }) - shelf.begin()));
        else Wrapped(c, small, kLeft, top + 12, kWide, "This body came in one paint only, and keeps it.", kDim, 28);
        if (onTabs_) c.cursor[0] = tabs[0], c.cursor[1] = tabs[1];
        Footer(c, onTabs_ ? "{S}factory or iconic     {U}colours     {X}back" : "{D}colour     {LB}{RB}factory or iconic     {A}respray     {X}back");
    } else if (room_ == kStyling) {
        DrawStyling(c);
        Footer(c, "{U}part     {S}look     {A}fit     {X}back");
    } else {
        c.Text(small, kLeft, kTop + 6, "Body", kDim);
        for (size_t i = 0; i < bodies_.size(); i++) {
            const int y = kTop + 44 + int(i) * kBodyH;
            Row(c, kLeft, y, kWide, kBodyH - 6, int(i) == body_);
            c.Text(small, kLeft + 16, y + 6, Fit(small, bodies_[i].name, kWide - 160), kText);
            if (int(i) == fitted_) c.Box(kLeft, y, 4, kBodyH - 6, kGood), c.Text(small, kLeft + kWide - 44, y + 6, "on the car", kGood, 2);
        }
        const int y = kTop + 44 + int(bodies_.size()) * kBodyH + 14, arrow[2] = {c.cursor[0], c.cursor[1]};
        c.Text(small, kLeft, y, body_ && !kits_ ? "Livery" : "Colour", kDim);
        Swatches(c, list, y + 34, paint_, body_ == fitted_ ? PaintOnCar() : -1);
        c.cursor[0] = arrow[0], c.cursor[1] = arrow[1];
        Footer(c, "{U}body     {S}colour     {A}fit     {X}back");
    }

    const int x = Showroom::kCarX, w = Showroom::kCarW;
    ShowroomStand(c);
    int y = Showroom::kCarY + Showroom::kCarH + 12;
    const std::string title = room_ == kBodies ? Shown().name : room_ == kColours ? colour : room_ == kStyling && option_ ? std::string(Part().options[size_t(option_ - 1)].name) : car_;
    const auto& f = Canvas::Width(medium, title) <= w ? medium : small;
    c.Text(f, x, y, Fit(f, title, w), kText);
    y += 48;
    if (room_ != kColours) c.Text(small, x, y, Shown().stage && !kits_ ? "Livery" : "Colour", kDim), c.Text(small, x, y + 24, Fit(small, colour, w), kText);
    else if (!iconic_) c.Text(small, x, y, Format("Colour %d of %d", paint_ + 1, int(list.size())), kDim);
    else if (TakesIconic()) Wrapped(c, small, x, y, w, special::Of(IconicColours()[size_t(famous_)].number).text, kDim, 26);
    if (room_ != kDoors) {
        const int price = Price();
        const bool swap = room_ == kBodies && body_ != fitted_;
        const bool on = room_ == kStyling && option_ == styling::Fitted(StylingOnCar(), Part());
        if (room_ == kStyling) Buy(c, x, x + w, 606, price ? Thousands(price) : on ? "On the car" : option_ ? "Yours" : "Free", price <= garage_.money ? kText : kBad, price ? "BUY" : on ? "OK" : "FIT");
        else Buy(c, x, x + w, 606, price ? Thousands(price) : swap ? "Free" : "On the car", price <= garage_.money ? kText : kBad, swap ? price ? "BUY" : "FIT" : "OK");
    }
    if (!message_.empty()) c.Text(small, kLeft, kBottom + 6, message_, bad_ ? kBad : asked_ ? kMain : kGood);
    return std::move(c.px);
}

menu::MenuCarProjection BodyShopView(double aspect, int yaw) {
    menu::MenuCarProjection p = ShowroomView(aspect, yaw);
    for (size_t i = 0; i < 3; i++) p.eye[i] = p.eye[i] / 100 * 126, p.negEye[i] = -p.eye[i];
    return p;
}

menu::MenuCarProjection BodyShopNoseView(double aspect, int yaw) {
    menu::MenuCarProjection p = BodyShopView(aspect, yaw);
    p.H = p.H * 19 / 10, p.ofy -= 22 * 65536;
    return p;
}

} // namespace gt2game

#include "wheel_page.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>

#include "game/career/tuning.h"
#include "game/sim/car_setup.h"
#include "gt2formats/gtmode_tables.h"
#include "gt2formats/special_paint.h"
#include "gt2formats/tyre_width.h"
#include "page_canvas.h"
#include "rim_styles.h"
#include "showroom_page.h"

namespace gt2game {
using namespace gt2;
using namespace page;

namespace {
constexpr int kLeft = WheelShop::kStageX, kLeftW = WheelShop::kStageW, kGridX = 716, kGridW = 524, kGridTop = 160, kCellW = 131, kCellH = 151, kTile = 126, kTileH = 146;
constexpr int kStageBottom = WheelShop::kStageY + WheelShop::kStageH, kMessageY = kGridTop + kCellH * WheelShop::kGridRows + 8;
constexpr const char* kBrowseNames[] = {"Maker", "Style", "Finish"};

// A showroom floor in the car's cell: dark wall, light from above, the car itself comes from the 3D view.
void Stage(Canvas& c) {
    const int w = WheelShop::kStageW, h = WheelShop::kStageH;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            const double u = (x - w / 2.0) / (w / 2.0), v = double(y) / h, horizon = .5;
            double light = v < horizon ? 14 + 30 * v / horizon * (1 - .65 * u * u) : 48 - 40 * (v - horizon);
            if (v >= horizon) light += 40 * std::exp(-(u * u * 2.4 + (v - .76) * (v - .76) * 22));
            c.px[size_t(WheelShop::kStageY + y) * Canvas::W + size_t(WheelShop::kStageX + x)] = Raw(int(light));
        }
}

// The lit board behind a rim, so that the black ones show as well.
void Tile(Canvas& c, int x, int y, bool on) {
    c.Round(x, y, kTile, kTileH, 10, on ? kCell : Grey(50));
    for (int j = 4; j < kTileH - 30; j++)
        for (int i = 4; i < kTile - 4; i++) {
            const double u = (i - kTile / 2.0) / 62, v = (j - 62) / 62.0;
            c.Blend(x + i, y + j, Raw(on ? 255 : 198), .5 * std::exp(-(u * u + v * v) * 1.5));
        }
    c.Round(x, y, kTile, kTileH, 10, on ? kText : Grey(66), on ? 3 : 1.5);
}

void Picture(Canvas& c, int x, int y, const std::vector<uint32_t>& px) { // on a tile
    constexpr int kSize = WheelShop::kPicture;
    for (int j = 0; j < kSize; j++)
        for (int i = 0; i < kSize; i++) {
            const uint32_t p = px[size_t(j * kSize + i)];
            c.Blend(x + (kTile - kSize) / 2 + i, y + 5 + j, p | 0xFF000000u, (p >> 24) / 255.0);
        }
}

// A painted sample for the car's own wheels, which have no picture of their own.
void Ball(Canvas& c, int x, int y, uint32_t rgb, bool matte) {
    constexpr double kRadius = 44;
    for (int j = -46; j <= 46; j++)
        for (int i = -46; i <= 46; i++) {
            const double u = i / kRadius, v = j / kRadius, r = std::hypot(u, v);
            if (r > 1.03) continue;
            const double z = std::sqrt(std::max(0.0, 1 - r * r)), light = std::clamp(-.45 * u - .55 * v + .7 * z, 0.0, 1.0);
            const uint32_t body = Mix(Raw(0), rgb | 0xFF000000u, matte ? .4 + .55 * light : .3 + .75 * light);
            const double spot = matte ? 0 : .75 * std::exp(-(std::pow(u + .33, 2) + std::pow(v + .4, 2)) * 26);
            c.Blend(x + i, y + j, Mix(body, Raw(255), spot), std::clamp((1.02 - r) * 40, 0.0, 1.0));
        }
}
} // namespace

WheelShop::WheelShop(career::GarageBlock& garage, int slot, const career::CareerData& data, std::vector<rims::Entry> list, Pictures pictures, std::string car)
    : garage_(garage), slot_(slot), data_(data), pictures_(std::move(pictures)), car_(std::move(car)) {
    const career::GarageCar& owned = career::GarageCarAt(garage_, slot_);
    CarConfig config = owned.config;
    sim::CarParams record{};
    career::BuildMenuRecord(data_.tables, config, record);
    for (int axle = 0; axle < 2; axle++) {
        int16_t total = 0, width = 0, height = 0;
        sim::WheelRadius(record, axle, total, width, height);
        radius_[axle] = total, widthMm_[axle] = tyres::SizeOf(record, config, axle).mm;
    }
    stockInches_ = record.tyreWidthCode[0]; // the rim's diameter, whatever the field is called
    // From one inch below the car's own to the lowest profile that still looks like a tyre; a car on odd wheels keeps its size.
    smallest_ = std::clamp(stockInches_ - 1, rims::kFirstInch, rims::kLastInch);
    largest_ = smallest_;
    for (int i = smallest_; i <= rims::kLastInch; i++)
        if (rims::Ratio(i, radius_[0]) <= rims::kLargest) largest_ = i;
    stockWord_ = owned.config.word00;
    if (const auto stock = CatalogueCarConfig(data_.tables, owned.carId)) stockRow_ = stock->word38, stockWord_ = stock->word00;
    inches_ = std::clamp(stockInches_, smallest_, largest_);

    // GT4's 3D rims stand before GT2's pictures in the list, whose numbers the save keeps.
    const auto end = std::find_if(list.begin(), list.end(), [](const rims::Entry& e) { return !e.model; });
    const uint32_t word = owned.config.word00;
    int open = kStock;
    if (rims::Ours(word) && rims::Number(word) < size_t(end - list.begin())) {
        open = int(rims::Number(word));
        inches_ = std::clamp(rims::Inches(word), smallest_, largest_);
    } else if (rims::Unpainted(word) && word != stockWord_) { // bought from GT2's shelves, once
        open = kKept, keptWord_ = word;
        if (rims::Ours(word) && rims::Number(word) < list.size()) keptName_ = list[rims::Number(word)].maker + Format(", %d in", rims::Inches(word));
    }
    tones_.push_back({0, "Original", 0});
    if (const auto* info = data_.cars.Find(owned.carId))
        for (size_t i = 0; i < info->paintIds.size() && i < info->chipColors.size(); i++)
            if (info->paintIds[i] == uint8_t(owned.paint)) {
                const uint16_t chip = info->chipColors[i];
                uint32_t rgb = 0;
                for (int k = 0; k < 3; k++) rgb |= uint32_t((chip >> k * 5 & 31) * 255 / 31) << k * 8;
                if (const uint32_t iconic = special::NumberOf(owned.paint)) rgb = special::kSpecials[iconic - 1].rgb;
                const uint32_t number = rims::PaintNear(rgb);
                tones_.push_back({number, "Car colour", rims::PaintColourOf(rims::PaintCode(number, false))});
                break;
            }
    for (size_t i = 0; i < rims::kPaints.size(); i++) tones_.push_back({uint32_t(i + 1), rims::kPaints[i].name, rims::kPaints[i].rgb});
    if (const uint32_t now = rims::PaintNumber(rims::PaintOf(word)); std::none_of(tones_.begin(), tones_.end(), [&](const Tone& t) { return t.number == now; }))
        tones_.insert(tones_.begin() + 1, {now, "Present", rims::PaintColourOf(rims::PaintCode(now, false))}); // the car had another colour then
    list.erase(end, list.end());
    list_ = std::move(list);
    Sort(open);
}

std::string WheelShop::GroupOf(int number) const {
    if (number < 0) return "";
    return browse_ == kMaker ? list_[size_t(number)].maker : browse_ == kStyle ? rim_styles::Name(rim_styles::kStyles, rim_styles::kStyleOf, size_t(number)) : rim_styles::Name(rim_styles::kFinishes, rim_styles::kFinishOf, size_t(number));
}

void WheelShop::Sort(int keep) {
    groups_.assign(1, {"All wheels", int(list_.size())});
    if (browse_ == kStyle) for (const auto& k : rim_styles::kStyles) groups_.push_back({k.name, 0});
    if (browse_ == kFinish) for (const auto& k : rim_styles::kFinishes) groups_.push_back({k.name, 0});
    group_ = 0;
    for (int i = 0; i < int(list_.size()); i++) {
        const std::string name = GroupOf(i);
        auto it = std::find_if(groups_.begin() + 1, groups_.end(), [&](const Group& g) { return g.name == name; });
        if (it == groups_.end() && !name.empty()) it = groups_.insert(it, {name, 0});
        if (it == groups_.end()) continue;
        it->wheels++;
        if (i == keep) group_ = int(it - groups_.begin());
    }
    Build(keep);
}

void WheelShop::Build(int keep) {
    shown_.assign(1, kStock);
    if (keptWord_) shown_.push_back(kKept);
    for (int i = 0; i < int(list_.size()); i++)
        if (group_ == 0 || GroupOf(i) == CurrentGroup().name) shown_.push_back(i);
    const auto it = std::find(shown_.begin(), shown_.end(), keep);
    painting_ = false;
    at_ = it == shown_.end() ? int(shown_.size() > size_t(keptWord_ ? 2 : 1)) * (keptWord_ ? 2 : 1) : int(it - shown_.begin());
    Wear();
    Quiet();
}

bool WheelShop::Worn(int number) const {
    const uint32_t word = career::GarageCarAt(garage_, slot_).config.word00;
    if (number == kKept) return keptWord_ != 0;
    if (number == kStock) return !rims::Unpainted(word) || word == stockWord_;
    return rims::Ours(word) && int(rims::Number(word)) == number;
}

void WheelShop::Wear() {
    const uint32_t paint = Worn(Selected()) ? rims::PaintOf(career::GarageCarAt(garage_, slot_).config.word00) : 0;
    tone_ = 0, matte_ = (paint & rims::kMatte) != 0;
    for (int i = 0; i < int(tones_.size()); i++)
        if (tones_[size_t(i)].number == rims::PaintNumber(paint)) { tone_ = i; break; }
}

bool WheelShop::OpenPaint() {
    Quiet();
    if (Selected() == kKept) return bad_ = true, message_ = "These wheels take no paint.", false;
    return painting_ = true;
}

void WheelShop::Polish() {
    matte_ = !matte_;
    Quiet();
}

std::string WheelShop::ToneName() const { return tone_ ? CurrentTone().name + (matte_ ? ", matte" : ", gloss") : CurrentTone().name; }

bool WheelShop::Move(int dx, int dy) {
    int& at = painting_ ? tone_ : at_;
    const int count = int(painting_ ? tones_.size() : shown_.size()), to = at + dx + dy * kColumns;
    int next = std::clamp(to, 0, count - 1);
    if (dy > 0 && to >= count && at / kColumns == (count - 1) / kColumns) next = at; // already on the last row
    if (dy < 0 && to < 0) next = at;
    if (next == at) return false;
    at = next;
    if (!painting_) Wear();
    Quiet();
    return true;
}

bool WheelShop::MoveGroup(int by) {
    const int n = int(groups_.size());
    group_ = ((group_ + by) % n + n) % n;
    Build(kStock - 100); // the first wheel of the group
    return true;
}

void WheelShop::NextBrowse() {
    browse_ = Browse((browse_ + 1) % kBrowses);
    Sort(Selected());
}

bool WheelShop::Resize(int by) {
    const int next = std::clamp(inches_ + by, smallest_, largest_);
    if (Selected() < 0 || next == inches_) return false;
    inches_ = next;
    Quiet();
    return true;
}

bool WheelShop::SameWheels() const {
    const uint32_t word = career::GarageCarAt(garage_, slot_).config.word00;
    return Selected() == kStock ? Worn(kStock) : rims::Unpainted(word) == rims::Unpainted(Word());
}

int WheelShop::Price() const {
    if (Selected() == kKept) return 0;
    const bool same = SameWheels();
    const int wheels = same || Selected() < 0 ? 0 : 2000 + 500 * std::max(0, inches_ - 17);
    const bool paint = tone_ && (!same || rims::PaintOf(career::GarageCarAt(garage_, slot_).config.word00) != Paint());
    return wheels + (paint ? kPaintPrice : 0);
}

int WheelShop::Row() const {
    return Selected() < 0 ? stockRow_ : career::SearchRowById(data_.tables, kCarProfileTable, rims::Word(size_t(Selected()), inches_));
}

uint32_t WheelShop::Word() const {
    if (Selected() == kKept) return keptWord_;
    const int row = Row();
    if (row < 0) return 0;
    auto sheet = std::make_unique<career::TuneSheet>();
    career::LoadCarSheet(*sheet, career::GarageCarAt(garage_, slot_), data_.tables);
    career::SetWheelRow(*sheet, row, data_.tables);
    return rims::WithPaint(sheet->config.word00, Paint());
}

bool WheelShop::Fitted() const { return career::GarageCarAt(garage_, slot_).config.word00 == Word(); }

std::string WheelShop::Tyre(int axle, int inches) const {
    const double profile = (radius_[axle] / 4096 * 1000 - inches * 12.7) / std::max(1, widthMm_[axle]) * 100;
    return Format("%d/%d R%d", widthMm_[axle], std::max(5, int(profile / 5 + .5) * 5), inches);
}

void WheelShop::Accept() {
    bad_ = false;
    if (Fitted()) {
        asked_ = false, message_ = "These wheels are on your car.";
        return;
    }
    const int price = Price();
    if (garage_.money < price) {
        asked_ = false, bad_ = true, message_ = "You need $" + Thousands(price - garage_.money) + " more.";
        return;
    }
    if (!asked_) {
        const std::string cost = " for $" + Thousands(price) + "? Press again to confirm.";
        asked_ = true;
        if (SameWheels()) message_ = tone_ ? "Paint them" + cost : "Strip the paint? Press again to confirm.";
        else if (Selected() == kStock) message_ = tone_ ? "Own wheels, painted," + cost : "Back to the car's own wheels? Press again to confirm.";
        else message_ = (tone_ ? "Buy, paint and fit" : "Buy and fit") + cost;
        return;
    }
    asked_ = false;
    const bool painted = SameWheels();
    const int row = Row();
    if (row < 0) { // a pack whose table lacks the wheel
        bad_ = true, message_ = "These wheels could not be fitted.";
        return;
    }
    auto sheet = std::make_unique<career::TuneSheet>();
    std::vector<uint8_t> scratch(0x400, 0);
    auto& car = career::GarageCarAt(garage_, slot_);
    career::LoadCarSheet(*sheet, car, data_.tables);
    career::SetWheelRow(*sheet, row, data_.tables);
    sheet->config.word00 = rims::WithPaint(sheet->config.word00, Paint());
    career::StoreCarSheet(car, *sheet, data_.tables, career::BuildScratch{scratch.data()});
    garage_.money -= price;
    if (keptWord_) { // off the car they are gone
        const bool painting = painting_;
        keptWord_ = 0, Build(Selected()), painting_ = painting;
    }
    message_ = !painted ? "Fitted." : tone_ ? "Painted." : "The paint is off.";
}

void WheelShop::Shelf(Canvas& c, int first) const {
    const auto &small = font::kSmall, &medium = font::kMedium;
    for (int i = 0; i < kBrowses; i++) {
        const int w = kGridW / kBrowses, x = kGridX + i * w;
        const bool on = i == browse_;
        c.Text(small, x + w / 2, 76, kBrowseNames[i], on ? kText : kDim, 1);
        c.Box(x, 108, w - 4, on ? 4 : 2, on ? kMain : kMainDark);
    }
    const std::string title = CurrentGroup().name, count = Format("%d", CurrentGroup().wheels);
    c.Text(medium, kGridX + 4, 115, "<", kMain), c.Text(medium, kGridX + kGridW - 4, 115, ">", kMain, 2);
    const int titleW = Canvas::Width(medium, title), all = titleW + 14 + Canvas::Width(small, count), titleX = kGridX + (kGridW - all) / 2;
    c.Text(medium, titleX, 115, title, kText), c.Text(small, titleX + titleW + 14, 115 + medium.height - small.height - 4, count, kDim);

    for (int i = first * kColumns; i < int(shown_.size()) && i < (first + kGridRows) * kColumns; i++) {
        const int number = shown_[size_t(i)], x = kGridX + i % kColumns * kCellW, y = kGridTop + (i / kColumns - first) * kCellH, middle = x + kTile / 2;
        const bool on = i == at_;
        Tile(c, x, y, on);
        const bool fitted = Worn(number);
        if (number < 0) {
            c.Text(medium, middle, y + 34, number == kStock ? "Stock" : "Yours", on ? kText : Grey(190), 1);
            if (number == kStock) c.Text(small, middle, y + 74, Format("%d in", stockInches_), kDim, 1);
        } else {
            if (const auto* px = pictures_ ? pictures_(number, 0) : nullptr) Picture(c, x, y, *px);
            const auto& e = list_[size_t(number)];
            if (!fitted) {
                std::string label = browse_ == kMaker && group_ ? e.name.substr(std::min(e.name.size(), e.maker.size() + 1)) : e.name;
                for (size_t cut = e.maker.size(); cut > 3 && Canvas::Width(small, label) > kTile - 10; cut--) // a long maker: Bridgest. 01
                    label = e.maker.substr(0, cut - 1) + "." + e.name.substr(std::min(e.name.size(), e.maker.size()));
                c.Text(small, middle, y + kTileH - 30, label, on ? kText : Grey(190), 1);
            }
        }
        if (fitted) c.Box(x + 8, y + kTileH - 30, kTile - 16, 24, Rgb(214, 242, 224)), c.Text(small, middle, y + kTileH - 31, "On the car", kGood, 1);
        if (on) c.cursor[0] = x + kTile - 26, c.cursor[1] = y + kTileH - 48;
    }
}

void WheelShop::Colours(Canvas& c, int first) const {
    const auto &small = font::kSmall, &medium = font::kMedium;
    for (int i = 0; i < 2; i++) {
        const int w = kGridW / 2, x = kGridX + i * w;
        const bool on = i == int(matte_);
        c.Text(small, x + w / 2, 76, i ? "Matte" : "Gloss", on ? kText : kDim, 1);
        c.Box(x, 108, w - 4, on ? 4 : 2, on ? kMain : kMainDark);
    }
    c.Text(medium, kGridX + kGridW / 2, 115, "Paint", kText, 1);
    const uint32_t onCar = SameWheels() ? rims::PaintOf(career::GarageCarAt(garage_, slot_).config.word00) : ~0u;
    for (int i = first * kColumns; i < int(tones_.size()) && i < (first + kGridRows) * kColumns; i++) {
        const Tone& tone = tones_[size_t(i)];
        const int x = kGridX + i % kColumns * kCellW, y = kGridTop + (i / kColumns - first) * kCellH, middle = x + kTile / 2;
        const bool on = i == tone_;
        Tile(c, x, y, on);
        const uint32_t paint = rims::PaintCode(tone.number, matte_);
        if (Selected() >= 0) {
            if (const auto* px = pictures_ ? pictures_(Selected(), paint) : nullptr) Picture(c, x, y, *px);
        } else if (i == 0) c.Text(medium, middle, y + 40, "Stock", on ? kText : Grey(190), 1);
        else Ball(c, middle, y + 60, tone.rgb, matte_);
        if (paint == onCar) c.Box(x + 8, y + kTileH - 30, kTile - 16, 24, Rgb(214, 242, 224)), c.Text(small, middle, y + kTileH - 31, "On the car", kGood, 1);
        else c.Text(small, middle, y + kTileH - 30, tone.name, on ? kText : Grey(190), 1);
        if (on) c.cursor[0] = x + kTile - 26, c.cursor[1] = y + kTileH - 48;
    }
}

std::vector<uint32_t> WheelShop::Draw(bool close) const {
    Canvas c;
    const auto &small = font::kSmall, &medium = font::kMedium;
    Header(c, painting_ ? "Wheel Paint" : "Wheel Shop", car_, garage_.money);
    const int chosen = Selected();

    // ---- the shelves, or the colours for the chosen wheel
    const int rows = (int(painting_ ? tones_.size() : shown_.size()) + kColumns - 1) / kColumns, first = std::clamp((painting_ ? tone_ : at_) / kColumns - 1, 0, std::max(0, rows - kGridRows));
    if (painting_) Colours(c, first);
    else Shelf(c, first);
    if (rows > kGridRows) {
        const int height = kCellH * kGridRows - 5, bar = std::max(24, height * kGridRows / rows), x = kGridX + kColumns * kCellW + 2;
        c.Box(x, kGridTop, 4, height, kMainDark), c.Box(x, kGridTop + (height - bar) * first / (rows - kGridRows), 4, bar, kMain);
    }

    // ---- the car on its stand, the wheel, its sizes
    Stage(c);
    c.Frame(kStageX, kStageY, kStageW, kStageH, kMainDark, 2);
    int y = kStageBottom + 8;
    const auto cost = [&] { return Price() ? Thousands(Price()) : std::string("Free"); };
    const std::string name = chosen == kStock ? "Stock wheels" : chosen == kKept ? "Your present wheels" : list_[size_t(chosen)].name;
    const std::string kind = chosen == kStock ? "As the car left the factory" : chosen == kKept ? keptName_ + (keptName_.empty() ? "" : "   ") + "No longer sold"
                                              : std::string(rim_styles::Name(rim_styles::kStyles, rim_styles::kStyleOf, size_t(chosen))) + ",  " + rim_styles::Name(rim_styles::kFinishes, rim_styles::kFinishOf, size_t(chosen));
    c.Text(medium, kLeft, y, name, kText), c.Text(small, kLeft + kLeftW, y + medium.height - small.height - 2, painting_ || tone_ ? ToneName() : kind, painting_ || tone_ ? kText : kDim, 2);
    y += 50;
    const int now = chosen == kStock ? stockInches_ : chosen == kKept ? rims::Ours(keptWord_) ? rims::Inches(keptWord_) : stockInches_ : inches_;
    if (chosen >= 0 && !painting_) {
        const int sizes = largest_ - smallest_ + 1, pitch = std::min(92, (kLeftW + 6) / sizes);
        for (int i = 0; i < sizes; i++) {
            const int inch = smallest_ + i, x = kLeft + i * pitch;
            const bool on = inch == inches_;
            c.Round(x, y, pitch - 6, 36, 8, on ? kMain : Grey(50)), c.Round(x, y, pitch - 6, 36, 8, on ? kMain : inch == stockInches_ ? Grey(150) : Grey(66), 2);
            if (on) c.Letters(small, x + (pitch - 6 - Canvas::Width(small, Format("%d in", inch))) / 2, y + 3, gt2::lang::Tr(Format("%d in", inch)), kWhite);
            else c.Text(small, x + (pitch - 6) / 2, y + 3, pitch < 66 ? Format("%d", inch) : Format("%d in", inch), Grey(190), 1);
        }
    } else c.Text(small, kLeft, y + 4, Format("%d inch", now), kText);
    y += 48;
    c.Text(small, kLeft, y, "Front tyre", kDim), c.Text(small, kLeft + 150, y, "Rear tyre", kDim);
    c.Text(small, kLeft, y + 26, Tyre(0, now), kText), c.Text(small, kLeft + 150, y + 26, Tyre(1, now), kText);
    c.Text(small, kLeft, y + 60, now == stockInches_ ? std::string("Factory size. Changes the looks only.") : Format("Factory: %d in. Changes the looks only.", stockInches_), kDim);
    const bool fitted = Fitted();
    Buy(c, kLeft + 384, kLeft + kLeftW, y + 34, fitted ? "On the car" : cost(), fitted ? kGood : Price() <= garage_.money ? kText : kBad, fitted ? "OK" : !Price() ? "FIT" : "BUY");

    if (!message_.empty()) c.Text(small, kGridX, kMessageY, message_, bad_ ? kBad : asked_ ? kMain : kGood);
    const std::string view = std::string("{View}") + (close ? "whole car" : "close-up");
    if (painting_) Footer(c, "{D}colour     {Y}gloss / matte     " + view + "     {A}buy     {X}leave");
    else Footer(c, "{D}wheel    {LB}{RB} group    {Y}sort by    {LT}{RT} size    " + view + "    {A}buy    {X}leave");
    return std::move(c.px);
}

menu::MenuCarProjection WheelShopView(double aspect, int yaw, double close, std::array<float, 2> axle) {
    const Showroom::Cell stage{WheelShop::kStageX, WheelShop::kStageY, WheelShop::kStageW, WheelShop::kStageH};
    menu::MenuCarProjection p = ShowroomView(aspect, yaw, stage);
    const double t = close * close * (3 - 2 * close), far = 1.12 + (.36 - 1.12) * t; // of the showroom's distance
    // The showroom looks at a point above the car's middle; close, at the hub of the wheel on the camera's side.
    constexpr double kLookHeight = .645, kHalfTrack = .74;
    const double side = ShowroomView(aspect, kWheelYaw, stage).eye[0] < 0 ? -1 : 1;
    const double to[3] = {side * kHalfTrack * t, (axle[1] - kLookHeight * far) * t, axle[0] * t};
    for (size_t i = 0; i < 3; i++) p.eye[i] = int32_t(p.eye[i] * far + to[i] * 65536), p.negEye[i] = -p.eye[i];
    return p;
}

} // namespace gt2game

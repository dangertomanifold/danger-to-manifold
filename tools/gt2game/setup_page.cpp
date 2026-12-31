#include "setup_page.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iterator>

#include "page_canvas.h"

namespace gt2game {
using namespace page;
using namespace gt2;
using namespace gt2::career;
namespace {
constexpr int kListX = 30, kListW = 490, kRowsY = 128, kRowH = 36, kInfoY = 492, kInfoH = 160, kFiguresY = 420, kFiguresH = 64;
constexpr int kFrontYaw = 2048, kSideYaw = 1024, kRearYaw = 0; // the camera in front of the car, at its side, behind it
constexpr double kToeScale = 20; // the drawing's toe: the real one is a fifth of a degree at most

struct Setting {
    int kind, tab;
    const char* name;
    int tune, stage; // the part it takes
    const char* needs; // when no single part does
    const char* text;  // what it does, in lines
};
constexpr const char* kTabs[] = {"SUSPENSION", "BRAKES & AERO", "GEARBOX", "DIFFERENTIAL & AIDS"};
constexpr Setting kSettings[] = {
    {kSettingRideHeight, 0, "Ride height", kTuneSuspension, 2, "", "The ground clearance.\nLower: less body roll and a sharper car, but it bottoms out on kerbs.\nA lower nose adds front grip, a lower tail adds rear grip."},
    {kSettingCamber, 0, "Camber", kTuneSuspension, 1, "", "How far the tops of the wheels lean in.\nMore: the outer tyre stands flat in a corner.\nToo much: less grip under braking and acceleration."},
    {kSettingToe, 0, "Toe", kTuneSuspension, 3, "", "Where the wheels point. Plus: noses in (toe-in), minus: out.\nToe-out in front turns in sooner, toe-in at the rear is calmer.\nThe drawing, seen from above, shows it 20 times larger."},
    {kSettingSprings, 0, "Springs", kTuneSuspension, 3, "", "Stiffer: the car answers faster and rolls less.\nSofter: more grip on bumps and in the wet.\nThe stiffer axle loses grip first."},
    {kSettingDamperBump, 0, "Dampers, bump", kTuneSuspension, 1, "", "How hard the dampers resist when a wheel moves up.\nToo stiff: the car hops over bumps."},
    {kSettingDamperRebound, 0, "Dampers, rebound", kTuneSuspension, 3, "", "How hard the dampers resist when a wheel moves back down.\nToo stiff: the car sinks onto its stops over a run of bumps."},
    {kSettingAntiRoll, 0, "Stabilizers", kTuneSuspension, 3, "", "The bars that hold the body level in corners.\nStiffer in front: more understeer. Stiffer at the rear: more oversteer."},
    {kSettingBrakeBalance, 1, "Brake balance", kTuneBrakeController, 1, "", "How strong the brakes of each axle are.\nMore front: stable, but it pushes wide. More rear: it turns in, and may spin."},
    {kSettingDownforce, 1, "Downforce", kTuneRacingModify, 1, "", "The wings press the car onto the road.\nMore: faster corners, a lower top speed."},
    {kSettingGearAuto, 2, "Top speed", kTuneGearbox, 3, "", "Sets every ratio at once for this top speed.\nLower: shorter gears and harder acceleration."},
    {kSettingGears, 2, "Gear", kTuneGearbox, 3, "", "A higher number is a shorter gear: more pull, less speed.\nThe final drive changes all of them together."},
    {kSettingLsdInitial, 3, "LSD initial", kTuneLsd, 1, "an adjustable differential", "How firmly the differential ties the wheels together at rest."},
    {kSettingLsdAccel, 3, "LSD acceleration", kTuneLsd, 1, "an adjustable differential", "The lock under power.\nMore: better traction out of corners, and more push or slide."},
    {kSettingLsdDecel, 3, "LSD deceleration", kTuneLsd, 1, "an adjustable differential", "The lock off the throttle.\nMore: a steadier car under braking, slower to turn in."},
    {kSettingLsdRearInitial, 3, "Yaw control", kTuneLsd, 5, "", "How much the rear differential helps the car turn."},
    {kSettingAsm, 3, "Stability control", kTuneAsm, 1, "", "Brakes single wheels to stop a slide.\nMore: safer and slower."},
    {kSettingTcs, 3, "Traction control", kTuneTcs, 1, "", "Cuts the power when the driven wheels spin.\nMore: safer and slower."}};

const Setting& Of(int kind) { return *std::find_if(std::begin(kSettings), std::end(kSettings), [&](const Setting& s) { return s.kind == kind; }); }

std::string ValueText(int setting, int v) {
    switch (setting) {
    case kSettingRideHeight: return Format("%d mm", v);
    case kSettingCamber: return Format("%d.%d\xC2\xB0", v / 10, v % 10);
    case kSettingToe: return Format("%s%d.%02d\xC2\xB0", v < 0 ? "-" : v > 0 ? "+" : "", std::abs(v) * 5 / 100, std::abs(v) * 5 % 100); // as PARTS SETTING writes it
    case kSettingSprings: return Format("%d.%d kg/mm", v / 10, v % 10);
    case kSettingDownforce: return Format("%d.%02d", v / 100, v % 100);
    case kSettingGears: return Format("%d.%03d", v / 1000, v % 1000);
    case kSettingGearAuto: return Format("%d km/h", v * 10);
    default: return Format("%d", v);
    }
}

std::string SideName(int setting, int entry, int count, int field) {
    if (setting == kSettingGears) {
        static constexpr const char* kNames[] = {"1st", "2nd", "3rd", "4th", "5th", "6th", "7th"};
        return entry == count - 1 ? "Final" : kNames[std::min(entry, 6)];
    }
    if (setting >= kSettingLsdInitial && setting <= kSettingLsdDecel) return field & 1 ? "Rear" : "Front";
    return count == 2 ? entry ? "Rear" : "Front" : "";
}

// A studio for the car: a wall with a line every so often, so that a change of height is seen, and a floor with a light on it.
void Studio(Canvas& c, int x, int y, int w, int h) {
    const int floor = h * 66 / 100;
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
            const double u = (i - w / 2.0) / (w / 2.0);
            double v;
            if (j < floor) v = 26 + 84 * std::exp(-u * u * 1.6) * std::pow(double(j) / floor, 1.4) + (j % 24 == 0 ? 10 : 0);
            else {
                const double d = (j - floor - (h - floor) * .42) / ((h - floor) * .75);
                v = 44 + 92 * std::exp(-(u * u * 2.2 + d * d * 2));
            }
            c.Blend(x + i, y + j, Rgb(int(v), int(v), int(v * 1.06)), 1);
        }
    c.Box(x, y + floor, w, 1, Grey(34));
    c.Frame(x, y, w, h, kBrown, 2);
}

// A tyre as a rounded bar, `angle` radians off upright (top to the right).
void Tyre(Canvas& c, double cx, double cy, double length, double width, double angle, uint32_t colour) {
    const double dx = std::sin(angle) * (length - width) / 2, dy = -std::cos(angle) * (length - width) / 2;
    c.Line(cx - dx, cy - dy, cx + dx, cy + dy, colour, width);
}

void Arrow(Canvas& c, double x, double y, double dx, double dy, uint32_t colour) { // from x, y
    const double n = std::hypot(dx, dy), ux = dx / n, uy = dy / n;
    c.Line(x, y, x + dx, y + dy, colour, 2);
    c.Line(x + dx, y + dy, x + dx - 8 * ux - 6 * uy, y + dy - 8 * uy + 6 * ux, colour, 2);
    c.Line(x + dx, y + dy, x + dx - 8 * ux + 6 * uy, y + dy - 8 * uy - 6 * ux, colour, 2);
}
} // namespace

CarSetupPage::CarSetupPage(career::GarageCar& car, const career::CareerData& data, std::string name, std::function<std::string(int)> partName, Measured measured)
    : car_(car), data_(data), name_(std::move(name)), partName_(std::move(partName)), measured_(std::move(measured)), sheet_(std::make_unique<TuneSheet>()) {
    LoadCarSheet(*sheet_, car_, data_.tables);
    came_ = sheet_->config;
    if (measured_) then_ = now_ = measured_(came_);
    Refresh();
}
CarSetupPage::~CarSetupPage() = default;

void CarSetupPage::Refresh() {
    std::vector<Tab> tabs;
    for (const char* t : kTabs) tabs.push_back({t, {}});
    auto usual = std::make_unique<TuneSheet>();
    for (const Setting& s : kSettings) {
        auto& rows = tabs[size_t(s.tab)].rows;
        SettingValue v[9]{}, standard[9]{};
        const int n = GetSetting(*sheet_, s.kind, v, data_);
        if (n < 1) {
            if (s.kind == kSettingLsdRearInitial || (s.kind != kSettingLsdInitial && s.tune == kTuneLsd)) continue; // one line speaks for the three
            int part = -1; // the first stage that is sold
            for (int stage = s.stage; stage <= 5 && part < 0; stage++)
                if (const int kind = PartKindOfStage(s.tune, stage); kind >= 0 && PartPrice(data_.tables, car_.carId, kind) >= 0) part = kind;
            if (part < 0 || s.tune == kTuneRacingModify) continue; // this car never has it
            Row r;
            r.setting = s.kind, r.name = s.tune == kTuneLsd ? "Differential" : s.name;
            const bool owned = !*s.needs && PartOwned(car_, part);
            r.needs = std::string(owned ? "Fit " : "Needs ") + (*s.needs ? std::string(s.needs) : partName_(part));
            rows.push_back(std::move(r));
            continue;
        }
        *usual = *sheet_;
        DefaultSetting(*usual, s.kind, data_);
        GetSetting(*usual, s.kind, standard, data_);
        SettingValue yaw[9]{};
        const bool yawRow = s.kind == kSettingLsdInitial && GetSetting(*sheet_, kSettingLsdRearInitial, yaw, data_) > 0; // the rear value has a line of its own
        for (int e = 0; e < n; e++) {
            if (yawRow && v[e].field & 1) continue;
            Row r;
            r.setting = s.kind, r.entry = e;
            r.name = e ? "" : s.name, r.side = SideName(s.kind, e, n, v[e].field);
            r.at = v[e].value, r.low = std::min(v[e].min, v[e].value), r.high = std::max(v[e].max, v[e].value), r.usual = standard[e].value;
            r.value = ValueText(s.kind, r.at);
            rows.push_back(std::move(r));
        }
    }
    std::erase_if(tabs, [](const Tab& t) { return t.rows.empty(); });
    tabs_ = std::move(tabs);
    tab_ = std::clamp(tab_, 0, std::max(0, int(tabs_.size()) - 1));
    row_ = tabs_.empty() ? 0 : std::clamp(row_, 0, int(tabs_[size_t(tab_)].rows.size()) - 1);
}

const CarSetupPage::Row* CarSetupPage::Current() const { return tabs_.empty() ? nullptr : &tabs_[size_t(tab_)].rows[size_t(row_)]; }

bool CarSetupPage::Move(int down) {
    if (tabs_.empty()) return false;
    const int to = std::clamp(row_ + down, 0, int(tabs_[size_t(tab_)].rows.size()) - 1);
    return to == row_ ? false : (row_ = to, true);
}

bool CarSetupPage::MoveTab(int right) {
    const int n = int(tabs_.size());
    if (n < 2) return false;
    tab_ = (tab_ + right + n) % n, row_ = 0;
    return true;
}

bool CarSetupPage::Change(int steps) {
    const Row* r = Current();
    if (!r || r->Fixed()) return false;
    SettingValue v[9]{};
    const int n = GetSetting(*sheet_, r->setting, v, data_);
    auto& e = v[r->entry];
    const int16_t next = SliderStep(e.value, int16_t(r->low), int16_t(r->high), steps);
    if (next == e.value) return false;
    e.value = next;
    SetSetting(*sheet_, r->setting, v, n, data_);
    Refresh();
    return true;
}

bool CarSetupPage::Default() {
    const Row* r = Current();
    if (!r || r->Locked()) return false;
    const CarConfig old = sheet_->config;
    const int setting = r->setting;
    DefaultSetting(*sheet_, setting, data_);
    if (setting == kSettingGearAuto) { // the ratios follow
        SettingValue v[9]{};
        const int n = GetSetting(*sheet_, setting, v, data_);
        SetSetting(*sheet_, setting, v, n, data_);
    }
    Refresh();
    return std::memcmp(&old, &sheet_->config, sizeof old) != 0;
}

void CarSetupPage::Measure() {
    if (measured_) now_ = measured_(sheet_->config);
}

bool CarSetupPage::Changed() const { return std::memcmp(&came_, &sheet_->config, sizeof came_) != 0; }

void CarSetupPage::Commit() {
    if (!Changed()) return;
    std::vector<uint8_t> scratch(0x400, 0);
    SettingsCommit out;
    out.garageCar = &car_;
    CommitSettings(*sheet_, data_.tables, BuildScratch{scratch.data()}, out);
    came_ = sheet_->config;
}

CarStance CarSetupPage::Stance() const { return CarStanceOf(data_.tables, before_ ? came_ : sheet_->config); }

CarSetupPage::Camera CarSetupPage::View() const {
    const Row* r = Current();
    if (!r) return {};
    switch (r->setting) {
    case kSettingRideHeight: case kSettingSprings: return {kSideYaw, 40, .92, 0};
    case kSettingCamber: return {double(r->entry ? kRearYaw + 130 : kFrontYaw - 130), 16, 1.22, -.09};
    case kSettingToe: return {double(r->entry ? kRearYaw + 260 : kFrontYaw - 260), 380, .66, 0};
    case kSettingBrakeBalance: return {kSideYaw + 300, 60, .95, 0};
    default: return {kFrontYaw - 420, 110, 1.0, 0};
    }
}

// The settings the test pad does not feel: a flat road, a held corner and a foot that lets the wheels grip leave them nothing to do.
bool Unseen(int setting) {
    switch (setting) {
    case kSettingToe: case kSettingDamperBump: case kSettingDamperRebound: case kSettingAntiRoll: case kSettingLsdDecel: case kSettingAsm: case kSettingTcs: return true;
    default: return false;
    }
}

// The car on the test pad, as it came and as it is set now. Green is better.
void CarSetupPage::DrawFigures(Canvas& c) const {
    if (!then_.pad.measured) return;
    Panel(c, kCarX, kFiguresY, kCarW, kFiguresH);
    constexpr int kEach = 134; // the last one is wider
    int cell = 0;
    const auto figure = [&](const char* label, double a, double b, const char* format, const std::string& unit, double noise, bool more) {
        const int x = kCarX + kEach * cell, middle = x + (cell == 4 ? kCarW - 4 * kEach : kEach) / 2, y = kFiguresY + 34;
        if (cell++) c.Box(x, kFiguresY + 10, 1, kFiguresH - 20, kLine);
        c.Text(font::kSmall, middle, kFiguresY + 5, label, kDim, 1);
        const auto text = [&](double v) { return v < 0 ? std::string("-") : Format(format, v); };
        const auto whole = [&](double v) { return v < 0 ? std::string("-") : text(v) + unit; };
        if (before_ || text(a) == text(b) || (a >= 0 && b >= 0 && std::abs(a - b) < noise)) {
            c.Text(font::kSmall, middle, y, whole(a), kText, 1);
            return;
        }
        const bool better = b >= 0 && (a < 0 || (b > a) == more);
        constexpr int kArrow = 28;
        const int from = middle - (c.Width(font::kSmall, text(a)) + kArrow + c.Width(font::kSmall, whole(b))) / 2;
        const int tip = from + c.Width(font::kSmall, text(a)) + kArrow - 6, line = y + font::kSmall.height / 2 + 1;
        c.Text(font::kSmall, from, y, text(a), kDim);
        c.Line(tip - 16, line, tip, line, kOrange, 5 / 3.0), c.Line(tip - 5, line - 5, tip, line, kOrange, 5 / 3.0), c.Line(tip - 5, line + 5, tip, line, kOrange, 5 / 3.0);
        c.Text(font::kSmall, tip + 6, y, whole(b), better ? kGood : kWarn);
    };
    figure("Turn 60 km/h", then_.pad.corner[0], now_.pad.corner[0], "%.2f", " g", then_.pad.corner[0] * .012, true);
    figure("Turn 120 km/h", then_.pad.corner[1], now_.pad.corner[1], "%.2f", " g", then_.pad.corner[1] * .028, true);
    figure("Braking 100-0", then_.pad.braking, now_.pad.braking, "%.1f", " m", .15, false);
    figure("0-100 km/h", then_.pad.to100, now_.pad.to100, "%.1f", " s", .06, false);
    figure("Top speed", then_.top, now_.top, "%.0f", " km/h", .6, true);
}

std::vector<uint32_t> CarSetupPage::Draw() const {
    Canvas c;
    Header(c, "Car Setup", name_, -1);
    Studio(c, kCarX, kCarY, kCarW, kCarH);
    if (tabs_.empty()) {
        Footer(c, "{X} Back");
        return c.px;
    }
    // The groups, with the shoulder buttons at both ends.
    const int n = int(tabs_.size()), left = 84, right = 1196, each = (right - left) / n;
    c.Text(font::kSmall, 34, 80, "{LB}", kDim), c.Text(font::kSmall, 1246, 80, "{RB}", kDim, 2);
    for (int i = 0; i < n; i++) {
        const bool on = i == tab_;
        c.Round(left + i * each + 4, 74, each - 8, 36, 18, on ? Rgb(60, 36, 0) : Grey(26)), c.Round(left + i * each + 4, 74, each - 8, 36, 18, on ? kOrange : Grey(70), on ? 3 : 1.5);
        c.Text(font::kSmall, left + i * each + each / 2, 74 + (36 - font::kSmall.height) / 2, tabs_[size_t(i)].name, on ? kText : kDim, 1);
    }
    const auto& rows = tabs_[size_t(tab_)].rows;
    for (size_t i = 0; i < rows.size(); i++) {
        const Row& r = rows[i];
        const int y = kRowsY + int(i) * kRowH, ty = y + (kRowH - 4 - font::kSmall.height) / 2;
        const bool on = int(i) == row_;
        page::Row(c, kListX, y, kListW, kRowH - 4, on, false);
        c.Text(font::kSmall, kListX + 12, ty, r.name, r.Locked() ? Grey(120) : on ? kText : Grey(204));
        if (r.Locked()) {
            c.Text(font::kSmall, kListX + kListW - 14, ty, r.needs, Rgb(196, 124, 30), 2);
            continue;
        }
        c.Text(font::kSmall, kListX + 186, ty, r.side, on ? kText : kDim);
        c.Text(font::kSmall, kListX + kListW - 14, ty, r.value, r.at == r.usual ? on ? kText : Grey(204) : kOrange, 2);
        const int x0 = kListX + 246, x1 = kListX + 380, my = y + (kRowH - 4) / 2;
        if (r.Fixed()) { c.Text(font::kSmall, (x0 + x1) / 2, ty, "fixed", Grey(110), 1); continue; }
        const auto at = [&](int v) { return x0 + int(std::lround(double(v - r.low) * (x1 - x0) / (r.high - r.low))); };
        c.Round(x0, my - 3, x1 - x0, 6, 3, Grey(16)), c.Round(x0, my - 3, std::max(6, at(r.at) - x0), 6, 3, on ? kOrange : kBrown);
        c.Box(at(r.usual) - 1, my - 9, 2, 18, Grey(130)); // the usual value
        c.Arc(at(r.at), my, 0, on ? 8 : 6, -181, 181, on ? kText : Grey(170));
    }

    DrawFigures(c);

    // What the chosen setting does.
    const Row& r = rows[size_t(row_)];
    const Setting& s = Of(r.setting);
    Panel(c, kCarX, kInfoY, kCarW, kInfoH);
    c.Text(font::kMedium, kCarX + 20, kInfoY + 8, r.Locked() ? r.name : s.name, kOrange);
    if (!r.Locked() && then_.pad.measured && Unseen(r.setting))
        c.Text(font::kSmall, kCarX + 36 + c.Width(font::kMedium, s.name), kInfoY + 17, "Felt on the road, not in the figures above.", kDim);
    int y = kInfoY + 52;
    std::string text = r.Locked() ? r.needs + ".\nYou can get it in the Tuning Shop." : s.text;
    if (r.Locked() && r.needs.starts_with("Fit ")) text = "You own it, but it is not on the car.\nFit it in the Tuning Shop.";
    for (size_t from = 0; from <= text.size();) {
        const size_t end = std::min(text.find('\n', from), text.size());
        c.Text(font::kSmall, kCarX + 20, y, std::string_view(text).substr(from, end - from), kText);
        y += font::kSmall.height + 3, from = end + 1;
    }
    const CarConfig& now = before_ ? came_ : sheet_->config;
    if (before_) c.Text(font::kSmall, kCarX + 16, kCarY + 10, "BEFORE", kOrange);
    const int cx = kCarX + kCarW - 92, cy = kInfoY + 82;
    if (!r.Locked() && r.setting == kSettingCamber) { // from the front, as it is
        const double lean = now.camber10[r.entry ? 1 : 0] / 10.0 * 3.14159265 / 180;
        c.Line(cx - 76, cy + 47, cx + 76, cy + 47, Grey(110), 2);
        for (const int side : {-1, 1}) {
            c.Line(cx + side * 48, cy - 46, cx + side * 48, cy + 46, Grey(90), 1, true);
            Tyre(c, cx + side * 48, cy, 88, 26, -side * lean, kText);
        }
        c.Line(cx - 34, cy, cx + 34, cy, Grey(120), 4);
    } else if (!r.Locked() && r.setting == kSettingToe) { // from above, the nose up
        const double turn = (int(now.toeCode[r.entry ? 1 : 0]) - 0x80) * .05 * kToeScale * 3.14159265 / 180;
        for (const int side : {-1, 1}) Tyre(c, cx + side * 48, cy + 6, 84, 24, -side * turn, kText);
        c.Line(cx - 36, cy + 6, cx + 36, cy + 6, Grey(120), 4);
        Arrow(c, cx, cy - 12, 0, -40, kOrange);
    }
    Footer(c, "{U} Choose     {S} Change     {Y} Default     {A} Hold: before     {X} Done     Right stick: look around");
    return c.px;
}

menu::MenuCarProjection SetupView(double aspect, const CarSetupPage::Camera& camera) {
    const double wide = 16.0 / 9; // the page fitted into the window, as ShowroomView
    const double scaleX = std::min(1.0, wide / aspect) * std::max(1.0, aspect * .75) * .75, scaleY = std::min(1.0, aspect / wide) * std::max(1.0, 1 / (aspect * .75));
    const auto x = [&](double p) { return int16_t(std::lround(256 + (p - 640) * scaleX * 8 / 15)); };
    const auto y = [&](double p) { return int16_t(std::lround(240 + (p - 360) * scaleY * 2 / 3)); };
    MenuItem viewport;
    viewport.x0 = x(CarSetupPage::kCarX + 2), viewport.x1 = x(CarSetupPage::kCarX + CarSetupPage::kCarW - 2);
    viewport.y0 = y(CarSetupPage::kCarY + 2), viewport.y1 = y(CarSetupPage::kCarY + CarSetupPage::kCarH - 2);
    menu::MenuCarCamera eye;
    eye.pitch = int16_t(std::lround(camera.pitch)), eye.yaw = int16_t(int(std::lround(camera.yaw)) & 0xFFF);
    constexpr double kCloser = 356.0 / CarSetupPage::kCarH; // the car keeps its size in the low cell
    auto p = menu::MenuCarProject(viewport, eye, true);
    for (size_t row = 0; row < 2; row++)
        for (auto& v : p.rotation[row]) v = int16_t(std::clamp(std::lround(v * camera.zoom * kCloser), -32767l, 32767l));
    p.ofy += int32_t(std::lround(camera.up * p.h * 65536));
    return p;
}

} // namespace gt2game

#include "switch_panel.h"

#include <algorithm>
#include <cmath>
#include <string_view>

#include "gt2formats/png_reader.h"
#include "gt2view/period_gauges.h"
#include "page_canvas.h"

namespace gt2game {
namespace {

struct Sheet { const char* base64; };
constexpr Sheet kSheets[5] = {
#include "switch_sheets.inc"
};
constexpr int kSheetW = 1386, kSheetH = 1683;
constexpr int Px(int units) { return units * 9 / 8; } // the sheets are laid out in units of 8 = 9 pixels

std::vector<uint8_t> Decode(std::string_view text) {
    std::vector<uint8_t> out;
    out.reserve(text.size() / 4 * 3);
    uint32_t bits = 0;
    int n = 0;
    for (const char c : text) {
        const int v = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1;
        if (v < 0) break;
        bits = bits << 6 | uint32_t(v), n += 6;
        if (n >= 8) n -= 8, out.push_back(uint8_t(bits >> n));
    }
    return out;
}

} // namespace

int SwitchDecade(int style) {
    using namespace gt2view::period;
    return style == k60s ? 0 : style == k70s ? 1 : style == k80s ? 2 : style == k90s || style == k90sVag ? 3 : 4;
}

bool OnPanel(const TrimSetup& setup, int item) {
    if (item >= kTrimItems) return item == kPanelGauges ? setup.gaugeSet >= 0 : setup.gaugeSize > 0;
    return setup.has[size_t(item)] && (item != kTrimMap || setup.Maps());
}

int NextOnPanel(const TrimSetup& setup, int item, int way) {
    int at = int(std::ranges::find(kPanelOrder, item) - kPanelOrder.begin()) % kPanelItems;
    if (way) at = (at + way + kPanelItems) % kPanelItems;
    for (int i = 0; i < kPanelItems && !OnPanel(setup, kPanelOrder[size_t(at)]); i++) at = (at + (way < 0 ? kPanelItems - 1 : 1)) % kPanelItems;
    return kPanelOrder[size_t(at)];
}

SwitchState SwitchStateOf(const TrimSetup& setup, const std::pair<gt2::dyno::Parts, gt2::dyno::Map>* tune, const gt2::dyno::Trim& trim, int item, int periodStyle) {
    namespace dyno = gt2::dyno;
    SwitchState s;
    s.decade = SwitchDecade(periodStyle), s.item = item;
    for (int i = 0; i < kPanelItems; i++) s.has[size_t(i)] = OnPanel(setup, i);
    if (tune) {
        const dyno::Map now = dyno::Trimmed(tune->second, tune->first, trim);
        const std::string_view name = dyno::ModeName(now);
        s.map = name.starts_with("E") ? 0 : name.starts_with("N") ? 1 : name.starts_with("AG") ? 2 : 3;
        s.antilag = std::clamp(int(now.antilag), 0, 2), s.diesel = tune->first.diesel;
        s.overrun = s.diesel ? dyno::PostLevel(dyno::Overrun(now)) / 5. : double(dyno::Overrun(now)) / dyno::kMostOverrun;
    }
    if (!setup.tcsGains.empty()) s.tcs = std::clamp(double(setup.Tcs(trim)) / double(setup.tcsGains.size()), 0., 1.);
    s.valve = trim.valve >= 0 ? trim.valve != 0 : setup.valve;
    s.lights = setup.lights, s.colour = std::clamp(setup.colour, 0, kGaugeColours - 1), s.clearing = setup.clearing;
    s.size = (std::clamp(setup.gaugeSize, 70, 150) - 70) / 80.;
    if (item >= kTrimItems) {
        static constexpr const char* kSets[] = {"GAUGES OF THE CAR", "GAUGES OF THE DECADE", "GAUGES OF THE 2000S", "GAUGES OF THE CAR, 2ND SET", "GAUGES OF THE CAR, 3RD SET", "GAUGES OF THE CAR, 4TH SET", "GAUGES OF THE CAR, 5TH SET", "GAUGES OF THE CAR, 6TH SET"}; // as in GaugeKind
        s.says = (item == kPanelGauges ? std::string(kSets[std::clamp(setup.gaugeSet, 0, 7)]) : "GAUGE SIZE " + std::to_string(setup.gaugeSize) + "%") + "     This car remembers it";
        return s;
    }
    const TrimText text = TrimTextOf(setup, tune, trim, item);
    for (const auto& [t, chosen] : text.items) if (chosen) s.says = t;
    if (!text.detail.empty()) s.says += "     " + text.detail;
    s.warning = text.warning;
    return s;
}

void SwitchPanel::Slide(bool out) { shown_ = out ? std::min(1., shown_ + 1 / 14.) : std::max(0., shown_ - 1 / 10.); }

bool SwitchPanel::Step(const SwitchState& state) {
    const auto to = [](double& now, double target) {
        const double was = now;
        now = std::abs(target - now) < .004 ? target : now + (target - now) * .3;
        return now != was;
    };
    const double antilag = state.antilag / 2.;
    bool changed = picture_.empty() || !(state == state_);
    if (picture_.empty() || sheet_ != state.decade) overrun_ = state.overrun, tcs_ = state.tcs, antilag_ = antilag, size_ = state.size, changed = true;
    changed |= to(overrun_, state.overrun);
    changed |= to(tcs_, state.tcs);
    changed |= to(antilag_, antilag);
    changed |= to(size_, state.size);
    if (!changed) return false;
    state_ = state;
    if (sheet_ != state.decade) {
        const gt2::PngImage png = gt2::DecodePng(Decode(kSheets[std::clamp(state.decade, 0, 4)].base64));
        if (png.width != kSheetW || png.height != kSheetH) throw std::runtime_error("switch panel: a sheet of the wrong size");
        sprites_.resize(png.rgba.size());
        for (size_t i = 0; i < png.rgba.size(); i += 4) {
            const float a = float(png.rgba[i + 3]) / 255;
            for (size_t k = 0; k < 3; k++) sprites_[i + k] = float(png.rgba[i + k]) * a;
            sprites_[i + 3] = a;
        }
        sheet_ = state.decade;
    }
    Paint();
    return true;
}

void SwitchPanel::Paint() {
    const SwitchState& s = state_;
    page::Canvas board;
    const auto over = [&](int x, int y, const float* p) { // premultiplied over what is there
        if (x < 0 || y < 0 || x >= W || y >= H || p[3] <= 0) return;
        uint32_t& d = board.px[size_t(y) * page::Canvas::W + size_t(x)];
        uint32_t out = 0xFF000000u;
        for (int k = 0; k < 3; k++) out |= uint32_t(std::clamp(p[k] + float(d >> (8 * k) & 255) * (1 - p[3]) + .5f, 0.f, 255.f)) << (8 * k);
        d = out;
    };
    const auto put = [&](int sx, int sy, int w, int h, int x, int y) { // in the sheets' units
        for (int j = 0; j < Px(h); j++) for (int i = 0; i < Px(w); i++) over(Px(x) + i, Px(y) + j, &sprites_[(size_t(Px(sy) + j) * kSheetW + size_t(Px(sx) + i)) * 4]);
    };
    const auto sample = [&](double u, double v, float* out) {
        const int i = int(std::floor(u)), j = int(std::floor(v));
        const float a = float(u - i), b = float(v - j);
        const float* p = &sprites_[(size_t(j) * kSheetW + size_t(i)) * 4];
        const float* q = p + size_t(kSheetW) * 4;
        for (int k = 0; k < 4; k++) out[k] = (p[k] * (1 - a) + p[k + 4] * a) * (1 - b) + (q[k] * (1 - a) + q[k + 4] * a) * b;
    };
    const auto hand = [&](double cx, double cy, double way) { // the pointer of a knob, 250 degrees from end to end
        constexpr double sheetX = 992 * 1.125, sheetY = 80 * 1.125, r = 84;
        const double angle = (way * 250 - 125) / 57.29578, c = std::cos(angle), n = std::sin(angle);
        for (int y = int(cy - r); y <= int(cy + r); y++) for (int x = int(cx - r); x <= int(cx + r); x++) {
            const double dx = x + .5 - cx, dy = y + .5 - cy;
            if (dx * dx + dy * dy > r * r) continue;
            float p[4];
            sample(sheetX + dx * c + dy * n - .5, sheetY - dx * n + dy * c - .5, p), over(x, y, p);
        }
    };
    const auto has = [&](int item) { return s.has[size_t(item)]; };
    const auto chosen = [&](int item) { return has(item) && s.item == item; };
    const auto button = [&](int slot, int item, int sx, int sy, int litX, int litY) {
        if (has(item)) put(sx, sy, 140, 136, 32 + slot * 140, 16);
        if (chosen(item)) put(litX, litY, 140, 136, 32 + slot * 140, 16);
    };
    put(0, 0, 904, 496, 0, 0);
    static constexpr int kMapAt[4][2] = {{840, 632}, {1008, 632}, {840, 1312}, {1008, 1312}};
    button(0, kTrimMap, kMapAt[s.map][0], kMapAt[s.map][1], 0, 1312);
    button(1, kTrimValve, s.valve ? 168 : 0, 496, 168, 1312);
    button(2, kTrimLights, s.lights ? 504 : 336, 496, 336, 1312);
    button(3, kPanelGauges, 1056, 768, 1056, 904);
    button(4, kTrimColour, s.colour * 168, 632, 504, 1312);
    button(5, kTrimScanner, s.clearing ? 840 : 672, 496, 672, 1312);
    if (has(kTrimPops)) {
        put(s.diesel ? 264 : 0, 768, 264, 272, 16, 160);
        if (chosen(kTrimPops)) s.diesel ? put(0, 1040, 264, 272, 16, 160) : put(792, 768, 264, 272, 16, 160);
        hand(148 * 1.125, 296 * 1.125, overrun_);
    }
    if (has(kTrimTcs)) {
        put(528, 768, 264, 272, 624, 160);
        if (chosen(kTrimTcs)) put(264, 1040, 264, 272, 624, 160);
        hand(756 * 1.125, 296 * 1.125, tcs_);
    }
    constexpr int kSlideX = 280, kAntilagY = 152, kSizeY = 286;
    const auto tab = [&](double way, int y) { // of a slider, where it stands
        const double x = (kSlideX + 56 + way * 232 - 32) * 1.125, left = std::floor(x);
        const int top = Px(y + 92 - 40);
        for (int j = 0; j < Px(80); j++) for (int i = 1; i < Px(64) - 1; i++) {
            float p[4];
            sample(1080 * 1.125 + i - (x - left), j, p), over(int(left) + i, top + j, p);
        }
    };
    if (has(kTrimAntilag)) {
        put(872, 1040, 344, 136, kSlideX, kAntilagY);
        put(s.antilag * 344, 1448, 344, 48, kSlideX, kAntilagY + 40);
        if (chosen(kTrimAntilag)) put(872, 1176, 344, 136, kSlideX, kAntilagY);
        tab(antilag_, kAntilagY);
    }
    if (has(kPanelSize)) {
        put(528, 1040, 344, 136, kSlideX, kSizeY);
        if (chosen(kPanelSize)) put(528, 1176, 344, 136, kSlideX, kSizeY);
        tab(size_, kSizeY);
    }
    const auto& f = page::font::kSmall;
    const int foot = Px(440);
    board.Text(f, W / 2, foot + 4, s.says, s.warning ? page::kCoin : page::kWhite, 1);
    board.Text(f, W / 2, H - f.height - 5, "{S}choose     {U}change     {A} back to the menu", page::Raw(190), 1);
    picture_.resize(size_t(W) * H);
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        const double r = 22, dx = std::max(x + .5 - (W - r), 0.), dy = std::max(r - y - .5, 0.); // the one corner that stands free
        picture_[size_t(y) * W + size_t(x)] = (board.px[size_t(y) * page::Canvas::W + size_t(x)] & 0xFFFFFFu) | uint32_t(std::lround(255 * std::clamp(r - std::hypot(dx, dy) + .5, 0., 1.))) << 24;
    }
}

std::vector<uint32_t> SwitchPanel::Tab() {
    page::Canvas board;
    const auto& f = page::font::kSmall;
    board.Box(0, 0, kTabW, kTabH, page::Grey(30)), board.Box(0, 0, kTabW, 2, page::Grey(110)), board.Box(kTabW - 2, 0, 2, kTabH, page::Grey(110)), board.Box(0, kTabH - 2, kTabW, 2, page::Grey(70));
    board.Text(f, 22, (kTabH - f.height) / 2, "{S}SWITCHES", page::kText);
    std::vector<uint32_t> out(size_t(kTabW) * kTabH);
    for (int y = 0; y < kTabH; y++) for (int x = 0; x < kTabW; x++) out[size_t(y) * kTabW + size_t(x)] = board.px[size_t(y) * page::Canvas::W + size_t(x)] | 0xFF000000u;
    return out;
}

} // namespace gt2game

#include "gt2view/race_gauges.h"
#include "gt2formats/units.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <string_view>

#include "gt2view/period_gauges.h"
#include "gt2view/race_gauge_font.h"

namespace gt2view {
namespace {
namespace font = gauge_font;

using Rgb = std::array<uint8_t, 3>;
constexpr Rgb kWhite{240, 240, 240}, kDim{165, 165, 165}, kOrange{255, 154, 0}, kBlue{110, 178, 255}, kGood{120, 214, 120}, kWarn{255, 200, 60}, kRed{255, 70, 54},
    kFace{10, 11, 13};
constexpr double kDegrees = 57.295779513, kSweep = 130;

// The atlas: the rev counter's face and its lit ring, the small faces with the glow, then the glyph rows.
constexpr int kBig = 512, kSmall = 256, kSmallRow = kBig, kGlyphRow = kBig + kSmall, kLabelRow = 920;
constexpr double kBigScale = 5.4, kSmallScale = 6; // texels per HUD pixel
constexpr int kSpare = 3 * kSmall;                 // the small row's last cell: needles, the hub, a white texel and the captions
constexpr double kRevX = 266, kRevY = 188, kRevR = 46, kSideX = 199, kMixtureY = 169, kBoostY = 212, kSideR = 20;
constexpr double kFuelX = 199; // the plate of the fuel tank

constexpr double kSize = .8, kE46Size = .63, kLeftSize = .83, kCornerX = kRevX + kRevR, kCornerY = kRevY + kRevR; // of the layout above

// The E46 faces take the place of the big dial and its lit ring in the atlas: two dials, a column with the board computer's
// dot glyphs and the hub, and a row with the names of the failing parts.
constexpr double kUkMpg = 282.481, kUsMpg = 235.215; // miles per gallon at 1 l/100 km
constexpr int kDial = 448;
constexpr double kDialR = 40, kSpeedX = 189.5, kTachX = 272, kDialY = 179, kDialSweep = 128, kTachSweep = 112, kFootSweep = 52;
constexpr double kBoardX0 = 149.5, kBoardX1 = 312, kBoardY = 229, kDotTexels = 6, kGearX = (kSpeedX + kTachX) / 2;
constexpr double kHangX[] = {20.5, 62.5}, kLeftY = kCornerY - 20.6; // the boost and the mixture gauge: in the left corner,
constexpr double kLeftEdge = 14;                                   // from here
constexpr Rgb kAmber{255, 142, 28}, kNeedleRed{255, 78, 28};

double Angle(double v, double low, double high) { return -kSweep + 2 * kSweep * std::clamp((v - low) / (high - low), 0.0, 1.0); }

struct Painter {
    std::vector<uint32_t> px = std::vector<uint32_t>(size_t(kGaugeAtlas) * kGaugeAtlasH, 0);
    void Blend(int x, int y, Rgb c, double a) { // over, straight alpha
        if (x < 0 || y < 0 || x >= kGaugeAtlas || y >= kGaugeAtlasH || a <= 0) return;
        a = std::min(a, 1.0);
        uint32_t& d = px[size_t(y) * kGaugeAtlas + size_t(x)];
        const double under = (d >> 24) / 255.0 * (1 - a), sum = a + under;
        uint32_t out = uint32_t(std::lround(sum * 255)) << 24;
        for (int i = 0; i < 3; i++) out |= uint32_t(std::lround((c[size_t(i)] * a + (d >> (8 * i) & 255) * under) / sum)) << (8 * i);
        d = out;
    }
    // A ring from r0 to r1 between two angles (degrees, 0 = up, clockwise), `soft` texels of falloff outside its edges.
    template <class Colour> void Ring(double cx, double cy, double r0, double r1, double from, double to, double alpha, Colour&& colour, double soft = 1) {
        const double reach = r1 + soft + 1;
        for (int y = int(cy - reach); y <= int(cy + reach); y++)
            for (int x = int(cx - reach); x <= int(cx + reach); x++) {
                const double dx = x + .5 - cx, dy = y + .5 - cy, d = std::hypot(dx, dy), a = std::atan2(dx, -dy) * kDegrees;
                const double beyond = std::max({(from - a) * d, (a - to) * d, 0.0}) / kDegrees;
                const double edge = std::clamp((r1 - d) / soft + .5, 0.0, 1.0) * (r0 > 0 ? std::clamp((d - r0) / soft + .5, 0.0, 1.0) : 1);
                const double k = edge * std::clamp(1 - beyond, 0.0, 1.0);
                if (k > 0) Blend(x, y, colour(a), alpha * k * (soft > 1 ? k : 1));
            }
    }
    void Ring(double cx, double cy, double r0, double r1, double from, double to, Rgb c, double alpha = 1) {
        Ring(cx, cy, r0, r1, from, to, alpha, [&](double) { return c; });
    }
    void Tick(double cx, double cy, double angle, double r0, double r1, double width, Rgb c) {
        const double s = std::sin(angle / kDegrees), k = -std::cos(angle / kDegrees), mid = (r0 + r1) / 2;
        for (int y = int(cy + k * mid - r1); y <= int(cy + k * mid + r1); y++)
            for (int x = int(cx + s * mid - r1); x <= int(cx + s * mid + r1); x++) {
                const double dx = x + .5 - cx, dy = y + .5 - cy, along = dx * s + dy * k, across = std::abs(dy * s - dx * k);
                Blend(x, y, c, std::clamp(along - r0 + .5, 0.0, 1.0) * std::clamp(r1 - along + .5, 0.0, 1.0) * std::clamp(width / 2 - across + .5, 0.0, 1.0));
            }
    }
};

const font::Glyph* Find(const font::Font& f, char code) {
    for (int i = 0; i < f.count; i++) if (f.glyphs[i].code == code) return &f.glyphs[i];
    return nullptr;
}
int Width(const font::Font& f, std::string_view s) {
    int w = 0;
    for (char c : s) if (const auto* g = Find(f, c)) w += g->advance;
    return w;
}
void PaintGlyph(Painter& p, const font::Font& f, const font::Glyph& g, int x, int y, Rgb c) { // the ink's top left corner
    auto hex = [](char h) { return h <= '9' ? h - '0' : h - 'a' + 10; };
    for (int j = 0; j < g.height; j++)
        for (int i = 0; i < g.width; i++) {
            const char* at = f.coverage + (g.offset + uint32_t(j * g.width + i)) * 2;
            p.Blend(x + i, y + j, c, (hex(at[0]) * 16 + hex(at[1])) / 255.0);
        }
}
void PaintText(Painter& p, const font::Font& f, double cx, double cy, std::string_view s, Rgb c) { // centred on the capitals
    double x = cx - Width(f, s) / 2.0;
    for (char code : s)
        if (const auto* g = Find(f, code)) {
            PaintGlyph(p, f, *g, int(std::lround(x)) + g->left - 10, int(std::lround(cy - f.cap / 2.0)) + g->top - 64, c);
            x += g->advance;
        }
}

struct Cell { int x, y, w, h; };
Cell GearCell(int i) { return {i * 78, kGlyphRow, 78, 130}; }            // 0-9, R, N
Cell SpeedCell(int i) { return {i * 44, kLabelRow, 44, 82}; }            // 0-9 . -
constexpr Cell kNeedle{kSpare + 4, kSmallRow + 4, 24, 200}, kWhiteCell{kSpare + 40, kSmallRow + 4, 8, 8};
constexpr Cell kThermometer{kSpare + 4, kSmallRow + 208, 40, 44}, kDegree{kSpare + 36, kSmallRow + 20, 20, 20};
Cell CaptionCell(int i) { return {kSpare + 60, kSmallRow + 4 + i * 44, 180, 40}; }
constexpr Cell kLed{kSpare + 32, kSmallRow + 48, 24, 48}, kBoostTitle{936, kGlyphRow, 88, 40};
constexpr Cell kEngine{920, kLabelRow, 104, 64}, kEngineWord{920, kLabelRow + 64, 104, 40}, kCheckWord{936, kGlyphRow + 40, 88, 40}, kStopWord{936, kGlyphRow + 80, 88, 40}; // the engine's lamp
enum Caption { kKmh, kMph, kBar, kAfr, kKnock };
constexpr const char* kCaptions[] = {"km/h", "mph", "BAR", "AFR", "KNOCK"};
constexpr const char* kFaults[] = {"COILS MISFIRE", "INJECTORS MAXED", "FUEL PUMP MAXED"};
Cell FaultCell(int i) { return {i * 284, kGaugeAtlasH - 40, 280, 40}; } // by themselves: a lit band of period_gauges.h may cover all of the ring's place
// The ECU's maps in the order of dyno::Mode: their names and colours.
Cell AidCell(int i) { return {854 + i * 56, kGaugeAtlasH - 40, 54, 40}; } // ABS, TC, ESP, behind them
constexpr const char* kAids[] = {"ABS", "TC", "ESP"};
constexpr const char* kMapNames[] = {"ADVANCED", "NORMAL", "ECO", "AGGRESSIVE"};
constexpr Rgb kMapColours[] = {{196, 128, 255}, {90, 170, 255}, {90, 220, 100}, {255, 70, 54}};
Cell MapCell(int i) { return {i * 240, kGaugeAtlas, 240, 40}; }
constexpr Cell kMapWord{960, kGaugeAtlas, 64, 40};
constexpr Cell kPump{kBig + 156, 324, 40, 40}, kLitre{kBig + 206, 324, 30, 40}, kNoFuel{kBig + 146, 132, 220, 40}; // there too
constexpr Cell kUnits[] = {{kBig + 116, 372, 136, 40}, {kBig + 260, 372, 136, 40}, {kBig + 176, 84, 160, 40}}, kNow{kBig + 166, 414, 84, 38}, kAverage{kBig + 262, 414, 84, 38}; // of the consumption
constexpr const char* kUnitNames[] = {"l/100 km", "UK mpg", "US mpg"};
constexpr Cell kHub{2 * kDial + 4, 320, 120, 120};
Cell E46FaultCell(int i) { return {4 + i * 284, kDial + 12, 280, 40}; }

// The board computer's dots, 5 x 7, a row in five bits. Small letters are signs: o = average, d = degrees, p = petrol pump.
struct DotGlyph { char code; std::array<uint8_t, 7> rows; };
constexpr DotGlyph kDots[] = {
    {'0', {14, 17, 19, 21, 25, 17, 14}}, {'1', {4, 12, 4, 4, 4, 4, 14}}, {'2', {14, 17, 1, 2, 4, 8, 31}}, {'3', {31, 2, 4, 2, 1, 17, 14}},
    {'4', {2, 6, 10, 18, 31, 2, 2}}, {'5', {31, 16, 30, 1, 1, 17, 14}}, {'6', {6, 8, 16, 30, 17, 17, 14}}, {'7', {31, 1, 2, 4, 8, 8, 8}},
    {'8', {14, 17, 17, 14, 17, 17, 14}}, {'9', {14, 17, 17, 15, 1, 2, 12}}, {'.', {0, 0, 0, 0, 0, 12, 12}}, {'-', {0, 0, 0, 31, 0, 0, 0}},
    {'o', {1, 14, 19, 21, 25, 14, 16}}, {'d', {12, 18, 18, 12, 0, 0, 0}}, {'p', {28, 20, 29, 29, 29, 30, 28}}, {'R', {30, 17, 17, 30, 20, 18, 17}},
    {'N', {17, 17, 25, 21, 19, 17, 17}}, {'O', {14, 17, 17, 17, 17, 17, 14}}, {'U', {17, 17, 17, 17, 17, 17, 14}}, {'T', {31, 4, 4, 4, 4, 4, 4}},
    {'F', {31, 16, 16, 30, 16, 16, 16}}, {'E', {31, 16, 16, 30, 16, 16, 31}}, {'L', {16, 16, 16, 16, 16, 16, 31}}};
Cell DotCell(int i) { return {2 * kDial + 1 + i % 4 * 32, 1 + i / 4 * 44, 30, 42}; }

constexpr std::string_view kSpeedChars = "0123456789.-+";
constexpr Cell kPlate{590, kLabelRow, 330, 84}; // behind the difference to the best lap

// The sign every dashboard has: an engine seen from the side, its outline.
void PaintEngine(Painter& p, const Cell& cell) {
    constexpr double shape[][2] = {{27, 15}, {44, 15}, {44, 9}, {34, 9}, {34, 3}, {62, 3}, {62, 9}, {52, 9}, {52, 15}, {66, 15}, {75, 24}, {83, 24}, {83, 31}, {88, 31}, {88, 22}, {97, 22}, {97, 54}, {88, 54}, {88, 45},
                                   {83, 45}, {83, 60}, {41, 60}, {31, 50}, {20, 50}, {20, 38}, {13, 38}, {13, 51}, {6, 51}, {6, 19}, {13, 19}, {13, 31}, {20, 31}, {20, 22}};
    constexpr size_t n = std::size(shape);
    for (int y = 0; y < cell.h; y++)
        for (int x = 0; x < cell.w; x++) {
            const double px = x + .5, py = y + .5;
            double d = 1e9;
            for (size_t i = 0; i < n; i++) {
                const double *a = shape[i], *b = shape[(i + 1) % n], dx = b[0] - a[0], dy = b[1] - a[1];
                const double t = std::clamp(((px - a[0]) * dx + (py - a[1]) * dy) / (dx * dx + dy * dy), 0.0, 1.0);
                d = std::min(d, std::hypot(px - a[0] - t * dx, py - a[1] - t * dy));
            }
            p.Blend(cell.x + x, cell.y + y, {255, 255, 255}, std::clamp(2.9 - d, 0.0, 1.0));
        }
}

void PaintFace(Painter& p, double cx, double cy, double r) {
    p.Ring(cx, cy, 0, r, -181, 181, kFace, .74);
    p.Ring(cx, cy, r - 4, r, -181, 181, {120, 122, 126}, .9);
}

struct Zone { double from, to; Rgb colour; };
void PaintSmall(Painter& p, int column, double low, double high, double step, double small, std::initializer_list<Zone> zones) {
    const double cx = column * kSmall + kSmall / 2.0, cy = kSmallRow + kSmall / 2.0, r = kSideR * kSmallScale;
    PaintFace(p, cx, cy, r);
    for (const Zone& z : zones) p.Ring(cx, cy, r - 17, r - 9, Angle(z.from, low, high), Angle(z.to, low, high), z.colour);
    for (double v = low; v <= high + 1e-6; v += small) p.Tick(cx, cy, Angle(v, low, high), r - 24, r - 9, 3, kDim);
    for (double v = low; v <= high + 1e-6; v += step) {
        const double a = Angle(v, low, high);
        p.Tick(cx, cy, a, r - 31, r - 9, 5, kWhite);
        PaintText(p, font::kLabel, cx + std::sin(a / kDegrees) * (r - 50), cy - std::cos(a / kDegrees) * (r - 50), std::to_string(int(std::lround(v))), kWhite);
    }
}

// The Tuning Shop's digital gauges: a black bezel, a dark face and LEDs around it, lit by the builder.
constexpr int kLeds = 27;
constexpr double kLedR0 = 91, kLedR1 = 105; // texels
double LedValue(int i, double low, double high) { return low + (high - low) * i / (kLeds - 1); }
Rgb BoostLed(double bar, double top) { return bar < -1e-6 ? Rgb{120, 130, 150} : bar < top * .6 ? kBlue : bar < top * .85 ? kOrange : kRed; }
Rgb MixtureLed(double afr, bool diesel) { // rich is safe for a petrol engine, lean for a diesel
    if (diesel) return afr < 15.4 ? kRed : afr < 16.5 ? kWarn : kGood;
    return afr < 13.4 ? kGood : afr < 15.1 ? kWarn : kRed;
}
template <class Colour> void PaintDigital(Painter& p, int column, double low, double high, Colour&& colour) {
    const double cx = column * kSmall + kSmall / 2.0, cy = kSmallRow + kSmall / 2.0, r = kSideR * kSmallScale;
    p.Ring(cx, cy, 0, r - 10, -181, 181, {5, 6, 8}, .94);
    p.Ring(cx, cy, r - 12, r, -181, 181, 1, [](double a) { // lit from the top left
        const double light = std::pow(std::max(0.0, std::cos((a + 40) / kDegrees)), 2);
        return Rgb{uint8_t(26 + 74 * light), uint8_t(27 + 75 * light), uint8_t(30 + 78 * light)};
    });
    p.Ring(cx, cy, r - 13, r - 11, -181, 181, {0, 0, 0});
    for (int i = 0; i < kLeds; i++) {
        Rgb c = colour(LedValue(i, low, high));
        for (uint8_t& x : c) x = uint8_t(x * .24);
        p.Tick(cx, cy, -kSweep + 2 * kSweep * i / (kLeds - 1), kLedR0, kLedR1, 11, c);
    }
}

double DialAngle(double v, double top, double sweep) { return -sweep + 2 * sweep * std::clamp(v / top, 0.0, 1.0); }
// The consumption's scale hangs in the foot of the rev counter, nothing on the left; 0 = straight down. It runs in miles per
// gallon, from 50 to 0, whatever unit it is written in: hard racing then moves the needle as little as it moves the figure.
constexpr double kMostMiles = 50;
double FootAngle(double litres, int unit) {
    const double miles = (unit == 3 ? kUsMpg : kUkMpg) / std::max(litres, .1);
    return 180 - DialAngle(kMostMiles - miles, kMostMiles, kFootSweep);
}

void PaintE46(Painter& p, const GaugeFace& f) {
    constexpr double c = kDial / 2.0, r = kDialR * kBigScale;
    const auto dial = [&](double x) {
        p.Ring(x, c, 0, r, -181, 181, {7, 7, 8}, .62); // the road shows through
        p.Ring(x, c, r - 5, r, -181, 181, 1, [](double a) { // a thin bright ring, lit from above
            const double light = .5 + .5 * std::cos(a / kDegrees);
            return Rgb{uint8_t(84 + 126 * light), uint8_t(86 + 126 * light), uint8_t(90 + 128 * light)};
        });
    };
    const auto number = [&](const font::Font& face, double x, double angle, double radius, const std::string& s, Rgb colour) {
        PaintText(p, face, x + std::sin(angle / kDegrees) * radius, c - std::cos(angle / kDegrees) * radius, s, colour);
    };
    dial(c), dial(kDial + c);
    constexpr int step = 20;
    for (int v = 0; v <= f.speedTop; v += step / 2) {
        const double a = DialAngle(v, f.speedTop, kDialSweep);
        p.Tick(c, c, a, v % step ? r - 24 : r - 32, r - 10, v % step ? 3 : 5, kWhite);
        if (v % step == 0) number(font::kLabel, c, a, r - 54, std::to_string(v), kWhite);
    }
    PaintText(p, font::kLabel, c, c - 62, f.metric ? "km/h" : "mph", kWhite);
    const double x = kDial + c, top = f.thousands * 1000.0;
    p.Ring(x, c, r - 23, r - 10, DialAngle(f.redRpm, top, kTachSweep), kTachSweep, kRed, .9);
    const int every = f.thousands > 12 ? 2 : 1;
    for (int i = 0; i <= f.thousands * 4; i++) {
        const double a = DialAngle(i * 250.0, top, kTachSweep);
        const Rgb colour = i * 250 >= f.redRpm ? kRed : kWhite;
        p.Tick(x, c, a, i % 4 == 0 ? r - 34 : i % 2 == 0 ? r - 28 : r - 22, r - 10, i % 4 ? 2.5 : 5.5, colour);
        if (i % 4 == 0 && i / 4 % every == 0) number(font::kNumber, x, a, r - 62, std::to_string(i / 4), kWhite);
    }
    PaintText(p, font::kLabel, x, c - 62, "x1000 rpm", kWhite);
    if (f.economyUnit) {
        const auto colour = [&](double a) { return ConsumptionColour(((a < 0 ? a + 360 : a) - 180) / -kFootSweep * .5 + .5, 1, .25, .9); };
        p.Ring(x, c, r - 18, r - 10, 180 - kFootSweep, 180, 1, colour), p.Ring(x, c, r - 18, r - 10, -180, -180 + kFootSweep, 1, colour);
        const auto mark = [&](double litres, int figure) { // below 0 = only a tick
            const double a = FootAngle(litres, f.economyUnit);
            p.Tick(x, c, a, figure < 0 ? r - 24 : r - 30, r - 10, figure < 0 ? 3 : 5, kWhite);
            if (figure >= 0) number(font::kLabel, x, a, r - 48, std::to_string(figure), kWhite);
        };
        if (f.economyUnit > 1)
            for (int miles = 0; miles <= int(kMostMiles); miles += 5) mark((f.economyUnit == 3 ? kUsMpg : kUkMpg) / std::max(double(miles), 1e-3), miles % 10 ? -1 : miles);
        else
            for (const int litres : {6, 7, 8, 10, 15, 20, 30, 60}) mark(litres, litres == 6 || litres == 10 || litres == 20 || litres == 60 ? litres : -1);
        PaintText(p, font::kLabel, x, c + 74, kUnitNames[std::clamp(f.economyUnit, 1, 3) - 1], kDim);
    }
    p.Ring(kHub.x + 60, kHub.y + 60, 0, 56, -181, 181, {16, 16, 18});
    p.Ring(kHub.x + 60, kHub.y + 60, 50, 56, -181, 181, {52, 53, 57});
    for (int i = 0; i < 3; i++) PaintText(p, font::kLabel, E46FaultCell(i).x + 140, E46FaultCell(i).y + 20, kFaults[i], {255, 255, 255});
    for (int g = 0; g < int(std::size(kDots)); g++)
        for (int row = 0; row < 7; row++)
            for (int column = 0; column < 5; column++)
                if (kDots[g].rows[size_t(row)] >> (4 - column) & 1)
                    for (int j = 0; j < 6; j++)
                        for (int i = 0; i < 6; i++) p.Blend(DotCell(g).x + column * 6 + i, DotCell(g).y + row * 6 + j, {255, 255, 255}, i == 5 || j == 5 ? .3 : 1);
}

void PaintWords(Painter& p) { // the plates': inside the lit ring of the rev counter
    for (int i = 0; i < 3; i++) {
        const Cell cell = FaultCell(i);
        PaintText(p, font::kLabel, cell.x + cell.w / 2.0, cell.y + cell.h / 2.0, kFaults[i], {255, 255, 255});
    }
    PaintText(p, font::kLabel, kNoFuel.x + kNoFuel.w / 2.0, kNoFuel.y + kNoFuel.h / 2.0, "OUT OF FUEL", {255, 255, 255});
    PaintText(p, font::kLabel, kLitre.x + kLitre.w / 2.0, kLitre.y + kLitre.h / 2.0, "l", {255, 255, 255});
    for (int i = 0; i < 3; i++) PaintText(p, font::kLabel, kUnits[i].x + kUnits[i].w / 2.0, kUnits[i].y + kUnits[i].h / 2.0, kUnitNames[i], {255, 255, 255});
    PaintText(p, font::kLabel, kNow.x + kNow.w / 2.0, kNow.y + kNow.h / 2.0, "NOW", {255, 255, 255});
    PaintText(p, font::kLabel, kAverage.x + kAverage.w / 2.0, kAverage.y + kAverage.h / 2.0, "AVG", {255, 255, 255});
    { // the filling station's pump: the body with its window, the foot, the hose
        const auto bar = [&](int x, int y, int w, int h) { for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) p.Blend(kPump.x + x + i, kPump.y + y + j, {255, 255, 255}, 1); };
        bar(7, 4, 17, 4), bar(7, 8, 4, 8), bar(20, 8, 4, 8), bar(7, 16, 17, 17), bar(4, 33, 23, 4);
        bar(24, 19, 5, 3), bar(27, 19, 3, 13), bar(27, 30, 8, 3), bar(33, 12, 3, 21), bar(30, 8, 3, 5), bar(32, 11, 3, 3);
    }
}

void PaintRevCounter(Painter& p, const GaugeFace& f) { // with the speed in figures; inside its lit ring the plates' words
    const double c = kBig / 2.0, r = kRevR * kBigScale, top = f.thousands * 1000.0;
    auto angle = [&](double rpm) { return Angle(rpm, 0, top); };
    PaintFace(p, c, c, r);
    p.Ring(c, c, r - 26, r - 11, -kSweep, kSweep, {62, 64, 68}, .8);
    p.Ring(c, c, r - 26, r - 11, angle(f.redRpm), kSweep, kRed, .75);
    const int every = f.thousands > 12 ? 2 : 1;
    for (int i = 0; i <= f.thousands * 4; i++) {
        const double a = angle(i * 250.0);
        const Rgb colour = i * 250 >= f.redRpm ? kRed : i % 4 ? kDim : kWhite;
        p.Tick(c, c, a, i % 4 ? r - 36 : r - 44, r - 26, i % 4 ? 2.5 : 5, colour);
        if (i % 4 == 0 && i / 4 % every == 0) PaintText(p, font::kNumber, c + std::sin(a / kDegrees) * (r - 71), c - std::cos(a / kDegrees) * (r - 71), std::to_string(i / 4), colour);
    }
    // The lit ring: the same place, uncovered up to the needle.
    p.Ring(kBig + c, c, r - 26, r - 11, -kSweep, kSweep, 1, [&](double a) {
        const double rpm = (a + kSweep) / (2 * kSweep) * top, t = std::clamp((rpm - f.redRpm + 2000) / 1500, 0.0, 1.0);
        if (rpm >= f.redRpm) return kRed;
        Rgb mix{};
        for (size_t i = 0; i < 3; i++) mix[i] = uint8_t(std::lround(kWhite[i] + (kOrange[i] - kWhite[i]) * t));
        return mix;
    });
    PaintWords(p);
}

struct Builder {
    std::vector<GaugeQuad> quads;
    // The board computer's text from its left edge; the pitch of a dot, returns the right edge.
    double Dots(double x, double y, double pitch, std::string_view s, Rgb colour) {
        for (char c : s) {
            for (int i = 0; i < int(std::size(kDots)); i++)
                if (kDots[i].code == c) Box(x, y - pitch * 3.5, pitch * 5, pitch * 7, DotCell(i), colour);
            x += pitch * (c == '.' ? 5 : 6);
        }
        return x;
    }
    void Box(double x, double y, double w, double h, const Cell& c, Rgb colour = {255, 255, 255}) {
        GaugeQuad q;
        const float x0 = float(x), x1 = float(x + w), y0 = float(y), y1 = float(y + h);
        const float u0 = float(c.x), u1 = float(c.x + c.w), v0 = float(c.y), v1 = float(c.y + c.h);
        q.x = {x0, x1, x1, x0}, q.y = {y0, y0, y1, y1}, q.u = {u0, u1, u1, u0}, q.v = {v0, v0, v1, v1}, q.color = colour;
        quads.push_back(q);
    }
    void Centred(double x, double y, double scale, const Cell& c, Rgb colour = {255, 255, 255}) { Box(x - c.w / scale / 2, y - c.h / scale / 2, c.w / scale, c.h / scale, c, colour); }
    void Plate(double x, double y, double w, double h) { // of any length: the round ends keep their shape
        const double end = 22 * h / kPlate.h;
        Box(x, y, end, h, {kPlate.x, kPlate.y, 22, kPlate.h});
        Box(x + end, y, w - 2 * end, h, {kPlate.x + 22, kPlate.y, kPlate.w - 44, kPlate.h});
        Box(x + w - end, y, end, h, {kPlate.x + kPlate.w - 22, kPlate.y, 22, kPlate.h});
    }
    void Needle(double x, double y, double angle, double r0, double r1, double width, Rgb colour) {
        const double s = std::sin(angle / kDegrees), k = -std::cos(angle / kDegrees), h = width / 2;
        GaugeQuad q;
        q.x = {float(x + s * r1 + k * h), float(x + s * r1 - k * h), float(x + s * r0 - k * h), float(x + s * r0 + k * h)};
        q.y = {float(y + k * r1 - s * h), float(y + k * r1 + s * h), float(y + k * r0 + s * h), float(y + k * r0 - s * h)};
        const float u0 = float(kNeedle.x), u1 = u0 + kNeedle.w, v0 = float(kNeedle.y), v1 = v0 + kNeedle.h;
        q.u = {u0, u1, u1, u0}, q.v = {v0, v0, v1, v1}, q.color = colour;
        quads.push_back(q);
    }
    void Led(double x, double y, double angle, double r, Rgb colour) { // the sprite's texels are the small faces'
        const double s = std::sin(angle / kDegrees), k = -std::cos(angle / kDegrees), h = kLed.h * (kLedR1 - kLedR0) / 34 / kSmallScale / 2, w = kLed.w * 11 / 12.0 / kSmallScale / 2;
        GaugeQuad q;
        for (size_t i = 0; i < 4; i++) {
            const double across = i == 0 || i == 3 ? -w : w, along = i < 2 ? h : -h;
            q.x[i] = float(x + s * (r + along) - k * across), q.y[i] = float(y + k * (r + along) + s * across);
            q.u[i] = float(i == 0 || i == 3 ? kLed.x : kLed.x + kLed.w), q.v[i] = float(i < 2 ? kLed.y : kLed.y + kLed.h);
        }
        q.color = colour;
        quads.push_back(q);
    }
    // Text in the speed's figures: every figure takes the same width, so a changing number stands still.
    void Figures(double x, double y, double scale, std::string_view s, Rgb colour) {
        auto advance = [&](char c) { return (c == '.' ? 20.0 : 40.0) / scale; };
        double w = 0;
        for (char c : s) w += advance(c);
        x -= w / 2;
        for (char c : s) {
            const Cell cell = SpeedCell(int(kSpeedChars.find(c)));
            Box(x + advance(c) / 2 - cell.w / scale / 2, y - cell.h / scale / 2, cell.w / scale, cell.h / scale, cell, colour);
            x += advance(c);
        }
    }
};
// The E46: two dials with needles, the gear between their feet and the board computer below.
void BuildE46(Builder& b, const GaugeFace& f, const GaugeState& s, const Cell& glow) {
    if (s.rpm >= std::min(s.shiftRpm, f.redRpm)) b.Centred(kTachX, kDialY, 110 / (kDialR + .5), glow, s.rpm >= f.redRpm ? kRed : kOrange);
    b.Plate(kGearX - 8.5, kDialY + 23, 17, 20); // behind the gear, between the dials
    b.Centred(kSpeedX, kDialY, kBigScale, {0, 0, kDial, kDial});
    b.Centred(kTachX, kDialY, kBigScale, {kDial, 0, kDial, kDial});
    const Consumption& c = s.consumption;
    if (f.economyUnit && c.AtNeedle() >= 0) b.Needle(kTachX, kDialY, FootAngle(c.AtNeedle(), f.economyUnit), kDialR * .5, kDialR - 2.5, 2.2, kNeedleRed);
    for (const auto& [x, angle] : {std::pair{kSpeedX, DialAngle(s.speed, f.speedTop, kDialSweep)}, std::pair{kTachX, DialAngle(s.rpm, f.thousands * 1000.0, kTachSweep)}}) {
        b.Needle(x, kDialY, angle, -8, kDialR - 3.5, 3, kNeedleRed);
        b.Centred(x, kDialY, 9, kHub);
    }
    const Rgb gear = s.slip ? kRed : !s.clutch ? Rgb{130, 78, 24} : kAmber;
    const std::string speed = std::to_string(std::clamp(s.speed, 0, 999));
    b.Dots(kSpeedX - (double(speed.size()) * 6 - 1) * .75, kDialY + 26, 1.5, speed, kAmber);
    if (s.odometer >= 0) { // as in the real one: at the foot of the speedometer, with the dot of a clock that was turned back
        const std::string clock = std::to_string(int(s.odometer * (f.metric ? 1 : 1 / 1.609344)) % 1000000);
        const double x = kSpeedX - (double(clock.size()) * 6 - 1) * .375;
        const double end = b.Dots(x, kDialY + 34.8, .75, clock, kAmber);
        if (s.tampered) b.Dots(end - .75, kDialY + 34.8, .75, ".", kAmber);
    }
    b.Dots(kGearX - 6, kDialY + 33, 2.4, s.gear < 0 ? "N" : s.gear == 0 ? "R" : std::to_string(std::min(s.gear, 9)), gear);
    b.Plate(kBoardX0, kBoardY - 6.5, kBoardX1 - kBoardX0, 13);
    constexpr double pitch = 1.2;
    double x = kBoardX0 + 5;
    if (s.fuelLow > 1) b.Dots(x, kBoardY, pitch, "OUT OF FUEL", kRed);
    else {
        char text[16];
        std::snprintf(text, sizeof text, "%.1f", s.litres);
        if (s.litres >= 0) b.Dots(b.Dots(x, kBoardY, pitch, "p", kAmber) + 1, kBoardY, pitch, text, s.fuelLow ? kRed : kAmber);
        if (c.unit > 0) b.Dots(x + 47, kBoardY, pitch, ConsumptionText(c.now, c.unit), ConsumptionColour(c.now, c.hard, .3, 1.05));
    }
    if (c.unit > 0) b.Dots(b.Dots(x + 85, kBoardY, pitch, "o", kAmber) + 1, kBoardY, pitch, ConsumptionText(c.average, c.unit), ConsumptionColour(c.average, c.hard, .45, .95));
    if (s.coolant) {
        const std::string heat = std::to_string(s.coolant) + "d";
        b.Dots(kBoardX1 - 4 - double(heat.size()) * 6 * pitch, kBoardY, pitch, heat, s.coolant >= kCoolantHot ? kRed : s.coolant >= kCoolantWarm ? Rgb{255, 100, 40} : kAmber);
    }
}
} // namespace

std::string ConsumptionText(double litres, int unit) {
    if (litres < 0) return "--";
    const double shown = unit < 2 ? std::min(litres, 299.0) : std::min((unit == 2 ? kUkMpg : kUsMpg) / std::max(litres, .1), 199.0);
    char text[16];
    std::snprintf(text, sizeof text, shown < 99.95 ? "%.1f" : "%.0f", shown);
    return text;
}

Rgb ConsumptionColour(double litres, double hard, double low, double high) {
    if (litres < 0) return kDim;
    static constexpr Rgb kStops[] = {kGood, {255, 226, 70}, kOrange, kRed};
    const double t = std::clamp((litres / std::max(hard, 1e-3) - low) / (high - low), 0.0, 1.0) * 3;
    const int i = std::min(int(t), 2);
    Rgb out{};
    for (size_t k = 0; k < 3; k++) out[k] = uint8_t(std::lround(kStops[i][k] + (kStops[i + 1][k] - kStops[i][k]) * (t - i)));
    return out;
}

GaugeFace E46FaceOf(GaugeFace f, bool metric, double topKmh, const Consumption& c) {
    f.e46 = true, f.metric = metric;
    // What the car can do and a little more, at most the real E46's scale: the needle stops there, the figures go on.
    const double top = (metric ? topKmh : topKmh / 1.609344) * 1.05;
    f.speedTop = std::clamp(int(std::ceil(top / 20)) * 20, metric ? 120 : 80, metric ? 260 : 160);
    f.economyUnit = c.unit;
    return f;
}

GaugeFace PeriodFaceOf(GaugeFace f, int style, bool metric, double topKmh, const Consumption& c) {
    f = E46FaceOf(f, metric, topKmh, c);
    f.speedTop = period::SpeedTop(style, metric, (metric ? topKmh : topKmh / 1.609344) * 1.05); // no figures here: the scale goes as far as the car
    f.period = style, f.fahrenheit = gt2::fahrenheit;
    return f;
}

namespace {
double BoostUnit(const GaugeFace& f) { return f.psi ? 15 : 1; } // a big step of the boost gauge
double BoostEnd(const GaugeFace& f) { return f.boostTop * BoostUnit(f); }
} // namespace

GaugeFace GaugeFaceOf(int revLimitRpm, int shiftRpm, int boostCap, bool mixture, bool diesel, bool digitalBoost, bool digitalMixture) {
    GaugeFace f;
    f.thousands = std::clamp((revLimitRpm + 1299) / 1000, 4, 20);
    f.redRpm = std::max(shiftRpm, revLimitRpm - 500) / 100 * 100;
    f.boostTop = boostCap <= 0 ? 0 : boostCap > 0x2000 ? 3 : 2, f.psi = gt2::psi && f.boostTop;
    f.mixture = mixture, f.diesel = mixture && diesel, f.digitalBoost = digitalBoost && f.boostTop, f.digitalMixture = digitalMixture && mixture;
    return f;
}

std::vector<uint32_t> PaintGaugeAtlas(const GaugeFace& f) {
    Painter p;
    if (f.period) period::Paint(f, p.px, kGaugeAtlas), PaintWords(p);
    else if (f.e46) PaintE46(p, f);
    else PaintRevCounter(p, f);
    if (f.digitalBoost) PaintDigital(p, 0, -BoostUnit(f), BoostEnd(f), [&](double v) { return BoostLed(v, BoostEnd(f)); });
    else if (f.boostTop) PaintSmall(p, 0, -BoostUnit(f), BoostEnd(f), BoostUnit(f), f.psi ? 5 : .25, {{0, BoostEnd(f), kBlue}});
    if (f.digitalBoost || f.digitalMixture) {
        if (f.digitalMixture) PaintDigital(p, 1, f.diesel ? 14 : 10, f.diesel ? 24 : 16, [&](double v) { return MixtureLed(v, f.diesel); });
        for (int y = 0; y < kLed.h; y++) // a lit LED: the lens and its halo
            for (int x = 0; x < kLed.w; x++) {
                const double dx = std::max(std::abs(x + .5 - kLed.w / 2.0) - 5, 0.0), dy = std::max(std::abs(y + .5 - kLed.h / 2.0) - 16, 0.0), d = std::hypot(dx, dy);
                p.Blend(kLed.x + x, kLed.y + y, {255, 255, 255}, std::max(std::clamp(1.5 - d, 0.0, 1.0), .4 * std::pow(std::max(0.0, 1 - d / 6), 2)));
            }
        PaintText(p, font::kLabel, kBoostTitle.x + kBoostTitle.w / 2.0, kBoostTitle.y + kBoostTitle.h / 2.0, "BOOST", {255, 255, 255});
    }
    if (f.digitalMixture) {}
    else if (f.diesel) PaintSmall(p, 1, 14, 24, 2, 1, {{14, 15.4, kRed}, {15.4, 16.5, kWarn}, {16.5, 21, kGood}, {21, 24, kWarn}});
    else if (f.mixture) PaintSmall(p, 1, 10, 16, 2, .5, {{10, 11.4, kWarn}, {11.4, 13.3, kGood}, {13.3, 14, kWarn}, {14, 16, kRed}});
    p.Ring(kSmall * 2.5, kSmallRow + kSmall / 2.0, 104, 116, -181, 181, 1, [](double) { return Rgb{255, 255, 255}; }, 14); // the warning glow
    for (int y = 0; y < kNeedle.h; y++) // a blade, narrower at the tip, with a texel of margin for the filter
        for (int x = 0; x < kNeedle.w; x++) {
            const double half = 4 + 5.0 * y / kNeedle.h, across = std::abs(x + .5 - kNeedle.w / 2.0);
            p.Blend(kNeedle.x + x, kNeedle.y + y, {255, 255, 255}, std::clamp(half - across + .5, 0.0, 1.0) * std::clamp(std::min(y - .5, kNeedle.h - y - 1.5), 0.0, 1.0));
        }
    for (int y = 0; y < kWhiteCell.h; y++) for (int x = 0; x < kWhiteCell.w; x++) p.Blend(kWhiteCell.x + x, kWhiteCell.y + y, {255, 255, 255}, 1);
    { // the coolant's sign: a thermometer, and the degree ring
        const double x = kThermometer.x + kThermometer.w / 2.0, y = kThermometer.y;
        p.Ring(x, y + 33, 0, 9, -181, 181, {255, 255, 255});
        p.Tick(x, y + 33, 0, 0, 31, 8, {255, 255, 255});
        for (int i = 0; i < 3; i++) p.Tick(x + 8, y + 6 + i * 8, 90, 0, 7, 3.5, {255, 255, 255});
        p.Ring(kDegree.x + 10, kDegree.y + 10, 4.5, 8, -181, 181, {255, 255, 255});
    }
    PaintEngine(p, kEngine);
    for (int i = 0; i < 4; i++) PaintText(p, font::kLabel, MapCell(i).x + MapCell(i).w / 2.0, MapCell(i).y + 20, kMapNames[i], {255, 255, 255});
    PaintText(p, font::kLabel, kMapWord.x + kMapWord.w / 2.0, kMapWord.y + 20, "MAP", {255, 255, 255});
    for (int i = 0; i < 3; i++) PaintText(p, font::kLabel, AidCell(i).x + AidCell(i).w / 2.0, AidCell(i).y + 20, kAids[i], {255, 255, 255});
    for (const auto& [cell, word] : {std::pair{kEngineWord, "ENGINE"}, std::pair{kCheckWord, "CHECK"}, std::pair{kStopWord, "STOP"}}) PaintText(p, font::kLabel, cell.x + cell.w / 2.0, cell.y + cell.h / 2.0, word, {255, 255, 255});
    for (int i = 0; i < 5; i++) {
        const Cell cell = CaptionCell(i);
        PaintText(p, font::kLabel, cell.x + cell.w / 2.0, cell.y + cell.h / 2.0, i == kBar && f.psi ? "PSI" : kCaptions[i], {255, 255, 255});
    }
    auto glyph = [&](const font::Font& f2, char code, const Cell& cell) {
        const auto* g = Find(f2, code);
        PaintGlyph(p, f2, *g, cell.x + (cell.w - g->width) / 2, cell.y + (cell.h - f2.cap) / 2 + g->top - 64, {255, 255, 255});
    };
    for (int i = 0; i < 12; i++) glyph(font::kGear, "0123456789RN"[i], GearCell(i)), glyph(font::kSpeed, kSpeedChars[size_t(i)], SpeedCell(i));
    const Cell plus = SpeedCell(12); // the font has none
    for (const double a : {0.0, 90.0, 180.0, 270.0}) p.Tick(plus.x + plus.w / 2.0, plus.y + plus.h / 2.0, a, 0, 15, 8, {255, 255, 255});
    for (int y = 0; y < kPlate.h; y++)
        for (int x = 0; x < kPlate.w; x++) {
            const double r = 22, dx = std::max({r - x - .5, x + .5 - (kPlate.w - r), 0.0}), dy = std::max({r - y - .5, y + .5 - (kPlate.h - r), 0.0});
            p.Blend(kPlate.x + x, kPlate.y + y, kFace, .74 * std::clamp(r - std::hypot(dx, dy) + .5, 0.0, 1.0));
        }
    return std::move(p.px);
}

std::vector<uint32_t> HalfGaugeAtlas(const std::vector<uint32_t>& atlas) { // the mean of the texels under each, weighted by their alpha
    constexpr double step = double(kGaugeAtlas) / kHalfGaugeAtlas;
    std::vector<uint32_t> out(size_t(kHalfGaugeAtlas) * kHalfGaugeAtlasH);
    for (int y = 0; y < kHalfGaugeAtlasH; y++) for (int x = 0; x < kHalfGaugeAtlas; x++) {
        const double x0 = x * step, x1 = x0 + step, y0 = y * step, y1 = y0 + step;
        double sum[3]{}, alpha = 0;
        for (int v = int(y0); v < y1 && v < kGaugeAtlasH; v++) for (int u = int(x0); u < x1 && u < kGaugeAtlas; u++) {
            const double part = (std::min(x1, u + 1.0) - std::max(x0, double(u))) * (std::min(y1, v + 1.0) - std::max(y0, double(v)));
            const uint32_t p = atlas[size_t(v) * kGaugeAtlas + size_t(u)];
            const double a = part * (p >> 24);
            for (int k = 0; k < 3; k++) sum[k] += a * (p >> (8 * k) & 255);
            alpha += a;
        }
        if (alpha <= 0) continue;
        uint32_t p = uint32_t(std::lround(std::min(255.0, alpha / (step * step)))) << 24;
        for (int k = 0; k < 3; k++) p |= uint32_t(std::lround(std::min(255.0, sum[k] / alpha))) << (8 * k);
        out[size_t(y) * kHalfGaugeAtlas + size_t(x)] = p;
    }
    return out;
}

double HalfGaugeSize(const GaugeFace& face) { return period::OfModel(face.period) ? 1 : face.e46 ? 1.4 : 1.1; }
std::vector<GaugeQuad> HalfGauges(std::vector<GaugeQuad> quads, int view) {
    constexpr double kShare = .76, kTexel = double(kHalfGaugeAtlas) / kGaugeAtlas;
    const double foot = view ? kCornerY : kCornerY - 121; // the upper half ends at line 119
    for (GaugeQuad& q : quads) for (size_t i = 0; i < 4; i++) {
        const double corner = q.left ? kLeftEdge : kCornerX;
        q.x[i] = float(corner + (q.x[i] - corner) * kShare), q.y[i] = float(foot + (q.y[i] - kCornerY) * kShare);
        q.u[i] = float(q.u[i] * kTexel), q.v[i] = float(q.v[i] * kTexel);
    }
    return quads;
}

std::vector<GaugeQuad> BuildGauges(const GaugeFace& f, const GaugeState& s, bool revs, bool turbo) {
    Builder b;
    const Cell glow{kSmall * 2, kSmallRow, kSmall, kSmall};
    if (revs && f.period) {
        if (const auto tach = period::Tach(f); tach.r > 0 && s.rpm >= std::min(s.shiftRpm, f.redRpm)) b.Centred(tach.x, tach.y, 110 / (tach.r + .5), glow, s.rpm >= f.redRpm ? kRed : kOrange);
        period::Build(b.quads, f, s);
    } else if (revs && f.e46) BuildE46(b, f, s, glow);
    else if (revs) {
        const bool shift = s.rpm >= std::min(s.shiftRpm, f.redRpm);
        if (shift) b.Centred(kRevX, kRevY, 110 / (kRevR + .5), glow, s.rpm >= f.redRpm ? kRed : kOrange);
        b.Centred(kRevX, kRevY, kBigScale, {0, 0, kBig, kBig});
        const double end = Angle(s.rpm, 0, f.thousands * 1000.0), r0 = kRevR - 6, r1 = kRevR - 1;
        for (double from = -kSweep; from < end - 1e-3; from += 6) { // the lit ring up to the needle, in short straight pieces
            const double to = std::min(end, from + 6);
            GaugeQuad q;
            const std::array<std::array<double, 2>, 4> corners{{{from, r1 + .2}, {to, r1 + .2}, {to, r0}, {from, r0}}};
            for (size_t k = 0; k < 4; k++) {
                const double dx = std::sin(corners[k][0] / kDegrees) * corners[k][1], dy = -std::cos(corners[k][0] / kDegrees) * corners[k][1];
                q.x[k] = float(kRevX + dx), q.y[k] = float(kRevY + dy);
                q.u[k] = float(kBig * 1.5 + dx * kBigScale), q.v[k] = float(kBig / 2.0 + dy * kBigScale);
            }
            b.quads.push_back(q);
        }
        b.Needle(kRevX, kRevY, end, 17, kRevR - 1.5, 3, kOrange);
        const int gear = s.gear < 0 ? 11 : s.gear == 0 ? 10 : std::min(s.gear, 9);
        b.Centred(kRevX, kRevY - 3, 5.6, GearCell(gear), s.slip ? kRed : !s.clutch ? Rgb{120, 120, 120} : shift ? kOrange : Rgb{255, 255, 255});
        const double up = s.coolant ? 1.5 : 0; // room for the coolant below
        b.Figures(kRevX, kRevY + 23 - up, 5.4, std::to_string(std::clamp(s.speed, 0, 999)), kWhite);
        b.Centred(kRevX, kRevY + 35 - up * 1.5, 5.6, CaptionCell(s.metric ? kKmh : kMph), kDim);
        if (s.coolant) {
            const Rgb colour = s.coolant >= kCoolantHot ? kRed : s.coolant >= kCoolantWarm ? kOrange : Rgb{135, 137, 142};
            const double y = kRevY + 41.2;
            b.Centred(kRevX - 6.6, y - .1, 8.6, kThermometer, colour);
            const int shown = gt2::DisplayHeat(s.coolant);
            b.Figures(kRevX + 1.2, y, 13, std::to_string(shown), colour);
            b.Centred(kRevX + (shown > 99 ? 6.8 : 5.4), y - 1.5, 13, kDegree, colour);
        }
    }
    double sideX = kSideX, boostY = kBoostY, mixtureY = f.boostTop ? kMixtureY : kBoostY;
    auto small = [&](int column, double y, double value, double low, double high, const char* format, Caption caption, bool warning) {
        if (warning) b.Centred(sideX, y, 110 / (kSideR + .3), glow, kRed);
        b.Centred(sideX, y, kSmallScale, {column * kSmall, kSmallRow, kSmall, kSmall});
        b.Needle(sideX, y, Angle(value, low, high), 1, kSideR - 3, 1.9, warning ? kRed : kOrange);
        char text[16];
        std::snprintf(text, sizeof text, format, value);
        b.Figures(sideX, y + 9.8, 13, text, warning ? kRed : kWhite);
        b.Centred(sideX, y + 15.4, 8, CaptionCell(caption), warning ? kRed : kDim);
    };
    // `from`: the LEDs between it and the value are lit. A value beyond the sensor's range shows dashes.
    auto digital = [&](int column, double y, double value, double low, double high, double from, bool outside, const Cell& title, const Cell* unit, bool warning, auto&& colour) {
        if (warning) b.Centred(sideX, y, 110 / (kSideR + .3), glow, kRed);
        b.Centred(sideX, y, kSmallScale, {column * kSmall, kSmallRow, kSmall, kSmall});
        // One colour for the figures and every LED that means no harm; the warnings stay as they are, white where the gauge itself is red.
        static constexpr Rgb kTints[] = {{255, 255, 255}, {255, 60, 48}, {70, 230, 90}, {60, 140, 255}, {255, 170, 30}};
        const int tinted = std::clamp(s.colour, 0, 4);
        const Rgb tint = kTints[tinted];
        const auto lit = [&](double v) {
            const Rgb c = colour(v);
            return !tinted ? c : c == kRed ? tinted == 1 ? kWhite : c : c == kWarn || (c == kOrange && tinted != 4) ? c : tint;
        };
        const double half = (high - low) / (kLeds - 1) / 2, a = std::min(value, from) - half, z = std::max(value, from) + half;
        for (int i = 0; i < kLeds && !outside; i++)
            if (const double v = LedValue(i, low, high); v >= a && v <= z)
                b.Led(sideX, y, -kSweep + 2 * kSweep * i / (kLeds - 1), (kLedR0 + kLedR1) / 2 / kSmallScale, warning ? kRed : lit(v));
        char text[16];
        std::snprintf(text, sizeof text, "%.1f", std::abs(value) < .05 ? 0.0 : value);
        b.Figures(sideX, y, 6.2, outside ? "---" : text, warning ? kRed : tint);
        b.Centred(sideX, y - 8.8, 9, title, warning ? kRed : tinted ? tint : kDim);
        if (unit) b.Centred(sideX, y + 9, 9, *unit, tinted ? tint : kDim);
    };
    const auto hang = [&](int place) { if (f.e46) sideX = kHangX[place]; }; // side by side in the other corner
    if (f.e46) boostY = mixtureY = kLeftY;
    const double blown = std::clamp(f.psi ? s.boost * 14.5037738 : s.boost, -BoostUnit(f), BoostEnd(f));
    const size_t right = b.quads.size();
    if (turbo && (f.digitalBoost || f.digitalMixture)) {
        const Cell bar = CaptionCell(kBar), afr = CaptionCell(s.knock ? kKnock : kAfr);
        const double low = f.diesel ? 14 : 10, high = f.diesel ? 24 : 16;
        if (hang(0); f.digitalBoost) digital(0, boostY, blown, -BoostUnit(f), BoostEnd(f), 0, false, kBoostTitle, &bar, false, [&](double v) { return BoostLed(v, BoostEnd(f)); });
        if (hang(f.boostTop ? 1 : 0); f.digitalMixture) digital(1, mixtureY, std::clamp(s.afr, low, high), low, high, low, s.afr > high, afr, nullptr, s.knock, [&](double v) { return MixtureLed(v, f.diesel); });
    }
    if (hang(0); turbo && f.boostTop && !f.digitalBoost) small(0, boostY, blown, -BoostUnit(f), BoostEnd(f), f.psi ? "%.0f" : "%.1f", kBar, false);
    if (hang(f.boostTop ? 1 : 0); turbo && f.mixture && !f.digitalMixture) small(1, mixtureY, s.afr, f.diesel ? 14 : 10, f.diesel ? 24 : 16, "%.1f", s.knock ? kKnock : kAfr, s.knock);
    if (f.e46) for (size_t i = right; i < b.quads.size(); i++) b.quads[i].left = true;
    const period::Place plates = f.period ? period::Plates(f) : period::Place{f.e46 ? kSpeedX : kSideX, f.e46 ? kTachX : kRevX, f.e46 ? kDialY - kDialR - 10 : kRevY - kRevR - 12, f.e46 ? kDialY - kDialR - 10 : kRevY - kRevR - 12};
    const double plateX = plates.left;
    double above = plates.y; // left of the difference to the best lap, above the small gauges: the plates stack up from here
    if (revs && s.engineMap > 0 && s.engineMap <= int(std::size(kMapNames))) { // the ECU's map in its colour, always in the same place
        const double x = f.e46 ? plateX + .5 : kFuelX;
        b.Box(x - 32, above - 8, 64, 16, kPlate);
        b.Centred(x - 22.5, above, 6.2, kMapWord, kWhite);
        b.Box(x - 14, above - 6, 44, 12, kWhiteCell, kMapColours[s.engineMap - 1]);
        b.Centred(x + 8, above, 5.2, MapCell(s.engineMap - 1), kFace);
        above -= 17;
    }
    if (revs && s.litres >= 0 && (!f.e46 || (f.period && s.fuelLow))) {
        const double fuelX = f.period ? plateX + .5 : kFuelX;
        const Rgb colour = s.fuelLow > 1 ? kRed : s.fuelLow ? kOrange : kWhite;
        b.Centred(fuelX, above, 5.2, kPlate);
        if (s.fuelLow > 1) b.Centred(fuelX, above, 5.2, kNoFuel, colour);
        else {
            char text[16];
            std::snprintf(text, sizeof text, "%.1f", s.litres);
            b.Centred(fuelX - 19, above, 4.6, kPump, colour);
            b.Figures(fuelX + 2, above, 6.4, text, colour);
            b.Centred(fuelX + 20, above, 5, kLitre, colour);
        }
        above -= 17;
    }
    if (const Consumption& c = s.consumption; revs && !f.e46 && c.unit > 0) {
        const double half = kPlate.w / 5.2 / 2, top = above - 16;
        b.Box(kFuelX - half, top, half * 2, 24, kPlate);
        b.Centred(kFuelX - 22, top + 6, 8, kNow, kDim);
        b.Centred(kFuelX, top + 6, 8, kUnits[std::min(c.unit, 3) - 1], kDim);
        b.Centred(kFuelX + 22, top + 6, 8, kAverage, kDim);
        b.Figures(kFuelX - 15, top + 16, 6.4, ConsumptionText(c.now, c.unit), ConsumptionColour(c.now, c.hard, .3, 1.05));
        b.Figures(kFuelX + 15, top + 16, 6.4, ConsumptionText(c.average, c.unit), ConsumptionColour(c.average, c.hard, .45, .95)); // evens out: a narrower scale
        above -= 25;
    }
    if (revs && s.engineLamp) {
        const double y = above;
        const Rgb colour = s.engineLamp > 1 ? kRed : kOrange;
        const bool stop = s.engineLamp > 1;
        constexpr double words = 6.4;
        b.Box(plateX - 28, y - 8, 57, 16, kPlate);
        b.Centred(plateX - 17.5, y, 6.4, kEngine, colour);
        b.Centred(plateX + (stop ? 1.8 : .4), y, words, stop ? kStopWord : kCheckWord, colour);
        b.Centred(plateX + 15.6, y, words, kEngineWord, colour);
    }
    if (revs) { // the parts that give up, by name: in the lamp's place, or above it
        double y = above - (s.engineLamp ? 17 : 0);
        const auto fault = [&](int i, Rgb colour) {
            b.Box(plateX - 28, y - 8, 57, 16, kPlate);
            b.Centred(plateX + .5, y, 5.6, f.e46 && !f.period ? E46FaultCell(i) : FaultCell(i), colour);
            y -= 17;
        };
        if (s.fuelShort) fault(s.fuelShort, kRed);
        const bool aids = s.aids[0] || s.aids[1] || s.aids[2];
        if (s.misfire && !(aids && y < 43)) fault(0, kOrange); // no room for both under the lap times: the engine's lamp is lit anyway
        if (aids) { // the driver's aids, each in its own place
            b.Box(plateX - 28, y - 8, 57, 16, kPlate);
            for (int i = 0; i < 3; i++) {
                const double x = plateX - 17.6 + i * 18.1;
                if (s.aids[i] == 2) b.Box(x - 8.7, y - 6.2, 17.4, 12.4, kWhiteCell, kOrange);
                if (s.aids[i]) b.Centred(x, y, 3.3, AidCell(i), s.aids[i] == 2 ? kFace : kDim);
            }
        }
    }
    if (s.timed) {
        const double shown = std::clamp(s.delta, -99.9, 99.9);
        char text[16];
        std::snprintf(text, sizeof text, std::abs(shown) < 9.995 ? "%+.2f" : "%+.1f", shown);
        const double x = plates.right, y = plates.rightY;
        b.Centred(x, y, 5.2, kPlate);
        b.Figures(x, y, 5.6, text, std::abs(shown) < .005 ? kWhite : shown < 0 ? kGood : kRed);
    }
    for (GaugeQuad& q : b.quads) for (size_t i = 0; i < 4; i++) { // the whole cluster, drawn smaller into its corner
        const double size = q.left ? kLeftSize : (f.e46 ? kE46Size : kSize) * s.size * (period::OfModel(f.period) && f.surround == 0 ? 1.12 : 1); // the dials alone may be larger
        q.x[i] = float(q.left ? kLeftEdge + double(q.x[i]) * size : kCornerX + (double(q.x[i]) - kCornerX) * size);
        q.y[i] = float(kCornerY + (double(q.y[i]) - kCornerY) * size);
    }
    return std::move(b.quads);
}

bool GaugesOnTheLeft(const GaugeFace& f, bool turbo) { return f.e46 && turbo && (f.boostTop || f.mixture); }

namespace {
constexpr double kMapScale = 6, kMapW = 64, kMapH = 54; // texels per HUD pixel, the room for the road's middle
constexpr double kTagH = kPadTagUnits;
constexpr double kRoad = 1.05 * kMapScale, kEdge = 2.3 * kMapScale; // from the middle: the white road, the dark edge around it
constexpr Cell MapDotCell(int i) { return {i * 64, kMapTexelsH - 64, 64, 64}; } // 0 = a disc, 1 = a soft shadow
} // namespace

CourseMapPicture PaintCourseMap(const std::vector<std::array<float, 2>>& line, bool ring, size_t mark) {
    CourseMapPicture m;
    if (line.size() < 3) return m;
    auto low = line[0], high = line[0];
    for (const auto& p : line) for (size_t k = 0; k < 2; k++) low[k] = std::min(low[k], p[k]), high[k] = std::max(high[k], p[k]);
    const double wide = std::max(high[0] - low[0], 1.f), deep = std::max(high[1] - low[1], 1.f);
    m.scale = std::min(kMapW / wide, kMapH / deep) * kMapScale;
    m.centreX = (low[0] + high[0]) / 2, m.centreZ = (low[1] + high[1]) / 2;
    m.w = std::ceil(wide * m.scale + 2 * kEdge + 4), m.h = std::ceil(deep * m.scale + 2 * kEdge + 4);
    m.px.assign(size_t(kMapTexelsW) * kMapTexelsH, 0);
    std::vector<float> near(m.px.size(), 1e6f); // texels to the middle of the road
    const auto at = [&](size_t i) { return std::array{m.w / 2 + (line[i][0] - m.centreX) * m.scale, m.h / 2 + (line[i][1] - m.centreZ) * m.scale}; };
    for (size_t i = 0; i + (ring ? 0 : 1) < line.size(); i++) {
        const auto a = at(i), b = at((i + 1) % line.size());
        const double dx = b[0] - a[0], dy = b[1] - a[1], length = std::max(dx * dx + dy * dy, 1e-9), reach = kEdge + 2;
        for (int y = std::max(0, int(std::min(a[1], b[1]) - reach)); y <= std::min(int(m.h) - 1, int(std::max(a[1], b[1]) + reach)); y++)
            for (int x = std::max(0, int(std::min(a[0], b[0]) - reach)); x <= std::min(int(m.w) - 1, int(std::max(a[0], b[0]) + reach)); x++) {
                const double px = x + .5 - a[0], py = y + .5 - a[1], t = std::clamp((px * dx + py * dy) / length, 0.0, 1.0);
                float& d = near[size_t(y) * kMapTexelsW + size_t(x)];
                d = std::min(d, float(std::hypot(px - t * dx, py - t * dy)));
            }
    }
    mark = std::min(mark, line.size() - 1);
    const size_t last = line.size() - 1;
    const auto a = at(mark), before = at(mark ? mark - 1 : ring ? last : 0), b = at(mark < last ? mark + 1 : ring ? 0 : last);
    const double long_ = std::max(std::hypot(b[0] - before[0], b[1] - before[1]), 1e-6), ux = (b[0] - before[0]) / long_, uy = (b[1] - before[1]) / long_;
    const auto put = [&](int x, int y, double road, double alpha, Rgb c) { // `road`: how much of `c` over the dark edge
        uint32_t out = uint32_t(std::lround(std::clamp(alpha, 0.0, 1.0) * 255)) << 24;
        for (size_t i = 0; i < 3; i++) out |= uint32_t(std::lround(kFace[i] + (c[i] - kFace[i]) * std::clamp(road, 0.0, 1.0))) << (8 * i);
        m.px[size_t(y) * kMapTexelsW + size_t(x)] = out;
    };
    for (int y = 0; y < int(m.h); y++)
        for (int x = 0; x < int(m.w); x++) {
            const double d = near[size_t(y) * kMapTexelsW + size_t(x)];
            const double px = x + .5 - a[0], py = y + .5 - a[1], along = std::abs(px * ux + py * uy), across = std::abs(py * ux - px * uy);
            const double line_ = std::clamp(.55 * kMapScale - along + .5, 0.0, 1.0) * std::clamp(2.6 * kMapScale - across + .5, 0.0, 1.0); // the start, or the finish
            const double road = std::clamp(kRoad - d + .5, 0.0, 1.0), edge = .68 * std::clamp((kEdge - d) / 5, 0.0, 1.0);
            if (line_ > 0) put(x, y, 1, std::max({line_, road, edge}), kNeedleRed);
            else if (edge > 0) put(x, y, road, std::max(road, edge), {240, 242, 245});
        }
    for (int i = 0; i < 2; i++)
        for (int y = 0; y < 64; y++)
            for (int x = 0; x < 64; x++) {
                const double d = std::hypot(x - 31.5, y - 31.5), alpha = i ? std::clamp((31 - d) / 9, 0.0, 1.0) * .8 : std::clamp(28 - d + .5, 0.0, 1.0);
                m.px[size_t(MapDotCell(i).y + y) * kMapTexelsW + size_t(MapDotCell(i).x + x)] = uint32_t(std::lround(alpha * 255)) << 24 | 0xFFFFFF;
            }
    return m;
}

GaugeQuad PadTagQuad(int width, int height, bool besideGauges, bool besideDiscMap) {
    Builder b;
    b.Box(besideGauges ? kLeftEdge + 83.1 * kLeftSize + 4 : besideDiscMap ? 114 : kLeftEdge, kCornerY - kTagH, width * kTagH / height, kTagH, {0, 0, width, height});
    b.quads[0].left = true;
    return b.quads[0];
}

std::vector<GaugeQuad> BuildCourseMap(const CourseMapPicture& m, const std::vector<MapDot>& dots, bool overGauges, bool overTag) {
    Builder b;
    if (m.px.empty()) return {};
    const double w = m.w / kMapScale, h = m.h / kMapScale, x = kLeftEdge - 1, bottom = overGauges ? kCornerY - 41.2 * kLeftSize - 4 : overTag ? kCornerY - kTagH - 4 : kCornerY;
    b.Box(x, bottom - h, w, h, {0, 0, int(m.w), int(m.h)});
    const auto dot = [&](const MapDot& d, double size, Rgb colour, int cell) {
        const double px = x + w / 2 + (d.x - m.centreX) * m.scale / kMapScale, py = bottom - h / 2 + (d.z - m.centreZ) * m.scale / kMapScale;
        b.Centred(std::clamp(px, x, x + w), std::clamp(py, bottom - h, bottom), 56 / size, MapDotCell(cell), colour);
    };
    for (const bool player : {false, true}) // the player's own on top
        for (const MapDot& d : dots) if (d.player == player) {
            dot(d, player ? 7.4 : 5.4, {0, 0, 0}, 1);
            if (player) dot(d, 5.4, kWhite, 0);
            dot(d, player ? 4 : 3.4, player ? kNeedleRed : kAmber, 0);
        }
    for (GaugeQuad& q : b.quads) q.left = true;
    return std::move(b.quads);
}

} // namespace gt2view

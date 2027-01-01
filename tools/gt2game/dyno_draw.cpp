// The dyno's page as a picture: the test cell with the rollers, the graph, the maps and the gauges.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string_view>

#include "dyno_page.h"
#include "gt2formats/car_wear.h"
#include "dyno_smoke.h"
#include "page_canvas.h"

namespace gt2game {
namespace {
using namespace gt2;
using namespace page;

// ---------------------------------------------------------------- the test cell

// The room around the car, seen by the car's own camera (DynoView): each pixel's ray meets the floor or a far wall.
// The rollers and the fan turn, so their pixels keep what they need to be drawn again.
struct Cell {
    struct Moving { uint32_t at; float light, angle, spokes; };
    std::vector<uint32_t> still;
    std::vector<Moving> moving;
};

double Noise(int x, int y) {
    uint32_t n = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u;
    n = (n ^ n >> 13) * 1274126177u;
    return double((n ^ n >> 16) & 1023) / 1023;
}

Cell BuildCell(const std::vector<double>& axles) { // the driven ones
    using V = DynoVisit;
    Cell cell;
    cell.still.assign(size_t(V::kCarW) * V::kCarH, Raw(6));
    const auto view = menu::MenuCarLinear(DynoView(1, 1));
    double m[3][3], inverse[3][3];
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) m[i][j] = double(view.rows[i][j]);
    const double det = m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) + m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) {
            const int a = (j + 1) % 3, b = (j + 2) % 3, c = (i + 1) % 3, d = (i + 2) % 3;
            inverse[i][j] = (m[a][c] * m[b][d] - m[a][d] * m[b][c]) / det;
        }
    auto apply = [&](double x, double y, double z) {
        std::array<double, 3> v{};
        for (int i = 0; i < 3; i++) v[size_t(i)] = inverse[i][0] * x + inverse[i][1] * y + inverse[i][2] * z;
        return v;
    };
    const auto eye = apply(-double(view.rows[0][3]), -double(view.rows[1][3]), -double(view.rows[2][3]));
    constexpr double kX = 3.9, kFront = -4.6, kRear = 5.2, kTop = 3.4, kRoller = .2;
    for (int j = 0; j < V::kCarH; j++)
        for (int i = 0; i < V::kCarW; i++) {
            const double fx = (V::kCarX + i + .5 - 160) * 8 / 15, fy = (V::kCarY + j + .5) * 2 / 3;
            const auto d = apply((fx - double(view.originX)) / double(view.H), (fy - double(view.originY)) / double(view.H), 1);
            // Where the ray leaves the room: the near walls are open to the camera.
            const double tx = ((d[0] > 0 ? kX : -kX) - eye[0]) / d[0], tz = ((d[2] > 0 ? kRear : kFront) - eye[2]) / d[2], ty = ((d[1] > 0 ? kTop : 0) - eye[1]) / d[1];
            const double t = std::min({tx, ty, tz});
            const double x = eye[0] + d[0] * t, y = eye[1] + d[1] * t, z = eye[2] + d[2] * t;
            const uint32_t at = uint32_t(j) * uint32_t(V::kCarW) + uint32_t(i);
            uint32_t c = 0;
            if (t == ty && d[1] < 0) { // floor
                const double light = std::exp(-(x * x / 7 + z * z / 11));
                double v = 30 + 62 * light + 7 * Noise(int(std::floor(x * 60)), int(std::floor(z * 60)));
                c = Raw(int(v));
                const double ax = std::abs(x);
                double axle = 99;
                for (double a : axles) if (std::abs(z - a) < std::abs(z - axle)) axle = a;
                const bool plate = std::abs(z - axle) < .62 && ax < 1.5;
                if (std::abs(ax - 1.75) < .045 && std::abs(z) < 3.4) c = Mix(Raw(10), kMain, .25 + .6 * light);
                if (plate) {
                    c = Raw(int(46 + 74 * light));
                    const double edge = std::max(std::abs(z - axle) - .54, ax - 1.42);
                    if (edge > 0) c = std::fmod(x + z + 20, .24) < .12 ? Mix(Raw(10), kMain, .3 + .6 * light) : Raw(14);
                    for (double centre : {axle - .26, axle + .26}) {
                        const double u = (z - centre) / kRoller;
                        if (std::abs(u) < 1 && ax > .42 && ax < 1.24) {
                            c = 0;
                            cell.moving.push_back({at, float((60 + 150 * light) * (.25 + .75 * std::sqrt(1 - u * u))), float(-std::asin(u)), 9});
                        }
                    }
                }
            } else if (t == ty) { // ceiling
                c = Raw(14);
            } else {
                const double along = t == tx ? z : x, shade = std::exp(-(along * along) / 22) * (.45 + .55 * std::exp(-(y - 1.9) * (y - 1.9) / 1.6));
                const double panel = std::fmod(along + 40, .5);
                double v = 26 + 60 * shade;
                if (panel < .03) v *= .45;
                else v *= .86 + .14 * std::sin(panel * 88); // acoustic foam
                c = Raw(int(v));
                if (std::abs(y - .62) < .05) c = Mix(Raw(10), kMain, .2 + .7 * shade);
                if (y < .5) c = Raw(int(12 + 16 * shade));
                const double strip = std::abs(y - 2.3);
                if (strip < .04 && std::fmod(along + 40, 2.0) > .3) c = Rgb(255, 244, 224);
                else if (strip < .5) c = Mix(c, Rgb(255, 236, 200), .45 * std::exp(-strip * 6));
                if (t == tx) { // the extractor fan in the side wall
                    const double r = std::hypot(z - .5, y - 1.8) * 1.75;
                    if (r < 1.02) c = Raw(r > .95 ? 92 : 24);
                    if (r < .98 && std::abs(std::fmod(r, .19)) < .016) c = Raw(70); // the guard before the blades
                    else if (r < .92 && r > .2) cell.moving.push_back({at, float(58 * (.5 + .5 * shade)), float(std::atan2(y - 1.8, z - .5)), 7});
                    else if (r <= .2) c = Raw(80);
                }
            }
            // darker towards the edges of the picture
            const double ex = (i + .5) / V::kCarW * 2 - 1, ey = (j + .5) / V::kCarH * 2 - 1;
            cell.still[at] = Mix(c, Raw(6), .5 * std::pow(ex * ex + ey * ey, 1.5) / 2.8);
        }
    return cell;
}

void DrawCell(Canvas& c, const std::vector<double>& axles, double turn) {
    using V = DynoVisit;
    static std::vector<double> built;
    static Cell cell;
    if (built != axles) cell = BuildCell(axles), built = axles;
    for (int j = 0; j < V::kCarH; j++)
        std::copy_n(cell.still.begin() + ptrdiff_t(j) * V::kCarW, V::kCarW, c.px.begin() + ptrdiff_t(V::kCarY + j) * V::kWidth + V::kCarX);
    for (const auto& p : cell.moving) {
        const double wave = std::sin(double(p.angle) * double(p.spokes) + turn * double(p.spokes));
        const int v = int(double(p.light) * (.62 + .38 * std::clamp(wave * 3, -1.0, 1.0)));
        c.px[size_t(V::kCarY + int(p.at) / V::kCarW) * V::kWidth + size_t(V::kCarX + int(p.at) % V::kCarW)] = Raw(v);
    }
}

// ---------------------------------------------------------------- gauges

struct Dial {
    double cx, cy, r, low, high, step, small; // numbers every `step`, ticks every `small`
    const char* numbers;                      // printf format of a number
    double Angle(double v) const { return -130 + 260 * std::clamp((v - low) / (high - low), -.02, 1.02); }
};

void DrawDial(Canvas& c, const Dial& g, std::string_view label, std::vector<std::array<double, 2>> zones, std::vector<uint32_t> colours) {
    c.Arc(g.cx, g.cy, 0, g.r, -181, 181, Grey(50));
    c.Arc(g.cx, g.cy, g.r - 3, g.r, -181, 181, kText);
    for (size_t i = 0; i < zones.size(); i++) c.Arc(g.cx, g.cy, g.r - 10, g.r - 5, g.Angle(zones[i][0]), g.Angle(zones[i][1]), colours[i]);
    auto tick = [&](double v, double inner, uint32_t colour, double width) {
        const double a = g.Angle(v) / 57.29578, s = std::sin(a), k = -std::cos(a);
        c.Line(g.cx + s * (g.r - 6), g.cy + k * (g.r - 6), g.cx + s * inner, g.cy + k * inner, colour, width);
    };
    for (double v = g.low; v <= g.high + 1e-6; v += g.small) tick(v, g.r - 13, Grey(120), 1.5);
    for (double v = g.low; v <= g.high + 1e-6; v += g.step) {
        tick(v, g.r - 17, kText, 2.5);
        const double a = g.Angle(v) / 57.29578;
        c.Text(font::kSmall, int(g.cx + std::sin(a) * (g.r - 32)), int(g.cy - std::cos(a) * (g.r - 32)) - font::kSmall.height / 2, Format(g.numbers, v), kText, 1);
    }
    if (!label.empty()) c.Text(font::kSmall, int(g.cx), int(g.cy + 10), label, kDim, 1);
}

void DrawNeedle(Canvas& c, const Dial& g, double v) {
    const double a = g.Angle(v) / 57.29578, s = std::sin(a), k = -std::cos(a);
    c.Line(g.cx - s * g.r * .16, g.cy - k * g.r * .16, g.cx + s * (g.r - 14), g.cy + k * (g.r - 14), kTag, 4);
    c.Arc(g.cx, g.cy, 0, g.r * .1, -181, 181, kText);
}
// ---------------------------------------------------------------- writing the map into the computer

constexpr uint32_t kScreen = Rgb(70, 214, 130); // letters on a laptop

struct FlashStep { double from; const char* text; };
constexpr FlashStep kFlash[] = {{0, "Connecting to the ECU..."}, {.13, "Erasing the old map..."}, {.27, "Writing"}, {.78, "Verifying the checksum..."}, {.92, "Flash complete. Safe to start the engine."}};
int FlashPhase(double t) {
    int phase = 0;
    for (int i = 1; i < 5; i++) if (t >= kFlash[i].from) phase = i;
    return phase;
}

// `bytes` is what goes over the wire, `t` runs from 0 to 1.
void DrawScrew(Canvas& c, double x, double y, double r, double degrees, uint32_t metal, uint32_t slot) {
    const double a = degrees * 3.14159265 / 180, dx = std::cos(a) * r * .75, dy = std::sin(a) * r * .75;
    c.Arc(x, y, 0, r, -181, 181, metal), c.Line(x - dx, y - dy, x + dx, y + dy, slot, std::max(2.0, r / 5));
}

// Nothing to flash: a screwdriver turns the screw, then the lock nut holds it.
void DrawWrench(Canvas& c, const dyno::Parts& parts, double t) {
    constexpr int X = 340, Y = 170, W = 600, H = 340;
    for (auto& p : c.px) p = Mix(p, kText, .6);
    Panel(c, X, Y, W, H);
    c.Text(font::kMedium, X + 26, Y + 14, "Set the screws", kMain);
    const double turned = std::clamp(t / .6, 0.0, 1.0), locked = std::clamp((t - .65) / .25, 0.0, 1.0);
    const double wrist = turned * 4, angle = (std::floor(wrist) + std::min(1.0, (wrist - std::floor(wrist)) * 1.6)) * 80; // a turn, a new grip
    const double cx = X + W / 2, cy = Y + 170;
    const double nut = locked * 60 * 3.14159265 / 180;
    for (int i = 0; i < 6; i++) { // the lock nut
        const double a = nut + i * 1.0471976, b = a + 1.0471976;
        c.Line(cx + std::cos(a) * 82, cy + std::sin(a) * 82, cx + std::cos(b) * 82, cy + std::sin(b) * 82, Raw(120), 16);
    }
    DrawScrew(c, cx, cy, 58, angle - 60, Raw(170), Raw(40));
    c.Text(font::kSmall, X + W / 2, Y + 284, t >= .9 ? "Setup saved to the car." : locked > 0 ? "Lock nut tight." : parts.pump ? "Fuel screw and pump timing..." : "Mixture and distributor...", kText, 1);
    c.Box(X + 40, Y + H - 22, W - 80, 6, kLine), c.Box(X + 40, Y + H - 22, int((W - 80) * std::min(1.0, t / .9)), 6, kMain);
}

void DrawFlash(Canvas& c, const std::vector<uint8_t>& bytes, const std::string& file, double t) {
    const auto &small = font::kSmall, &medium = font::kMedium;
    constexpr int X = 190, Y = 132, W = 900, H = 430;
    for (auto& p : c.px) p = Mix(p, kText, .6);
    Panel(c, X, Y, W, H);
    c.Text(medium, X + 26, Y + 14, "Flash ECU", kMain);
    const int phase = FlashPhase(t);
    const auto part = [&](int i) { return std::clamp((t - kFlash[i].from) / ((i < 4 ? kFlash[i + 1].from : 1) - kFlash[i].from), 0.0, 1.0); };
    const double erased = part(1), written = part(2), checked = part(3);
    const bool blink = int(t * 60) % 2 == 0;

    // The laptop with the file: the bytes scroll as they leave.
    constexpr int lx = X + 36, ly = Y + 66, lw = 296, lh = 216;
    c.Round(lx, ly, lw, lh, 10, Raw(88)), c.Box(lx + 10, ly + 10, lw - 20, lh - 20, Rgb(8, 16, 12));
    c.Round(lx - 18, ly + lh + 2, lw + 36, 16, 7, Raw(110)), c.Box(lx + lw / 2 - 34, ly + lh + 2, 68, 5, Raw(70));
    c.Box(lx + 10, ly + 10, lw - 20, 26, Rgb(24, 60, 36)), c.Text(small, lx + 18, ly + 12, file, kWhite);
    constexpr int kAcross = 8, kLines = 6;
    const int total = int(bytes.size()), sent = int(written * total), line = std::max(0, sent / kAcross - 2);
    for (int r = 0; r < kLines; r++)
        for (int i = 0; i < kAcross; i++) {
            const int at = (line + r) * kAcross + i;
            if (at < total) c.Text(small, lx + 36 + i * 32, ly + 42 + r * 26, Format("%02X", int(bytes[size_t(at)])), at < sent ? Rgb(70, 110, 80) : at < sent + 3 && phase == 2 ? kWhite : kScreen, 1);
        }

    // The computer: a finned box, its plug, a lamp and the memory chip, one square for each block.
    constexpr int ex = X + 570, ey = Y + 66, ew = 294, eh = 234;
    c.Round(ex, ey, ew, eh, 12, Raw(120)), c.Round(ex + 5, ey + 5, ew - 10, eh - 10, 9, Raw(66));
    for (int i = 0; i < 9; i++) c.Box(ex + 22 + i * 29, ey + 10, 14, 24, Raw(90)), c.Box(ex + 22 + i * 29, ey + 10, 3, 24, Raw(128));
    c.Round(ex - 24, ey + 88, 34, 74, 6, Raw(40));
    for (int i = 0; i < 6; i++) c.Box(ex - 17, ey + 96 + i * 10, 16, 4, Rgb(190, 160, 80));
    constexpr int kWide = 16, kHigh = 8, kCells = kWide * kHigh, gx = ex + 31, gy = ey + 62;
    c.Box(gx - 9, gy - 9, kWide * 15 + 15, kHigh * 15 + 15, Raw(14));
    for (int i = 0; i < kCells; i++) {
        const double at = (i + .5) / kCells;
        uint32_t colour = Mix(kSteel, kBack, .35 + .3 * Noise(i, 7)); // the old map
        if (erased >= at) colour = Raw(34);
        if (written >= at) colour = written - at < .03 && phase == 2 ? kText : Mix(kMain, kBack, .3 * Noise(i, 3));
        if (checked >= at) colour = Mix(kGood, kBack, .3 * Noise(i, 3));
        c.Box(gx + i % kWide * 15, gy + i / kWide * 15, 12, 12, colour);
    }
    c.Text(small, ex + 22, ey + eh - 36, "ECU", kWhite);
    c.Arc(ex + ew - 34, ey + eh - 24, 0, 8, -181, 181, phase == 4 ? kGood : blink ? kMain : Raw(40));

    // The cable, and the blocks of the file on their way through it.
    constexpr double x0 = lx + lw + 4, y0 = ly + lh - 30, x1 = ex - 24, y1 = ey + 125;
    const auto wire = [&](double u) { // hangs a little between the two
        const double ease = u * u * (3 - 2 * u);
        return std::array<double, 2>{x0 + (x1 - x0) * u, y0 + (y1 - y0) * ease + 34 * std::sin(u * 3.14159265)};
    };
    for (int i = 0; i < 40; i++) {
        const auto a = wire(i / 40.), b = wire((i + 1) / 40.);
        c.Line(a[0], a[1], b[0], b[1], Raw(104), 9), c.Line(a[0], a[1] - 2, b[0], b[1] - 2, Raw(136), 2);
    }
    if (phase == 2)
        for (int i = 0; i < 6; i++) {
            const double u = std::fmod(t * 9 + i / 6., 1);
            const auto p = wire(u);
            c.Round(int(p[0]) - 11, int(p[1]) - 14, 22, 28, 4, kMain);
            for (int k = 0; k < 3; k++) c.Box(int(p[0]) - 6, int(p[1]) - 7 + k * 6, 12, 2, kWhite);
        }
    else if (phase < 4) { // questions out, answers back
        const double u = std::fmod(t * 14, 2);
        const auto p = wire(u < 1 ? u : 2 - u);
        c.Arc(p[0], p[1], 0, 9, -181, 181, phase == 3 ? kGood : kSteel);
    }

    const double all = phase == 4 ? 1 : std::clamp(t / kFlash[4].from, 0.0, 1.0);
    c.Text(small, X + 36, Y + 324, phase == 2 ? Format("Writing block %d of %d...  Do not switch off the ignition!", std::min(kCells, 1 + int(written * kCells)), kCells) : std::string(kFlash[phase].text), phase == 4 ? kGood : kText);
    c.Text(small, X + W - 36, Y + 324, Format("%.0f%%", all * 100), phase == 4 ? kGood : kText, 2);
    c.Box(X + 36, Y + 356, W - 72, 22, kLine), c.Box(X + 36, Y + 356, int((W - 72) * all), 22, phase == 4 ? kGood : kMain);
    c.Text(small, X + W - 36, Y + 390, "{A}skip", kDim, 2);
}

// ---------------------------------------------------------------- a base map from the server

constexpr FlashStep kLoad[] = {{0, "Connecting to the map server..."}, {.14, "Sending the parts list..."}, {.42, "The server looks for a map for these parts..."}, {.56, "Downloading"}, {.93, "Base map ready: safe, but weak."}};

void DrawDownload(Canvas& c, const std::vector<uint8_t>& bytes, const std::string& name, const std::vector<std::string>& parts, double t) {
    const auto &small = font::kSmall, &medium = font::kMedium;
    constexpr int X = 190, Y = 132, W = 900, H = 430;
    for (auto& p : c.px) p = Mix(p, kText, .6);
    Panel(c, X, Y, W, H);
    c.Text(medium, X + 26, Y + 14, "Load base map", kMain);
    int phase = 0;
    for (int i = 1; i < 5; i++) if (t >= kLoad[i].from) phase = i;
    const auto part = [&](int i) { return std::clamp((t - kLoad[i].from) / ((i < 4 ? kLoad[i + 1].from : 1) - kLoad[i].from), 0.0, 1.0); };
    const int tick = int(t * 90);

    // The server: a rack of drives, their lamps busy while it works.
    constexpr int sx = X + 44, sy = Y + 66, sw = 214, sh = 236;
    c.Round(sx, sy, sw, sh, 8, Raw(100)), c.Box(sx + 6, sy + 6, sw - 12, sh - 12, Raw(18));
    for (int i = 0; i < 6; i++) {
        const int y = sy + 14 + i * 35;
        c.Round(sx + 13, y, sw - 26, 29, 4, Raw(58));
        for (int k = 0; k < 9; k++) c.Box(sx + 22 + k * 11, y + 7, 6, 15, Raw(30));
        for (int k = 0; k < 4; k++) {
            const bool on = phase == 4 || (phase > 0 && Noise(tick / 3 + i * 7, k + 3) > (phase == 2 ? .3 : .6));
            c.Arc(sx + sw - 72 + k * 15, y + 14.5, 0, 4.5, -181, 181, on ? k == 3 && phase == 3 ? kMain : kGood : Raw(26));
        }
    }

    // The laptop: the parts it sends, then the map that comes.
    constexpr int lx = X + W - 44 - 330, ly = Y + 66, lw = 330, lh = 216;
    c.Round(lx, ly, lw, lh, 10, Raw(88)), c.Box(lx + 10, ly + 10, lw - 20, lh - 20, Rgb(8, 16, 12));
    c.Round(lx - 18, ly + lh + 2, lw + 36, 16, 7, Raw(110)), c.Box(lx + lw / 2 - 34, ly + lh + 2, 68, 5, Raw(70));
    c.Box(lx + 10, ly + 10, lw - 20, 26, Rgb(24, 60, 36)), c.Text(small, lx + 18, ly + 12, phase < 3 ? "Parts on the car" : name, kWhite);
    const double sent = part(1), come = part(3);
    if (phase < 3) {
        const int lines = std::min(int(parts.size()), 6);
        for (int i = 0; i < lines; i++) {
            const bool gone = sent >= (i + 1.) / lines;
            c.Text(small, lx + 24, ly + 42 + i * 26, parts[size_t(i)], gone ? kScreen : kWhite);
            if (gone) c.Text(small, lx + lw - 24, ly + 42 + i * 26, "OK", kScreen, 2);
        }
    } else {
        constexpr int kAcross = 9, kLines = 6;
        const int total = int(bytes.size()), here = int(come * total), line = std::max(0, here / kAcross - kLines + 1);
        for (int k = 0; k < kLines; k++)
            for (int i = 0; i < kAcross; i++)
                if (const int at = (line + k) * kAcross + i; at < here && at < total) c.Text(small, lx + 36 + i * 32, ly + 42 + k * 26, Format("%02X", int(bytes[size_t(at)])), at >= here - 3 && phase == 3 ? kWhite : kScreen, 1);
    }

    // The net between them: hops, and what travels over them.
    constexpr double x0 = sx + sw + 10, x1 = lx - 14, mid = Y + 184;
    const auto way = [&](double u) { return std::array<double, 2>{x0 + (x1 - x0) * u, mid - 46 * std::sin(u * 3.14159265)}; };
    for (int i = 0; i < 24; i++) { const auto a = way((i + .15) / 24), b = way((i + .7) / 24); c.Line(a[0], a[1], b[0], b[1], Raw(120), 3); }
    for (const double u : {.33, .67}) { const auto p = way(u); c.Arc(p[0], p[1], 0, 9, -181, 181, Raw(70)), c.Arc(p[0], p[1], 0, 5, -181, 181, phase ? kGood : Raw(40)); }
    const auto packet = [&](double u, uint32_t colour) { const auto p = way(u); c.Round(int(p[0]) - 10, int(p[1]) - 12, 20, 24, 4, colour); for (int k = 0; k < 3; k++) c.Box(int(p[0]) - 6, int(p[1]) - 6 + k * 5, 12, 2, kWhite); };
    if (phase == 1) for (int i = 0; i < 2; i++) packet(1 - std::fmod(t * 7 + i / 2., 1), kSteel);
    else if (phase == 3) for (int i = 0; i < 4; i++) packet(std::fmod(t * 7 + i / 4., 1), kMain);
    else if (phase == 0) { const double u = std::fmod(t * 14, 2); const auto p = way(u < 1 ? 1 - u : u - 1); c.Arc(p[0], p[1], 0, 8, -181, 181, kSteel); }

    const double all = phase == 4 ? 1 : std::clamp(t / kLoad[4].from, 0.0, 1.0);
    c.Text(small, X + 36, Y + 324, phase == 3 ? Format("Downloading %d of %d bytes...", int(come * double(bytes.size())), int(bytes.size())) : std::string(kLoad[phase].text), phase == 4 ? kGood : kText);
    c.Text(small, X + W - 36, Y + 324, Format("%.0f%%", all * 100), phase == 4 ? kGood : kText, 2);
    c.Box(X + 36, Y + 356, W - 72, 22, kLine), c.Box(X + 36, Y + 356, int((W - 72) * all), 22, phase == 4 ? kGood : kMain);
    c.Text(small, X + W - 36, Y + 390, "{A}skip", kDim, 2);
}
} // namespace

menu::MenuCarProjection DynoView(double scaleX, double scaleY) {
    using V = DynoVisit;
    MenuItem viewport; // the menus' 512 x 480 frame; on a 16:9 window it covers the page's columns 160..1120
    auto x = [&](double p) { return int16_t(std::lround(256 + (p - 640) * scaleX * 8 / 15)); };
    auto y = [&](double p) { return int16_t(std::lround(240 + (p - 360) * scaleY * 2 / 3)); };
    viewport.x0 = x(V::kCarX), viewport.x1 = x(V::kCarX + V::kCarW), viewport.y0 = y(V::kCarY), viewport.y1 = y(V::kCarY + V::kCarH);
    menu::MenuCarCamera camera;
    camera.pitch = 130, camera.yaw = V::kCarYaw;
    auto view = menu::MenuCarProject(viewport, camera, true);
    // The original's cars are 256 / 229 too wide on a 4:3 screen. That goes unseen until a wheel turns: an oval one seems to tumble.
    for (auto& v : view.rotation[0]) v = int16_t(std::lround(v * 229. / 256));
    return view;
}

std::vector<uint32_t> DynoVisit::Draw(int money, const DynoFrame& frame) const {
    Canvas c;
    const auto &small = font::kSmall, &medium = font::kMedium;
    const double reveal = frame.reveal;
    const bool pulling = reveal < 1, tables = screen_ == kList || screen_ == kTable;
    if (tables) DrawAdvanced(c, money, frame);
    else {

    DynoHeader(c, name_, money);

    std::vector<double> driven;
    for (size_t a = 0; a < 2; a++) if (Drives(a)) driven.push_back(axles_[a]);
    DrawCell(c, driven, frame.turn);
    if (frame.smoke) frame.smoke->Paint(c.px, kWidth, axles_[1] + .85);
    { // the state of the parts, above the car: green is enough for the tuner; and the lamp of the dash in a race
        const wear::Wear worn = wear::Of(config_);
        for (int y = kCarY; y < kCarY + 30; y++)
            for (int x = kCarX; x < kCarX + kCarW; x++) c.px[size_t(y * kWidth + x)] = Mix(c.px[size_t(y * kWidth + x)], kBack, .75);
        int x = kCarX + 14;
        const auto part = [&](const char* name, double wear) {
            const double healthy = 100 * (1 - wear) + 1e-6;
            c.Text(small, x, kCarY + 4, name, kText);
            const int wide = std::max(62, Canvas::Width(small, name) + 8);
            c.Text(small, x + wide, kCarY + 4, Format("%d%%", int(healthy)), healthy >= kTunerNeeds ? kGood : healthy >= 60 ? kWarn : kBad);
            x += wide + 62;
        };
        part("Engine", worn.engine);
        if (parts_.Turbo()) part("Turbo", worn.turbo);
        part("Clutch", worn.clutch);
        if (const int lamp = wear::Lamp(worn, parts_, Worn())) {
            c.Box(kCarX + kCarW - 156, kCarY + 3, 150, 24, lamp > 1 ? kBad : kMain);
            c.Text(small, kCarX + kCarW - 81, kCarY + 4, lamp > 1 ? "STOP ENGINE" : "CHECK ENGINE", kBack, 1);
        }
    }
    c.Frame(kCarX, kCarY, kCarW, kCarH, kMainDark, 2);

    // Graph.
    constexpr int kRightX = 670, kRightW = 570;
    Panel(c, kRightX, kCarY, kRightW, kCarH);
    const int gx = kRightX + 50, gy = kCarY + 38, gw = kRightW - 72, gh = 164;
    double top = 100;
    for (const auto* curve : {&run_.cold, &previous_.cold})
        for (const auto& p : *curve) top = std::max({top, gt2::PowerShown(p.power), gt2::TorqueShown(p.torqueNm)});
    top = std::ceil(top * 1.05 / 100) * 100;
    const double kFirst = 1500, kLast = std::max(7500.0, std::ceil(RevLimit() / 500.0) * 500 + (RevLimit() % 500 ? 0 : 500));
    auto X = [&](double rpm) { return gx + (rpm - kFirst) / (kLast - kFirst) * gw; };
    auto Y = [&](double v) { return gy + gh - v / top * gh; };
    for (int v = 0; v <= int(top); v += top > 500 ? 200 : 100) c.Box(gx, int(Y(v)), gw, 1, kLine), c.Text(small, gx - 8, int(Y(v)) - small.height / 2, std::to_string(v), kDim, 2);
    for (int rpm = 2000, step = kLast > 9500 ? 2000 : 1000; rpm < kLast; rpm += step) c.Text(small, int(X(rpm)), gy + gh + 4, std::to_string(rpm), kDim, 1);
    c.Text(small, gx, kCarY + 7, gt2::PowerWordUp(), kMain), c.Text(small, gx + 34, kCarY + 7, gt2::TorqueWord(), kSteel);
    const bool stale = !(dyno::Raced(map_, parts_) == pulled_);
    if (stale) c.Text(small, gx + gw, kCarY + 7, "Map changed: pull again", kWarn, 2);
    else if (hasPrevious_) c.Text(small, gx + gw, kCarY + 7, before_.empty() ? "Grey: previous pull" : before_, kDim, 2);
    auto plot = [&](const std::vector<DynoRun::Point>& curve, bool power, uint32_t colour, double width, double lastRpm, bool dashed = false) {
        for (size_t i = 1; i < curve.size() && curve[i].rpm <= std::min(kLast, lastRpm); i++)
            c.Line(X(curve[i - 1].rpm), Y(power ? gt2::PowerShown(curve[i - 1].power) : gt2::TorqueShown(curve[i - 1].torqueNm)), X(curve[i].rpm), Y(power ? gt2::PowerShown(curve[i].power) : gt2::TorqueShown(curve[i].torqueNm)), colour, width, dashed);
    };
    const double end = pulling ? frame.rpm : kLast;
    if (hasPrevious_) plot(previous_.cold, false, Grey(84), 2, kLast), plot(previous_.cold, true, Grey(118), 2, kLast);
    if (!pulling) plot(run_.hot, true, kBad, 2, kLast, true);
    if (run_.fixedCam.size() > 1) { // what the turning cam adds: the torque without it, and the gain between the two
        const uint32_t pale = Mix(kSteel, kText, .55);
        const auto at = [&](const std::vector<DynoRun::Point>& curve, double rpm) {
            size_t i = 1;
            while (i + 1 < curve.size() && curve[i].rpm < rpm) i++;
            const auto &a = curve[i - 1], &b = curve[i];
            return gt2::TorqueShown(a.torqueNm + (b.torqueNm - a.torqueNm) * (rpm - a.rpm) / (b.rpm - a.rpm));
        };
        for (int x = int(X(kFirst)); x <= int(X(std::min(end, kLast))); x++) {
            const double rpm = kFirst + (x - gx) * (kLast - kFirst) / gw;
            if (rpm > run_.cold.back().rpm) break; // nothing was measured past the limiter
            for (int y = int(Y(at(run_.cold, rpm))); y <= int(Y(at(run_.fixedCam, rpm))); y++) c.px[size_t(y * kWidth + x)] = Mix(c.px[size_t(y * kWidth + x)], kSteel, .45);
        }
        plot(run_.fixedCam, false, pale, 1.5, end, true);
        const int key = kCarY + 7 + small.height / 2;
        c.Line(gx + 76, key, gx + 100, key, pale, 1.5, true), c.Text(small, gx + 106, kCarY + 7, Format("Dashed: without %s", run_.camName), pale);
    }
    plot(run_.cold, false, kSteel, 3, end), plot(run_.cold, true, kMain, 3, end);
    if (const int cams = dyno::Changeover(parts_, pulled_); cams && cams < RevLimit() && end >= cams) {
        for (int y = gy; y < gy + gh; y += 8) c.Box(int(X(cams)), y, 1, 4, kDim);
        c.Text(small, int(X(cams)) - 5, gy + gh - small.height - 3, parts_.camName, kDim, 2);
    }
    const DynoLive live = Live(frame.rpm);
    const int infoY = kCarY + 230;
    if (pulling) {
        c.Box(int(X(std::clamp(frame.rpm, kFirst, kLast))), gy, 1, gh, kText);
        c.Text(medium, gx, infoY, Format("%.0f %s", gt2::PowerShown(live.power), gt2::PowerWordUp()), kMain), c.Text(medium, gx + 140, infoY, Format("%.0f %s", gt2::TorqueShown(live.torqueNm), gt2::TorqueWord()), kSteel);
    } else {
        c.Text(medium, kRightX + 16, infoY, Format("%.0f %s", gt2::PowerShown(run_.peakPower), gt2::PowerWordUp()), kMain);
        c.Text(small, kRightX + 116, infoY + 8, Format("at %d", run_.powerRpm), kDim);
        c.Text(medium, kRightX + 206, infoY, Format("%.0f %s", gt2::TorqueShown(run_.peakTorque), gt2::TorqueWord()), kSteel);
        c.Text(small, kRightX + 320, infoY + 8, Format("at %d", run_.torqueRpm), kDim);
        c.Text(medium, kRightX + kRightW - 16, infoY + 30, PotentialText(), kText, 2);
        if (map_.mode) c.Text(small, kRightX + kRightW - 16, infoY + 8, map_.mode == dyno::kEco ? "Eco map" : map_.mode == dyno::kAggressive ? "Aggressive map" : "Normal map", map_.mode == dyno::kAggressive ? kBad : kGood, 2);
        c.Text(small, kRightX + 16, infoY + 36, Format("After a few laps: %.0f %s", gt2::PowerShown(run_.hotPower), gt2::PowerWordUp()), run_.hotPower < run_.peakPower * .96 ? kBad : kDim);
    }

    if (!pulling) { // the parts that gave up in the last pull, by name, over the foot of the car's picture
        bool misfire = false, dry = false;
        for (const auto& z : run_.zones) misfire |= z.misfire > 1e-6, dry |= z.injectorDuty > 1;
        int x = kCarX + 6;
        const auto fault = [&](bool on, std::string_view text, uint32_t colour) {
            if (!on) return;
            c.Box(x, kCarY + kCarH - 28, 196, 24, colour), c.Text(small, x + 98, kCarY + kCarH - 27, text, kBack, 1), x += 203;
        };
        fault(dry, parts_.carburettor || parts_.diesel ? "FUEL PUMP MAXED" : "INJECTORS MAXED", kBad);
        fault(misfire, "COILS TOO WEAK", kMain);
        for (const auto& f : wear::FaultsOf(wear::Of(config_), parts_)) if (x < kCarX + kCarW - 196) fault(true, f.label, f.lamp > 1 ? kBad : kMain);
        fault(parts_.clutchNm > 0 && run_.peakTorque > parts_.clutchNm, "CLUTCH SLIPS", kMain);
    }

    // Maps and the last pull.
    constexpr int kLowY = 381, kLowH = 248;
    Panel(c, kCarX, kLowY, kCarW, kLowH);
    auto columnX = [](int i) { return kCarX + 186 + i * 94; };
    c.Text(small, kCarX + 14, kLowY + 4, "rpm", kDim);
    for (int i = 0; i < 5; i++) c.Text(small, columnX(i), kLowY + 4, std::to_string(parts_.ZoneRpm(i)), kDim, 1);
    static constexpr const char* kNames[] = {"Boost, bar", "Ignition, °", "Fuel, %", "Cams", "Rev limiter"};
    const bool tight = CamCells() > 0; // a row more in the same place
    const int kRow = tight ? 25 : 27, kInk = tight ? 0 : 1;
    for (int r = 0, line = 0; r <= kRevLimit; r++) {
        if (r == kCams && !tight) continue;
        const int y = kLowY + (tight ? 28 : 32) + line++ * (tight ? kRow : kRow + 1);
        c.Text(small, kCarX + 14, y + kInk, r == kCams ? CamName() + (parts_.camMode == dyno::kCamAngle ? ", °" : ", rpm") : parts_.pump && r == kIgnition ? "Pump timing, °" : parts_.pump && r == kFuel ? "Fuel screw, %" : parts_.Mechanical() && r == kBoost && parts_.Turbo() && !parts_.springOnly ? "MBC, bar" : parts_.diesel && r == kIgnition ? "Injection, °" : parts_.carburettor && r == kIgnition ? "Distributor, °" : parts_.carburettor && r == kFuel ? dyno::StockFuelling(parts_) ? "Mixture, %" : "Jets" : r == kBoost && gt2::psi ? "Boost, psi" : kNames[r], kText);
        for (int i = 0; i < (parts_.camMode ? 5 : 4) && r == kRevLimit; i++) { // the limiter's cells and what else the computer does
            const bool selected = row_ == r && column_ == i, off = (!parts_.computer && !parts_.pump) || (parts_.carburettor && i > 0) || (parts_.pump && (i == 1 || i == 2)) || (i == 3 && !dyno::AntilagFits(parts_) && !dyno::SmokeFits(parts_));
            static constexpr int kDieselX[] = {0, 94, 176, 296}, kDieselW[] = {88, 76, 114, 166}; // room for the longer name
            static constexpr int kVtecX[] = {0, 86, 163, 272, 360}, kVtecW[] = {82, 73, 105, 84, 102};
            const int x = columnX(0) - 43 + (parts_.camMode ? kVtecX[i] : parts_.diesel ? kDieselX[i] : i * 118), w = parts_.camMode ? kVtecW[i] : parts_.diesel ? kDieselW[i] : 108;
            static constexpr const char *kCut[] = {"Soft cut", "Hard cut"}, *kAntilag[] = {"ALS: off", "ALS: light", "ALS: rally"}, *kSmoke[] = {"Smoke map: off", "Smoke map: light", "Smoke map: strong"};
            const std::string v = i == 3 && parts_.pump ? std::string(map_.smoke == 0 ? "Smoke: none" : map_.smoke == 1 ? "Smoke: light" : "Smoke: heavy") : i == 4 ? std::string(std::string_view(parts_.camName).size() > 6 ? "Cams" : parts_.camName) + (map_.camOff ? " off" : " on") : i == 0 ? Format("%d rpm", RevLimit()) : i == 1 ? kCut[map_.hardCut] : i == 2 ? parts_.pump ? std::string("Pump") : parts_.diesel ? dyno::Overrun(map_) ? Format("Post-inj. %d", dyno::PostLevel(dyno::Overrun(map_))) : std::string("Post-inj. off") : dyno::Overrun(map_) ? Format("Overrun %d°", dyno::Overrun(map_)) : std::string("Overrun off") : parts_.diesel ? kSmoke[map_.smoke] : kAntilag[map_.antilag];
            c.Box(x, y, w, kRow - 2, selected ? kMain : kPanel);
            c.Text(small, x + w / 2, y + kInk, v, selected ? kBack : off ? Grey(100) : kText, 1);
        }
        if (parts_.pump ? r == kBoost || r == kIgnition || r == kFuel : parts_.carburettor && r == kBoost) { // one screw for the whole range, and the curve that comes out of it
            const bool selected = row_ == r, off = r == kBoost && (!parts_.Turbo() || parts_.springOnly);
            const int left = columnX(0) - 43;
            c.Box(left, y, columnX(4) + 43 - left, kRow - 2, selected ? kMain : kPanel);
            const uint32_t ink = selected ? kBack : off ? Grey(100) : kText;
            const auto& all = r == kBoost ? map_.boost10 : r == kIgnition ? map_.ignition : map_.fuel;
            for (size_t z = 0; z < 5; z++) c.Text(small, columnX(int(z)), y + kInk, r == kBoost ? Format("%.1f", all[z] / 10.0) : r == kFuel ? Format("%+d", all[z]) : std::to_string(all[z]), ink, 1);
            if (!off) DrawScrew(c, left + 13, y + (kRow - 2) / 2., 9, all[2] * (r == kFuel ? 9 : 18), selected ? kPanel : Grey(150), selected ? kMain : kBack);
            continue;
        }
        if (parts_.carburettor && (r == kIgnition || r == kFuel)) { // one setting for the whole range, or one of each jet
            const int left = columnX(0) - 43, width = columnX(4) + 43 - left, cells = r == kFuel && !dyno::StockFuelling(parts_) ? 2 : 1, w = (width - 8 * (cells - 1)) / cells;
            for (int i = 0; i < cells; i++) {
                const bool selected = row_ == r && column_ == i;
                const int x = left + i * (w + 8);
                const uint32_t ink = selected ? kBack : kText;
                c.Box(x, y, w, kRow - 2, selected ? kMain : kPanel);
                if (r == kIgnition) // the curve that comes out of it
                    for (int z = 0; z < 5; z++) c.Text(small, columnX(z), y + kInk, std::to_string(map_.ignition[size_t(z)]), ink, 1);
                else if (cells == 1) c.Text(small, x + w / 2, y + kInk, Format("%+.0f", map_.mainJet * dyno::kMainJetFuel * 100), ink, 1);
                else c.Text(small, x + w / 2, y + kInk, i ? Format("Air jet  %d", dyno::kAirJetSize + map_.airJet * dyno::kJetStep) : Format("Main jet  %d", dyno::kMainJetSize + map_.mainJet * dyno::kJetStep), ink, 1);
            }
            continue;
        }
        for (int i = 0; i < (r == kCams ? CamCells() : 0); i++) { // one speed, two of them, or an angle for each zone
            const bool selected = row_ == r && column_ == i, off = !parts_.computer || map_.camOff;
            const int left = columnX(0) - 43, cells = CamCells(), w = cells == dyno::kZones ? 86 : (columnX(4) + 43 - left - 8 * (cells - 1)) / cells, x = cells == dyno::kZones ? columnX(i) - 43 : left + i * (w + 8);
            const auto span = dyno::CamSpanOf(parts_, map_);
            const std::string v = parts_.camMode == dyno::kCamAngle ? std::to_string(dyno::CamAngle(parts_, map_, i)) : parts_.camMode == dyno::kCamLift ? map_.camOff ? std::string("never") : Format("Big cam from %d", dyno::Changeover(parts_, map_))
                                : i ? Format("back at %d", span.off) : Format("forward at %d", span.on);
            c.Box(x, y, w, kRow - 2, selected ? kMain : kPanel);
            c.Text(small, x + w / 2, y + kInk, v, selected ? kBack : off ? Grey(100) : kText, 1);
        }
        for (int i = 0; i < (r == kRevLimit || r == kCams ? 0 : 5); i++) {
            const bool selected = row_ == r && column_ == i, off = !parts_.computer || (r == kBoost && (!parts_.Turbo() || parts_.springOnly));
            const int w = 86, x = columnX(i) - 43;
            c.Box(x, y, w, kRow - 2, selected ? kMain : kPanel);
            const size_t k = size_t(i);
            const std::string v = r == kBoost ? Format("%.1f", gt2::BoostShown(map_.boost10[k] / 10.0)) : r == kIgnition ? std::to_string(map_.ignition[k])
                                  : Format("%+d", map_.fuel[k]);
            c.Text(small, x + w / 2, y + kInk, v, selected ? kBack : off ? Grey(100) : kText, 1);
        }
    }
    c.Box(kCarX + 14, kLowY + (tight ? 154 : 146), kCarW - 28, 1, kLine);
    static constexpr const char* kResults[] = {"AFR", "Knock, hot", "EGT", "Injectors, %"};
    for (int r = 0; r < 4; r++) {
        const int y = tight ? kLowY + 155 + r * 23 : kLowY + 149 + r * 24;
        c.Text(small, kCarX + 14, y, parts_.carburettor && r == 3 ? "Fuel flow, %" : pulled_.smoke && r == 0 ? "AFR, smoke" : r == 2 ? gt2::fahrenheit ? "EGT, °F" : "EGT, °C" : kResults[r], kText);
        for (int i = 0; i < 5; i++) {
            if (pulling && frame.rpm < parts_.ZoneRpm(i)) continue;
            const auto& z = run_.zones[size_t(i)];
            std::string v;
            uint32_t colour = kGood;
            if (r == 0) v = Format("%.1f", z.afr), colour = parts_.diesel ? pulled_.smoke && z.afr < dyno::kRichDiesel ? kWarn : z.afr < 15.4 ? kBad : z.afr < dyno::kRichDiesel || z.afr > dyno::kLeanDiesel ? kWarn : kGood : z.afr > 14 ? kBad : z.afr > dyno::kLeanAfr || z.afr < dyno::kRichAfr ? kWarn : kGood;
            else if (r == 1) v = z.knock <= dyno::kKnockShown ? "none" : z.knock < 2.5 ? "light" : "heavy", colour = z.knock <= dyno::kKnockShown ? kGood : z.knock < 2.5 ? kWarn : kBad;
            else if (r == 2) v = Format("%.0f", gt2::HeatShown(z.exhaustTemp)), colour = z.exhaustTemp > 980 ? kBad : z.exhaustTemp > dyno::kWarmExhaust ? kWarn : kGood;
            else v = Format("%.0f", std::min(100.0, z.injectorDuty * 100)), colour = z.injectorDuty > 1 ? kBad : z.injectorDuty > dyno::kBusyInjectors ? kWarn : kGood;
            c.Text(small, columnX(i), y, v, stale ? Grey(110) : colour, 1);
        }
    }

    // The gauges of a pull. The coach is on the Advanced pages only.
    {
    Panel(c, kRightX, kLowY, kRightW, kLowH);
    const double limit = RevLimit() / 1000.0;
    const double dialTop = limit <= 7.8 ? 8 : limit <= 9.8 ? 10 : std::ceil((limit + .2) / 2) * 2;
    const Dial rpm{kRightX + 128, kLowY + 124, 112, 0, dialTop, dialTop > 10 ? 2. : 1., .5, "%.0f"};
    const double most = dyno::BoostLimit10(parts_) > 20 ? 3. : 2.;
    const Dial boost = gt2::psi ? Dial{kRightX + 328, kLowY + 92, 74, 0, most * 15, most > 2 ? 15. : 10., most > 2 ? 3. : 2., "%.0f"} : Dial{kRightX + 328, kLowY + 92, 74, 0, most, .5, .1, "%.1f"};
    const Dial afr{kRightX + 486, kLowY + 92, 74, parts_.diesel ? 14. : 10., parts_.diesel ? 24. : 16., 2, parts_.diesel ? 1. : .5, "%.0f"};
    DrawDial(c, rpm, "rpm x1000", {{limit, dialTop}}, {kBad});
    DrawDial(c, boost, "", {{0, std::max(.01, gt2::BoostShown(dyno::BoostLimit10(parts_) / 10.0))}}, {kSteel});
    if (parts_.diesel) DrawDial(c, afr, "", {{14, 15.4}, {15.4, 16.5}, {16.5, 21}, {21, 24}}, {kBad, kWarn, kGood, kWarn});
    else DrawDial(c, afr, "", {{10, 11.4}, {11.4, 13.3}, {13.3, 14}, {14, 16}}, {kWarn, kGood, kWarn, kBad});
    c.Text(medium, int(rpm.cx), int(rpm.cy + 52), std::to_string(int(frame.rpm / 10) * 10), kText, 1);
    c.Text(small, int(boost.cx), int(boost.cy + 38), Format("%.1f %s", gt2::BoostShown(live.boost), gt2::BoostWord()), kText, 1);
    c.Text(small, int(afr.cx), int(afr.cy + 38), live.load ? Format("AFR %.1f", live.afr) : "AFR", kText, 1);
    DrawNeedle(c, rpm, frame.rpm / 1000), DrawNeedle(c, boost, gt2::BoostShown(live.boost)), DrawNeedle(c, afr, live.load ? live.afr : afr.low);
    auto lamp = [&](int x, std::string_view text, bool on, uint32_t colour) {
        c.Box(x, kLowY + 190, 140, 40, on ? colour : Grey(30));
        c.Text(small, x + 70, kLowY + 198, text, on ? kBack : Grey(90), 1);
    };
    lamp(kRightX + 258, "KNOCK", pulling && live.knock > dyno::kKnockShown, kBad);
    lamp(kRightX + 416, "REV LIMIT", Cutting(reveal) || (pulling && frame.rpm >= RevLimit() - 60), kMain);
    }

    if (!pulling && Remarks()) { // the tuner has something to say: his note lies over the gauges until the cursor moves
        const std::string tired = TiredParts(true);
        const int nx = kRightX + 14, ny = kLowY + 14, nw = kRightW - 28, nh = kLowH - 28;
        c.Box(nx + 6, ny + 6, nw, nh, Rgb(6, 6, 8)), c.Box(nx, ny, nw, nh, Rgb(236, 231, 212)), c.Box(nx, ny, 8, nh, kMain);
        c.Text(medium, nx + 28, ny + 12, tired.empty() ? "The tuner says" : "The tuner says no", Rgb(150, 54, 12));
        std::string_view rest = gt2::lang::Tr(quote_);
        int y = ny + 62;
        while (!rest.empty()) {
            size_t end = rest.size();
            while (end != std::string_view::npos && end > 0 && Canvas::Width(small, rest.substr(0, end)) > nw - 56) end = rest.rfind(' ', end - 1);
            if (end == std::string_view::npos || end == 0) end = rest.size();
            c.Text(small, nx + 28, y, rest.substr(0, end), Rgb(34, 30, 30)), y += small.height + 4;
            rest.remove_prefix(std::min(rest.size(), end + 1));
        }
        if (tired.empty() && !next_.empty()) c.Text(small, nx + 28, ny + nh - 36, next_, Rgb(150, 54, 12));
        if (tired.empty() && Dirty()) { // his part is over, the ECU is the player's
            const bool again = next_.starts_with("Not done yet");
            c.Text(small, nx + 28, ny + nh - 66, parts_.Mechanical() ? again ? "Done for today. Now save the setup." : "I'm finished. Now save the setup." : again ? "Done for today. Now flash your ECU." : "I'm finished. Ok, now flash your ECU.", kMain);
        }
        if (!tired.empty()) c.Text(small, nx + 28, ny + nh - 66, "Worn: " + tired, Rgb(180, 34, 22)), c.Text(small, nx + 28, ny + nh - 36, "He needs 80%. The Workshop mends it.", Rgb(92, 70, 48));
    }
    } // the simple page
    static constexpr const char* kModes[dyno::kModes] = {"Advanced", "Normal", "Eco", "Aggressive"};
    const std::string buttons[] = {"Pull", parts_.Mechanical() ? "Safe setup" : "Base map", tables ? std::string("Auto AFR") : "Tuner  $" + Thousands(TunerPrice()),
                                   parts_.Mechanical() ? std::string("One setup") : map_.sets ? std::string("Map: ") + kModes[map_.mode] : std::string("Maps: need an ECU"), Kept() ? parts_.Mechanical() ? "Setup saved" : "FLASHED" : parts_.Mechanical() ? "Save setup" : "Flash ECU", tables ? "Mode" : "History", "Exit"};
    for (int i = 0; i < kButtonCount; i++) {
        const bool selected = (tables ? OnButtons() : row_ == kButtons) && column_ == i;
        const int wide = i == kMaps ? 200 : i == kTuner ? 180 : 148, x = 40 + i * 160 + (i > kTuner ? 32 : 0) + (i > kMaps ? 52 : 0);
        Pill(c, x, 638, wide, 40, buttons[i], selected, (i == kSave && !Dirty() && (Flashed() || !map_.sets)) || (i == kTuner && !tables && (BaseFirst() || !TiredParts().empty())) || (i == kMaps && !dyno::ModesFit(parts_)),
             (i == kSave && !Kept() && (parts_.computer || parts_.Mechanical())) || (i == kBase && baseAsked_ && BaseFirst()));
    }
    const bool cellsOpen = screen_ == kTable && OpenTable() >= 0;
    const std::string hints = screen_ == kList ? OnButtons() ? "{A}confirm   {X}exit" : showDrive_ ? "{A}open   {Y}last pull   {Start} pull   {X}exit" : "{A}open   {Y}last drive   {Start} pull   {X}exit" : cellsOpen && live_ ? "{LB}{RB} change   {LT} smooth   {RT} to base   {Y}release   {X}list"
                             : cellsOpen ? "{LB}{RB} change   {LT} smooth   {RT} to base   {Y}live   {Start} pull   {X}list" : screen_ == kTable ? "{LB}{RB} change   {Start} pull   {X}list" : "{LB}{RB} change   {A}confirm   {X}exit";
    std::string said(gt2::lang::Tr(message_)); // as many of its sentences as the hints leave room for
    const int room = 1240 - Canvas::Width(small, hints) - 24 - 40;
    while (Canvas::Width(small, said) > room) {
        const size_t end = said.size() > 2 ? said.rfind(". ", said.size() - 3) : std::string::npos;
        if (end == std::string::npos) break;
        said.resize(end + 1);
    }
    if (cellsOpen && Canvas::Width(small, said) > room) said.clear(); // the hints of an open table are long
    c.Text(small, 40, 686, pulling ? "Pulling...   {A}skip" : cellsOpen && message_.empty() ? std::string("Hold {A}and move: mark cells") : said, kText);
    c.Text(small, 1240, 686, hints, kDim, 2);
    if (screen_ == kChooser) DrawChooser(c, money);
    if (frame.load >= 0) DrawDownload(c, FlashBytes(), FlashFile(), PartsList(), frame.load);
    else if (frame.flash >= 0 && parts_.Mechanical()) DrawWrench(c, parts_, frame.flash);
    else if (frame.flash >= 0) DrawFlash(c, FlashBytes(), FlashFile(), frame.flash);
    else if (c.cursor[0] >= 0) Cursor(c, c.cursor[0], c.cursor[1]);
    return std::move(c.px);
}

} // namespace gt2game

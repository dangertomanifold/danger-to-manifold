#include "gt2formats/translate.h"
#include "gt2formats/ui_colours.h"
#include "gt2formats/gt_menu_images.h"
#include "gt2formats/used_sign.h"
#include "gt2formats/body_sign.h"
#include "gt2formats/city_map.h"
#include "gt2formats/dollar_sign.h"
#include "gt2formats/dyno_sign.h"
#include "gt2formats/setup_sign.h"
#include "gt2formats/shop_signs.h"
#include "gt2formats/units.h"
#include "gt2formats/name_fit.h"
#include "gt2formats/png_reader.h"
#include "gt2formats/title_assets.h"
#include "gt2formats/town_maps.h"
#include "gt2formats/tuning_pages.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <iterator>
#include <fstream>
#include <filesystem>
#include <stdexcept>
#include <utility>

#include "gt2formats/hd_media.h"
#include "gt2formats/png_reader.h"
#include "gt2vfs/gtfs.h"
#include "gt2vfs/inflate.h"

namespace gt2 {
namespace {

uint16_t U16(std::span<const uint8_t> b, size_t o) {
    if (o + 2 > b.size()) throw std::runtime_error("menu picture: read beyond the end");
    return uint16_t(b[o] | (b[o + 1] << 8));
}
uint32_t U32(std::span<const uint8_t> b, size_t o) { return uint32_t(U16(b, o)) | (uint32_t(U16(b, o + 2)) << 16); }

// Overlay addresses (GT2.OVL member 4).
constexpr uint32_t kFontAGlyphs = 0x800513BCu, kFontAMetrics = 0x80052100u, kFontACount = 0x10B;
constexpr uint32_t kFontBGlyphs = 0x8005129Cu, kFontBMetrics = 0x80052040u, kFontBCount = 0x18;
constexpr uint32_t kMedalSprites = 0x80050978u;    // + (4 - result) * 12 (0x8001B9AC bit 19, licence tests)
constexpr uint32_t kLicenceLevelSprites = 0x800509B4u; // + level * 12 (type 0xCC)
constexpr uint32_t kLicenceNeedSprites = 0x800509FCu;  // + (requirement + 1) * 12 (bit 20)
constexpr uint32_t kBadgeSprite = 0x80050A50u;     // type 0 bit 18
constexpr uint32_t kTrophySprite = 0x80050A5Cu;    // bit 23, result 1
constexpr uint32_t kCursorFree = 0x80050924u, kCursorOnItem = 0x80050930u; // 0x8001EA24
constexpr uint32_t kGtStrings = 0x800242A8u;       // gzip data-gt.txd (0x80020C50)
constexpr uint32_t kGtStringsRam = 0x801C30C0u, kGtStringsSize = 0x88;
constexpr int kCursorStartX = 0x100, kCursorStartY = 0xFC; // 0x8001E22C
constexpr uint32_t kTextColour = 0x6E6E6E;

} // namespace

// ---------------------------------------------------------------- text

std::u16string MenuTextWriter::Widen(const std::string& s) {
    std::u16string w;
    for (char c : s) w.push_back(char16_t(uint8_t(c)));
    return w;
}

namespace {
constexpr char16_t kMarked = 0xE000; // + the mark << 8 + the letter
lang::Mark MarkOf(char16_t c) { return (c & 0xF800) == kMarked ? lang::Mark(c >> 8 & 7) : lang::Mark::kNone; }
}
std::u16string MenuTextWriter::Said(const std::string& s) {
    if (lang::Current() == lang::Language::kEnglish) return Widen(s);
    const std::string_view said = lang::TrAs("menu:", s);
    std::u16string w;
    for (size_t at = 0; at < said.size();) {
        const lang::Plain p = lang::Take(said, at);
        w.push_back(char16_t(uint8_t(p.letter) | (p.mark == lang::Mark::kNone ? 0 : kMarked | int(p.mark) << 8)));
    }
    return w;
}

std::string MenuThousands(uint32_t v) {
    const std::string digits = std::to_string(v);
    std::string out;
    int lead = int(digits.size() % 3);
    if (lead == 0) lead = 3;
    for (size_t i = 0; i < digits.size(); i++) {
        if (i != 0 && (int(i) - lead) % 3 == 0) out.push_back(',');
        out.push_back(digits[i]);
    }
    return out;
}

int MenuTextWriter::Index(const MenuFont& f, char16_t c, bool eightBit, bool second) {
    if (second) return f.map[size_t(c & 0xFF)];                             // 0x800B9108[c & 0xFF]
    if (eightBit) return f.Lookup(uint32_t(int32_t(int8_t(uint8_t(c))))); // 0x8001F2C8((short)(char)c)
    return f.Lookup(c);
}

int MenuTextWriter::Draw(const std::u16string& text, bool eightBit, bool secondFont, int x, int y, uint32_t colour) {
    const MenuFont& f = secondFont ? fonts_.b : fonts_.a;
    int width = 0;
    const auto dot = [&](int left, int top, int w, int h) { // the marks of the Polish letters: the font has none
        MenuPrim p;
        p.kind = MenuPrim::kTile;
        p.x[0] = int16_t(left), p.y[0] = int16_t(top), p.w = int16_t(w), p.h = int16_t(h);
        const uint32_t rgb = colour & 0xFFFFFF;
        p.colour[0] = rgb == 0x808080 ? 0xC0C0C0 : rgb;
        p.semi = (colour & 0x02000000u) != 0;
        out_.push_back(p);
    };
    for (char16_t c : text) {
        const lang::Mark mark = MarkOf(c);
        if (mark != lang::Mark::kNone) {
            c = c & 0xFF;
            const int middle = x + f.glyphs[size_t(Index(f, c, eightBit, secondFont))].advance / 2, top = y + (c >= 'a' ? 10 : 6);
            if (mark == lang::Mark::kAcute) dot(middle, top - 1, 2, 1), dot(middle - 1, top, 2, 1);
            if (mark == lang::Mark::kDot) dot(middle - 1, top - 1, 2, 2);
            if (mark == lang::Mark::kTail) dot(middle + 1, y + 22, 1, 2), dot(middle + 1, y + 24, 2, 1);
            if (mark == lang::Mark::kStroke) dot(middle - 1, y + 14, 3, 1), dot(middle - 2, y + 15, 2, 1);
        }
        const MenuFont::Glyph& gl = f.glyphs[size_t(Index(f, c, eightBit, secondFont))];
        MenuPrim p;
        p.kind = MenuPrim::kSprite;
        p.x[0] = int16_t(x + gl.dx);
        p.y[0] = int16_t(y + gl.dy);
        p.w = int16_t(gl.w);
        p.h = int16_t(gl.h);
        p.u = gl.u;
        p.v = gl.v;
        p.clut = gl.clut;
        p.tpage = uint16_t(gl.tpage | 0x40); // 0x8007DA44(ot, tpage | 0x40)
        p.colour[0] = colour & 0xFFFFFF;
        p.semi = (colour & 0x02000000u) != 0; // 0x80081478: command 0x64 ^ colour -> 0x66
        out_.push_back(p);
        x += gl.advance;
        width += gl.advance;
    }
    return width;
}

int MenuTextWriter::Width(const std::u16string& text, bool eightBit, bool secondFont) const {
    const MenuFont& f = secondFont ? fonts_.b : fonts_.a;
    int width = 0;
    for (char16_t c : text) width += f.glyphs[size_t(Index(f, MarkOf(c) == lang::Mark::kNone ? c : char16_t(c & 0xFF), eightBit, secondFont))].advance;
    return width;
}

int MenuTextWriter::Fitted(const std::u16string& source, bool second, int x, int y, int right, uint32_t colour) {
    constexpr float kNarrowest = .75f, kSmall = .62f, kSmallNarrowest = .54f; // of the letters' own size
    const float room = float(right - x);
    if (Width(source, false, second) <= room) return x + Draw(source, false, second, x, y, colour);
    const auto width = [&](const std::u16string& t) { return float(Width(t, false, second)); };
    // the best place to break: the longer line as short as it can be
    const auto broken = [&](const std::u16string& t) {
        std::array<std::u16string, 2> best{t, {}};
        for (size_t at = t.find(u' '); at != t.npos; at = t.find(u' ', at + 1)) {
            std::array<std::u16string, 2> now{t.substr(0, at), t.substr(at + 1)};
            if (std::max(width(now[0]), width(now[1])) < std::max(width(best[0]), width(best[1]))) best = std::move(now);
        }
        return best;
    };
    const std::u16string text = ShortName(source, [&](const std::u16string& t) {
        if (width(t) * kNarrowest <= room) return true;
        const auto lines = broken(t);
        return std::max(width(lines[0]), width(lines[1])) * kSmallNarrowest <= room;
    });
    float end = float(x);
    const auto line = [&](const std::u16string& t, float sx, float sy, float down) { // down: from the line's own foot
        const size_t first = out_.size();
        end = std::max(end, x + Draw(t, false, second, x, y, colour) * sx);
        for (size_t i = first; i < out_.size(); i++) {
            MenuPrim& p = out_[i];
            p.fit[0] = x + (p.x[0] - x) * sx, p.fit[1] = y + down + (p.y[0] - y) * sy, p.fit[2] = p.w * sx, p.fit[3] = p.h * sy;
        }
    };
    if (const float w = width(text); w * kNarrowest <= room) line(text, std::min(1.f, room / w), 1, 0);
    else {
        const auto lines = broken(text);
        const float sx = std::min(kSmall, room / std::max(width(lines[0]), width(lines[1])));
        line(lines[0], sx, kSmall, -9), line(lines[1], sx, kSmall, 3);
    }
    return int(std::ceil(end));
}

MenuPrim MenuCentredSprite(const MenuTableSprite& s, int cx, int cy, int extraX, int extraY) {
    MenuPrim p;
    p.kind = MenuPrim::kSprite;
    p.x[0] = int16_t(cx - (int16_t(s.w) >> 1) + extraX);
    p.y[0] = int16_t(cy - (int16_t(s.h) >> 1) + extraY);
    p.w = int16_t(s.w);
    p.h = int16_t(s.h);
    p.u = s.u;
    p.v = s.v;
    p.clut = s.clut;
    p.tpage = s.tpage;
    return p;
}

// ---------------------------------------------------------------- GTMP and tiles

GtmpPicture ParseGtmp(std::span<const uint8_t> e) {
    if (e.size() < GtmpPicture::kHeaderSize || std::memcmp(e.data(), "GTMP", 4) != 0) throw std::runtime_error("GTMP: bad magic or short entry");
    if ((e.size() - GtmpPicture::kHeaderSize) % 4096 != 0) throw std::runtime_error("GTMP: pixel data is not whole 4 KB chunks");
    GtmpPicture p;
    for (size_t i = 0; i < p.tiles.size(); i++) p.tiles[i] = U32(e, 4 + 4 * i);
    for (size_t i = 0; i < p.clut.size(); i++) p.clut[i] = U16(e, 0x1F84 + 2 * i);
    p.textureTiles = U32(e, 0x3F84);
    p.pixels.assign(e.begin() + GtmpPicture::kHeaderSize, e.end());
    return p;
}

MenuTile DecodeBackgroundTile(uint32_t w) {
    MenuTile t;
    t.y = int((w >> 8) & 0xFF) << 3;
    if (w & 0x80) { // 0x80021D30
        const uint32_t c = w >> 16;
        t.flat = true;
        t.x = int(w & 0x3F) << 4;
        t.r = uint8_t((c & 0x1F) << 3);
        t.g = uint8_t(((c >> 5) & 0x1F) << 3);
        t.b = uint8_t(((c >> 10) & 0x1F) << 3);
        return t;
    }
    const uint32_t hi = w >> 16; // 0x80021EB0
    t.x = int(w & 0xFF) << 4;
    t.tpage = uint16_t(((hi & 0x400) >> 6) | ((hi & 0x10) >> 3) | 0x8C);
    t.u = uint8_t((hi & 0xF) << 4);
    t.v = uint8_t((w >> 18) & 0xF8);
    t.clut = uint16_t((((w >> 28) & 1) << 4) | ((((w >> 28) & 0xE) | 0x3F0) << 5));
    return t;
}

MenuTile DecodePageTile(uint32_t w) {
    if (w & 0x80) return DecodeBackgroundTile(w); // same flat tile routine 0x80021D30
    MenuTile t; // 0x80021DE8
    t.x = int(w & 0xFF) << 4;
    t.y = int((w >> 8) & 0xFF) << 3;
    t.tpage = uint16_t(((w >> 20) & 1) | 0x1A);
    t.u = uint8_t(((w >> 16) & 0xF) << 4);
    t.v = uint8_t((w >> 18) & 0xF8);
    t.clut = uint16_t(((w >> 27) & 3) | 0x24 | ((((w >> 27) & 0x1C) | 0x3E0) << 4));
    return t;
}

// ---------------------------------------------------------------- VRAM

void MenuVram::Upload(int x, int y, int w, int h, std::span<const uint8_t> d) {
    if (d.size() < size_t(w) * h * 2) throw std::runtime_error("VRAM upload: not enough data");
    for (int row = 0; row < h; row++)
        for (int col = 0; col < w; col++)
            words_[size_t((y + row) & (kHeight - 1)) * kWidth + size_t((x + col) & (kWidth - 1))] = U16(d, (size_t(row) * w + col) * 2);
}

void MenuVram::UploadTimToPage(std::span<const uint8_t> tim, uint16_t tpage) {
    if (U32(tim, 0) != 0x10) throw std::runtime_error("TIM: bad magic");
    size_t block = 8;
    if (U32(tim, 4) & 8) block += U32(tim, 8); // skip the CLUT block
    const int w = U16(tim, block + 8), h = U16(tim, block + 10);
    Upload((tpage & 0xF) * 64, (tpage & 0x10) * 16, w, h, tim.subspan(block + 12));
}

uint16_t MenuVram::Sample(uint16_t tpage, uint16_t clut, uint8_t u, uint8_t v) const {
    const int pageX = (tpage & 0xF) * 64, pageY = ((tpage >> 4) & 1) * 256;
    const int clutX = (clut & 0x3F) * 16, clutY = (clut >> 6) & 0x1FF;
    switch ((tpage >> 7) & 3) {
    case 0: return Word(clutX + ((Word(pageX + u / 4, pageY + v) >> ((u & 3) * 4)) & 0xF), clutY);
    case 1: return Word(clutX + ((Word(pageX + u / 2, pageY + v) >> ((u & 1) * 8)) & 0xFF), clutY);
    default: return Word(pageX + u, pageY + v);
    }
}

// ---------------------------------------------------------------- fonts and table sprites

int MenuFont::Lookup(uint32_t code) const {
    if (code < 0x100) return map[code];
    if (!searchWide) return 0;
    // 0x8001F2C8, literally (binary search over the codes, at most 16 steps, 0 = not found).
    const int count = int(glyphs.size());
    int hi = count, sum = count, lo = 0, steps = 0;
    for (;;) {
        const int mid = sum >> 1;
        const uint32_t c = glyphs[size_t(mid)].code;
        if (c == code) return mid;
        int newLo = mid;
        if (code < c) {
            newLo = lo;
            hi = mid;
        }
        if (lo == mid) return 0;
        if (++steps > 15) return 0;
        sum = hi + newLo;
        lo = newLo;
    }
}

namespace {
MenuFont ReadFont(const GuestImage& ovl4, uint32_t glyphs, uint32_t metrics, uint32_t count, bool wide) {
    MenuFont f;
    f.searchWide = wide;
    for (uint32_t i = 0; i < count; i++) {
        MenuFont::Glyph g;
        g.code = ovl4.Get<uint16_t>(metrics + 8 * i);
        g.dx = ovl4.Get<int16_t>(metrics + 8 * i + 2);
        g.dy = ovl4.Get<int16_t>(metrics + 8 * i + 4);
        g.advance = ovl4.Get<int16_t>(metrics + 8 * i + 6);
        g.u = ovl4.Get<uint8_t>(glyphs + 12 * i);
        g.v = ovl4.Get<uint8_t>(glyphs + 12 * i + 1);
        g.clut = ovl4.Get<uint16_t>(glyphs + 12 * i + 2);
        g.w = ovl4.Get<uint16_t>(glyphs + 12 * i + 4);
        g.h = ovl4.Get<uint16_t>(glyphs + 12 * i + 6);
        g.tpage = ovl4.Get<uint16_t>(glyphs + 12 * i + 8);
        f.glyphs.push_back(g);
    }
    for (uint32_t i = 0; i < count; i++) // 0x8001F210
        if (f.glyphs[i].code < 0x100) f.map[f.glyphs[i].code] = int16_t(i);
    return f;
}
} // namespace

MenuFonts LoadMenuFonts(const GuestImage& input) {
    const auto ovl4=UiLayout(input);
    MenuFonts f;
    f.a = ReadFont(ovl4, kFontAGlyphs, kFontAMetrics, kFontACount, true);
    f.b = ReadFont(ovl4, kFontBGlyphs, kFontBMetrics, kFontBCount, false);
    return f;
}

MenuTableSprite ReadMenuTableSprite(const GuestImage& ovl4, uint32_t a) {
    MenuTableSprite s;
    s.u = ovl4.Get<uint8_t>(a);
    s.v = ovl4.Get<uint8_t>(a + 1);
    s.clut = ovl4.Get<uint16_t>(a + 2);
    s.w = ovl4.Get<uint16_t>(a + 4);
    s.h = ovl4.Get<uint16_t>(a + 6);
    s.tpage = ovl4.Get<uint16_t>(a + 8);
    return s;
}

// ---------------------------------------------------------------- canvas

void MenuCanvas::Fill(int x, int y, int w, int h, uint8_t r, uint8_t g, uint8_t b) {
    const uint16_t c = uint16_t((r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10));
    for (int j = std::max(0, y); j < std::min(kHeight, y + h); j++)
        for (int i = std::max(0, x); i < std::min(kWidth, x + w); i++) pixels_[size_t(j) * kWidth + size_t(i)] = c;
}

void MenuCanvas::Sprite(const MenuVram& vram, int x, int y, int w, int h, uint8_t u, uint8_t v, uint16_t tpage, uint16_t clut, uint32_t colour, bool semi) {
    const int mr = int(colour & 0xFF), mg = int((colour >> 8) & 0xFF), mb = int((colour >> 16) & 0xFF);
    const int mode = (tpage >> 5) & 3;
    for (int j = 0; j < h; j++) {
        const int py = y + j;
        if (py < 0 || py >= kHeight) continue;
        for (int i = 0; i < w; i++) {
            const int px = x + i;
            if (px < 0 || px >= kWidth) continue;
            const uint16_t t = vram.Sample(tpage, clut, uint8_t(u + i), uint8_t(v + j));
            if (t == 0) continue;
            int r = std::min(31, ((t & 31) * mr) >> 7), g = std::min(31, (((t >> 5) & 31) * mg) >> 7), b = std::min(31, (((t >> 10) & 31) * mb) >> 7);
            uint16_t& dst = pixels_[size_t(py) * kWidth + size_t(px)];
            if (semi && (t & 0x8000)) {
                const int br = dst & 31, bg = (dst >> 5) & 31, bb = (dst >> 10) & 31;
                auto mix = [mode](int back, int front) {
                    switch (mode) {
                    case 0: return (back + front) >> 1;
                    case 1: return std::min(31, back + front);
                    case 2: return std::max(0, back - front);
                    default: return std::min(31, back + (front >> 2));
                    }
                };
                r = mix(br, r);
                g = mix(bg, g);
                b = mix(bb, b);
            }
            dst = uint16_t(r | (g << 5) | (b << 10) | (t & 0x8000));
        }
    }
}

// One untextured pixel (8-bit colour) of a polygon, line or tile at (x, y) of the drawing area.
void MenuCanvas::Blend(int x, int y, int r, int g, int b, bool semi, int mode, bool dither) {
    if (x < 0 || x >= kWidth || y < 0 || y >= kHeight) return;
    uint16_t& dst = pixels_[size_t(y) * kWidth + size_t(x)];
    int c[3] = {r, g, b};
    const int back[3] = {dst & 31, (dst >> 5) & 31, (dst >> 10) & 31};
    if (rules == Rules::kInterpreter) { // src/machine/gpu.cpp PlotPixel: blend in 8 bits, background expanded by << 3
        for (int k = 0; k < 3; k++) {
            int v = c[k];
            if (semi) {
                const int bk = back[k] << 3;
                switch (mode) {
                case 0: v = (bk + v) / 2; break;
                case 1: v = bk + v; break;
                case 2: v = bk - v; break;
                default: v = bk + v / 4; break;
                }
            }
            c[k] = std::clamp(v, 0, 255) >> 3;
        }
        dst = uint16_t(c[0] | (c[1] << 5) | (c[2] << 10));
        return;
    }
    // PS1: the 8-bit colour plus the 4x4 dither offset (0 without dither), >> 3 and clamped to 0..31; the blend in
    // 5 bits per channel (mode 0 (B + F) / 2, 1 B + F, 2 B - F, 3 B + F / 4, saturated).
    static constexpr int kDither[4][4] = {{-4, 0, -3, 1}, {2, -2, 3, -1}, {-3, 1, -4, 0}, {3, -1, 2, -2}};
    const int d = dither ? kDither[y & 3][x & 3] : 0;
    for (int k = 0; k < 3; k++) {
        int f = std::clamp((c[k] + d) >> 3, 0, 31);
        if (semi) {
            switch (mode) {
            case 0: f = (back[k] + f) >> 1; break;
            case 1: f = std::min(31, back[k] + f); break;
            case 2: f = std::max(0, back[k] - f); break;
            default: f = std::min(31, back[k] + (f >> 2)); break;
            }
        }
        c[k] = f;
    }
    dst = uint16_t(c[0] | (c[1] << 5) | (c[2] << 10));
}

namespace {
struct RasterVertex {
    int x = 0, y = 0;
    int c[3] = {};  // 8-bit r, g, b
};
using RasterPlot = std::function<void(int x, int y, int r, int g, int b)>;

// PS1 GPU triangle (untextured). Coverage: the vertices sorted by y; the long edge v0 -> v2 and the short edges
// v0 -> v1 / v1 -> v2 walked in 32.32 fixed point (a vertex at x + 1 - 2^-21, steps (dx << 32) / dy rounded away
// from zero); a span covers [left >> 32, right >> 32) on each row from the top vertex's y (inclusive) to the bottom
// one's (exclusive). A part whose far end is the leftmost vertex is walked from that end upwards. Colours: per-pixel
// steps d/dx, d/dy in 12.12 fixed point (x 4096 / determinant, truncated) from the leftmost vertex (0.5 added),
// shifted to 8.24 and wrapped as unsigned 32-bit; the colour of a pixel = bits 24..31.
void RasterTrianglePs1(RasterVertex v0, RasterVertex v1, RasterVertex v2, bool gouraud, const RasterPlot& plot) {
    int origin; // the leftmost vertex (ties: the later one on the first comparison, as the hardware picks it)
    if (v1.x <= v0.x) origin = (v2.x <= v1.x) ? 2 : 1;
    else origin = (v2.x < v0.x) ? 2 : 0;
    RasterVertex v[3] = {v0, v1, v2};
    auto swap = [&](int i, int j) {
        std::swap(v[i], v[j]);
        if (origin == i) origin = j;
        else if (origin == j) origin = i;
    };
    if (v[2].y < v[1].y) swap(1, 2);
    if (v[1].y < v[0].y) swap(0, 1);
    if (v[2].y < v[1].y) swap(1, 2);
    if (v[0].y == v[2].y) return;
    if (v[2].y - v[0].y >= 512 || std::abs(v[2].x - v[0].x) >= 1024 || std::abs(v[2].x - v[1].x) >= 1024 || std::abs(v[1].x - v[0].x) >= 1024) return;
    const int det = (v[1].x - v[0].x) * (v[2].y - v[1].y) - (v[2].x - v[1].x) * (v[1].y - v[0].y);
    if (det == 0) return;

    auto fixedX = [](int x) { return (int64_t(x) << 32) + ((int64_t(1) << 32) - (int64_t(1) << 11)); };
    auto stepX = [](int dx, int dy) {
        int64_t n = int64_t(dx) * (int64_t(1) << 32);
        if (dx < 0) n -= dy - 1;
        else if (dx > 0) n += dy - 1;
        return n / dy;
    };
    const int64_t base = fixedX(v[0].x), baseStep = stepX(v[2].x - v[0].x, v[2].y - v[0].y);
    const int64_t upperStep = v[1].y == v[0].y ? 0 : stepX(v[1].x - v[0].x, v[1].y - v[0].y);
    const int64_t lowerStep = v[2].y == v[1].y ? 0 : stepX(v[2].x - v[1].x, v[2].y - v[1].y);
    const bool rightFacing = v[1].y == v[0].y ? v[1].x > v[0].x : upperStep > baseStep;

    uint32_t start[3], dx[3], dy[3];
    const RasterVertex& o = v[origin];
    for (int c = 0; c < 3; c++) {
        dx[c] = dy[c] = 0;
        if (gouraud) {
            const int ddx = (v[1].c[c] - v[0].c[c]) * (v[2].y - v[1].y) - (v[2].c[c] - v[1].c[c]) * (v[1].y - v[0].y);
            const int ddy = (v[1].x - v[0].x) * (v[2].c[c] - v[1].c[c]) - (v[2].x - v[1].x) * (v[1].c[c] - v[0].c[c]);
            dx[c] = uint32_t(ddx * 4096 / det) << 12;
            dy[c] = uint32_t(ddy * 4096 / det) << 12;
        }
        start[c] = ((uint32_t(o.c[c]) << 12) + 2048u) << 12;
        start[c] += dx[c] * uint32_t(-o.x); // modulo 2^32, as the hardware's registers wrap
        start[c] += dy[c] * uint32_t(-o.y);
    }
    auto span = [&](int y, int64_t left, int64_t right) {
        if (y < 0 || y >= MenuCanvas::kHeight) return;
        const int x0 = int(left >> 32), x1 = int(right >> 32);
        for (int x = std::max(x0, 0); x < std::min(x1, MenuCanvas::kWidth); x++) {
            int rgb[3];
            for (int c = 0; c < 3; c++) rgb[c] = int((start[c] + dy[c] * uint32_t(y) + dx[c] * uint32_t(x)) >> 24);
            plot(x, y, rgb[0], rgb[1], rgb[2]);
        }
    };
    // One part of the triangle between rows yFrom and yTo: the side edge from (sideX, yFrom), the long edge at row
    // yFrom; walked downwards (yFrom < yTo) or upwards from yFrom (yFrom > yTo, the rows below yFrom exclusive).
    auto part = [&](int yFrom, int yTo, int64_t side, int64_t sideStep, int64_t longEdge) {
        int64_t l = rightFacing ? longEdge : side, r = rightFacing ? side : longEdge;
        const int64_t ls = rightFacing ? baseStep : sideStep, rs = rightFacing ? sideStep : baseStep;
        if (yFrom > yTo) {
            for (int y = yFrom; y > yTo;) {
                y--;
                l -= ls;
                r -= rs;
                span(y, l, r);
            }
        } else {
            for (int y = yFrom; y < yTo; y++, l += ls, r += rs) span(y, l, r);
        }
    };
    const bool upperUp = origin != 0, lowerUp = origin == 2;
    auto upper = [&] {
        if (upperUp) part(v[1].y, v[0].y, fixedX(v[1].x), upperStep, base + int64_t(v[1].y - v[0].y) * baseStep);
        else part(v[0].y, v[1].y, fixedX(v[0].x), upperStep, base);
    };
    auto lower = [&] {
        if (lowerUp) part(v[2].y, v[1].y, fixedX(v[2].x), lowerStep, base + int64_t(v[2].y - v[0].y) * baseStep);
        else part(v[1].y, v[2].y, fixedX(v[1].x), lowerStep, base + int64_t(v[1].y - v[0].y) * baseStep);
    };
    if (upperUp) {
        lower();
        upper();
    } else {
        upper();
        lower();
    }
}

// The triangle of our interpreter's GPU (src/machine/gpu.cpp DrawTriangle, untextured), expression for expression:
// bounding box scan, edge functions with a top-left bias, colours = int of the floating-point barycentric sums.
void RasterTriangleInterpreter(RasterVertex v0, RasterVertex v1, RasterVertex v2, bool gouraud, const RasterPlot& plot) {
    int64_t area = int64_t(v1.x - v0.x) * (v2.y - v0.y) - int64_t(v1.y - v0.y) * (v2.x - v0.x);
    if (area == 0) return;
    if (area < 0) {
        std::swap(v1, v2);
        area = -area;
    }
    int minX = std::min({v0.x, v1.x, v2.x}), maxX = std::max({v0.x, v1.x, v2.x});
    int minY = std::min({v0.y, v1.y, v2.y}), maxY = std::max({v0.y, v1.y, v2.y});
    if (maxX - minX > 1023 || maxY - minY > 511) return;
    minX = std::max(minX, 0);
    maxX = std::min(maxX, MenuCanvas::kWidth - 1);
    minY = std::max(minY, 0);
    maxY = std::min(maxY, MenuCanvas::kHeight - 1);
    auto edge = [](const RasterVertex& a, const RasterVertex& b, int x, int y) { return int64_t(b.x - a.x) * (y - a.y) - int64_t(b.y - a.y) * (x - a.x); };
    auto bias = [](const RasterVertex& a, const RasterVertex& b) {
        const int ddx = b.x - a.x, ddy = b.y - a.y;
        return (ddy < 0 || (ddy == 0 && ddx > 0)) ? 0 : -1;
    };
    const int b0 = bias(v1, v2), b1 = bias(v2, v0), b2 = bias(v0, v1);
    const double inv = 1.0 / double(area);
    for (int y = minY; y <= maxY; y++)
        for (int x = minX; x <= maxX; x++) {
            const int64_t w0 = edge(v1, v2, x, y), w1 = edge(v2, v0, x, y), w2 = edge(v0, v1, x, y);
            if (w0 + b0 < 0 || w1 + b1 < 0 || w2 + b2 < 0) continue;
            const double l0 = double(w0) * inv, l1 = double(w1) * inv, l2 = double(w2) * inv;
            int rgb[3] = {v0.c[0], v0.c[1], v0.c[2]};
            if (gouraud)
                for (int c = 0; c < 3; c++) rgb[c] = int(l0 * v0.c[c] + l1 * v1.c[c] + l2 * v2.c[c]);
            plot(x, y, rgb[0], rgb[1], rgb[2]);
        }
}

// PS1 GPU line: the major axis stepped k = max(|dx|, |dy|) times in 32.32 fixed point (steps rounded away from
// zero), starting at the left end (x + 0.5 - 2^-22, y + 0.5, minus 2^-22 when y decreases); both ends drawn.
// Gouraud colours in 12.12 steps.
void RasterLinePs1(RasterVertex a, RasterVertex b, bool gouraud, const RasterPlot& plot) {
    const int adx = std::abs(b.x - a.x), ady = std::abs(b.y - a.y), k = std::max(adx, ady);
    if (adx >= 1024 || ady >= 512) return;
    if (a.x >= b.x && k > 0) std::swap(a, b);
    auto div = [](int64_t d, int n) { return (d * (int64_t(1) << 32) - (d < 0 ? n - 1 : 0) + (d > 0 ? n - 1 : 0)) / n; };
    const int64_t sx = k ? div(b.x - a.x, k) : 0, sy = k ? div(b.y - a.y, k) : 0;
    int64_t x = (int64_t(a.x) << 32) + (int64_t(1) << 31) - 1024;
    int64_t y = (int64_t(a.y) << 32) + (int64_t(1) << 31) - (sy < 0 ? 1024 : 0);
    int32_t c[3], sc[3];
    for (int i = 0; i < 3; i++) {
        c[i] = (a.c[i] << 12) | (1 << 11);
        sc[i] = (gouraud && k) ? ((b.c[i] - a.c[i]) * 4096) / k : 0;
    }
    for (int i = 0; i <= k; i++) {
        plot(int(x >> 32), int(y >> 32), gouraud ? (c[0] >> 12) & 0xFF : a.c[0], gouraud ? (c[1] >> 12) & 0xFF : a.c[1], gouraud ? (c[2] >> 12) & 0xFF : a.c[2]);
        x += sx;
        y += sy;
        for (int j = 0; j < 3; j++) c[j] += sc[j];
    }
}

// The line of our interpreter's GPU (src/machine/gpu.cpp DrawLine): floating-point steps rounded to nearest.
void RasterLineInterpreter(const RasterVertex& a, const RasterVertex& b, const RasterPlot& plot) {
    const int adx = std::abs(b.x - a.x), ady = std::abs(b.y - a.y), steps = std::max(adx, ady);
    if (adx > 1023 || ady > 511) return;
    for (int i = 0; i <= steps; i++) {
        const double t = steps ? double(i) / steps : 0.0;
        plot(int(std::lround(a.x + (b.x - a.x) * t)), int(std::lround(a.y + (b.y - a.y) * t)), int(a.c[0] + (b.c[0] - a.c[0]) * t),
             int(a.c[1] + (b.c[1] - a.c[1]) * t), int(a.c[2] + (b.c[2] - a.c[2]) * t));
    }
}

RasterVertex MakeVertex(const MenuPrim& p, int i, int colourIndex) {
    RasterVertex v;
    v.x = p.x[i];
    v.y = p.y[i];
    const uint32_t c = p.colour[colourIndex];
    v.c[0] = int(c & 0xFF);
    v.c[1] = int((c >> 8) & 0xFF);
    v.c[2] = int((c >> 16) & 0xFF);
    return v;
}
} // namespace

void MenuCanvas::Draw(const MenuVram& vram, const MenuPrim& p) {
    const int mode = (p.tpage >> 5) & 3;
    switch (p.kind) {
    case MenuPrim::kSprite:
        if (p.fit[2] > 0) { // made smaller: the texel under the middle of every pixel
            for (int y = int(std::ceil(p.fit[1] - .5f)); y + .5f < p.fit[1] + p.fit[3]; y++)
                for (int x = int(std::ceil(p.fit[0] - .5f)); x + .5f < p.fit[0] + p.fit[2]; x++)
                    Sprite(vram, x, y, 1, 1, uint8_t(p.u + int((x + .5f - p.fit[0]) * p.w / p.fit[2])), uint8_t(p.v + int((y + .5f - p.fit[1]) * p.h / p.fit[3])), p.tpage, p.clut, p.colour[0], p.semi);
            return;
        }
        Sprite(vram, p.x[0], p.y[0], p.w, p.h, p.u, p.v, p.tpage, p.clut, p.colour[0], p.semi); return;
    case MenuPrim::kTile: // flat rectangles are never dithered
        for (int j = 0; j < p.h; j++)
            for (int i = 0; i < p.w; i++)
                if (!p.Clipped(p.x[0] + i, p.y[0] + j))
                    Blend(p.x[0] + i, p.y[0] + j, int(p.colour[0] & 0xFF), int((p.colour[0] >> 8) & 0xFF), int((p.colour[0] >> 16) & 0xFF), p.semi, mode, false);
        return;
    case MenuPrim::kPolyF4:
    case MenuPrim::kPolyG4: { // two triangles v0 v1 v2 and v1 v2 v3; only shaded polygons are dithered
        const bool g = p.kind == MenuPrim::kPolyG4;
        const bool dither = p.dither && g;
        const RasterPlot plot = [&](int x, int y, int r, int gg, int b) {
            if (!p.Clipped(x, y)) Blend(x, y, r, gg, b, p.semi, mode, dither);
        };
        for (int t = 0; t < 2; t++) {
            const RasterVertex a = MakeVertex(p, t, g ? t : 0), b = MakeVertex(p, t + 1, g ? t + 1 : 0), c = MakeVertex(p, t + 2, g ? t + 2 : 0);
            if (rules == Rules::kInterpreter) RasterTriangleInterpreter(a, b, c, g, plot);
            else RasterTrianglePs1(a, b, c, g, plot);
        }
        return;
    }
    case MenuPrim::kLine: {
        const bool dither = p.dither && p.gouraud;
        const RasterPlot plot = [&](int x, int y, int r, int g, int b) {
            if (!p.Clipped(x, y)) Blend(x, y, r, g, b, p.semi, mode, dither);
        };
        const RasterVertex a = MakeVertex(p, 0, 0), b = MakeVertex(p, 1, p.gouraud ? 1 : 0);
        if (rules == Rules::kInterpreter) RasterLineInterpreter(a, b, plot);
        else RasterLinePs1(a, b, p.gouraud, plot);
        return;
    }
    case MenuPrim::kPolyFT4: { // triangles v0 v1 v2 and v1 v2 v3 as src/machine/gpu.cpp DrawTriangle (both rule sets)
        const int mr = int(p.colour[0] & 0xFF), mg = int((p.colour[0] >> 8) & 0xFF), mb = int((p.colour[0] >> 16) & 0xFF);
        for (int t = 0; t < 2; t++) {
            int i0 = t, i1 = t + 1, i2 = t + 2;
            int64_t area = int64_t(p.x[i1] - p.x[i0]) * (p.y[i2] - p.y[i0]) - int64_t(p.y[i1] - p.y[i0]) * (p.x[i2] - p.x[i0]);
            if (area == 0) continue;
            if (area < 0) {
                std::swap(i1, i2);
                area = -area;
            }
            const int xs[3] = {p.x[i0], p.x[i1], p.x[i2]}, ys[3] = {p.y[i0], p.y[i1], p.y[i2]};
            const int us[3] = {p.tu[i0], p.tu[i1], p.tu[i2]}, vs[3] = {p.tv[i0], p.tv[i1], p.tv[i2]};
            int minX = std::min({xs[0], xs[1], xs[2]}), maxX = std::max({xs[0], xs[1], xs[2]});
            int minY = std::min({ys[0], ys[1], ys[2]}), maxY = std::max({ys[0], ys[1], ys[2]});
            if (maxX - minX > 1023 || maxY - minY > 511) continue;
            minX = std::max(minX, 0), maxX = std::min(maxX, kWidth - 1), minY = std::max(minY, 0), maxY = std::min(maxY, kHeight - 1);
            auto edge = [&](int a, int b, int x, int y) { return int64_t(xs[b] - xs[a]) * (y - ys[a]) - int64_t(ys[b] - ys[a]) * (x - xs[a]); };
            auto bias = [&](int a, int b) {
                const int ddx = xs[b] - xs[a], ddy = ys[b] - ys[a];
                return (ddy < 0 || (ddy == 0 && ddx > 0)) ? 0 : -1;
            };
            const int b0 = bias(1, 2), b1 = bias(2, 0), b2 = bias(0, 1);
            const double inv = 1.0 / double(area);
            for (int y = minY; y <= maxY; y++)
                for (int x = minX; x <= maxX; x++) {
                    const int64_t w0 = edge(1, 2, x, y), w1 = edge(2, 0, x, y), w2 = edge(0, 1, x, y);
                    if (w0 + b0 < 0 || w1 + b1 < 0 || w2 + b2 < 0 || p.Clipped(x, y)) continue;
                    const double l0 = double(w0) * inv, l1 = double(w1) * inv, l2 = double(w2) * inv;
                    const int u = int(l0 * us[0] + l1 * us[1] + l2 * us[2] + 0.5), v = int(l0 * vs[0] + l1 * vs[1] + l2 * vs[2] + 0.5);
                    const uint16_t tex = vram.Sample(p.tpage, p.clut, uint8_t(u & 0xFF), uint8_t(v & 0xFF));
                    if (tex == 0) continue;
                    Blend(x, y, ((tex & 31) << 3) * mr / 128, (((tex >> 5) & 31) << 3) * mg / 128, (((tex >> 10) & 31) << 3) * mb / 128, p.semi && (tex & 0x8000),
                          mode, false);
                }
        }
        return;
    }
    }
}

std::vector<uint8_t> MenuCanvas::Rgba() const {
    std::vector<uint8_t> out(pixels_.size() * 4);
    for (size_t i = 0; i < pixels_.size(); i++) {
        const uint16_t c = pixels_[i];
        out[i * 4 + 0] = uint8_t((c & 31) << 3);
        out[i * 4 + 1] = uint8_t(((c >> 5) & 31) << 3);
        out[i * 4 + 2] = uint8_t(((c >> 10) & 31) << 3);
        out[i * 4 + 3] = 255;
    }
    return out;
}

// ---------------------------------------------------------------- assets

MenuAssets MenuAssets::Load(const DiscImage& disc, const GtfsVolume& vol, const std::string& language, const MenuPages* pages) {
    MenuAssets a;
    const auto original=LoadOverlayImage(disc,4);
    a.ovl4 = UiLayout(original);
    a.fonts = LoadMenuFonts(a.ovl4);
    a.commonIndex = ParseMenuPackIndex(vol.Read("gtmenu/commonpic.idx"));
    const GtfsEntry* dat = vol.Find("gtmenu/commonpic.dat");
    if (!dat) throw std::runtime_error("no gtmenu/commonpic.dat");
    a.commonDat = vol.ReadStored(*dat);
    if (pages)
        for (size_t i = 0; i < pages->Districts().size(); i++) a.districts[MenuPages::kDistrictPage + uint32_t(i)] = vol.Read(pages->Districts()[i].picture);
    // 0x80013CF8: VOL files 0x2C / 0x2D / 0x2E -> tpages 9 / 0x18 / 10 (0x80013B28 + 0x80013B60).
    a.cursorTim = vol.Read("arcade/gt_cursor.tim");
    a.itemsTim = vol.Read("arcade/gt_items.tim");
    a.fontTim = vol.Read("arcade/gtmode_font.tim");
    a.iconImage = vol.Read("gtmenu/" + language + "/iconimg.dat");
    // data-gt.txd: gzip inside the overlay; 0x80020C50 copies the block of the language byte (US = 1).
    // The member is followed by other data, so the deflate stream is inflated after its gzip header (flag 8: name).
    const std::vector<uint8_t> txd = InflateEmbeddedGzipNamed(original, "data-gt.txd");
    const size_t lang = kLanguageUsa;
    if (txd.size() < (lang + 1) * kGtStringsSize) throw std::runtime_error("data-gt.txd: too short");
    a.strings.assign(txd.begin() + ptrdiff_t(lang * kGtStringsSize), txd.begin() + ptrdiff_t((lang + 1) * kGtStringsSize));
    return a;
}

std::string MenuAssets::String(uint32_t address) const {
    if (address < kGtStringsRam || address >= kGtStringsRam + strings.size()) throw std::out_of_range("data-gt.txd address");
    std::string s;
    for (size_t i = address - kGtStringsRam; i < strings.size() && strings[i]; i++) s.push_back(char(strings[i]));
    return s;
}

GtmpPicture MenuAssets::Background(uint32_t entry) const {
    if (const auto ours = districts.find(entry); ours != districts.end()) return ParseGtmp(ours->second);
    if (entry >= commonIndex.Count()) throw std::out_of_range("commonpic entry");
    return ParseGtmp(MenuPackEntry(commonDat, commonIndex, entry, false));
}

// ---------------------------------------------------------------- our map

namespace city_map {
namespace {
void Painted(Image& p, ui::Picture kind, std::span<const ui::Region> regions = {}) { ui::Paint(p.rgba, p.width, p.height, kind, regions); }
#include "gt2formats/city_map_picture.inc"
#include "gt2formats/town_maps.inc"
#include "gt2formats/tuning_pages.inc"
#include "gt2formats/intercooler_page.inc"
#include "gt2formats/licence_pages.inc"
#include "gt2formats/home_pages.inc"
#include "gt2formats/polish_pictures.inc"
#include "gt2formats/two_players_sign.inc"
// True when the language is another one than at the last call with the same `seen`: the picture kept there has to be made again.
bool Turned(int& seen) {
    const int now = int(lang::Current());
    return std::exchange(seen, now) != now;
}
Image Decode(const uint64_t* words, size_t bytes, int width, int height) {
    const PngImage png = DecodePng({reinterpret_cast<const uint8_t*>(words), bytes});
    if (width && (png.width != width || png.height != height)) throw std::runtime_error("map picture: unexpected size");
    Image out{png.width, png.height, std::vector<uint32_t>(size_t(png.width) * size_t(png.height))};
    std::memcpy(out.rgba.data(), png.rgba.data(), png.rgba.size());
    if (lang::Current() == lang::Language::kPolish)
        for (const PolishPart& part : kPolishParts) {
            if (part.picture != words) continue;
            const PngImage p = DecodePng({reinterpret_cast<const uint8_t*>(part.words), part.bytes});
            if (part.x + p.width > out.width || part.y + p.height > out.height) throw std::runtime_error("map picture: a Polish part lies outside");
            for (int y = 0; y < p.height; y++) std::memcpy(&out.rgba[size_t(part.y + y) * size_t(out.width) + size_t(part.x)], &p.rgba[size_t(y) * size_t(p.width) * 4], size_t(p.width) * 4);
        }
    return out;
}
uint32_t Over(uint32_t below, int r, int g, int b, double a) {
    const int w = int(std::clamp(a, 0.0, 1.0) * 256);
    const auto mix = [&](int shift, int v) { return uint32_t((int(below >> shift & 255) * (256 - w) + v * w) >> 8) << shift; };
    return mix(0, r) | mix(8, g) | mix(16, b) | 0xFF000000u;
}
struct File { const uint64_t* words; size_t bytes; };
// A map in its own colours, and over it what another language or the second districts change (clear elsewhere).
Image MapOf(File base, File other, int width, int height) {
    Image map = Decode(base.words, base.bytes, width, height);
    if (!other.bytes) return map;
    const Image over = Decode(other.words, other.bytes, width, height);
    for (size_t i = 0; i < map.rgba.size(); i++)
        if (over.rgba[i] >> 24) map.rgba[i] = over.rgba[i];
    return map;
}
bool Polish() { return lang::Current() == lang::Language::kPolish; }
Image MainMap(bool districts) {
    const File other = Polish() ? districts ? File{kMapPlTwoPng, kMapPlTwoBytes} : File{kMapPlOnePng, kMapPlOneBytes} : districts ? File{} : File{kMapEnOnePng, kMapEnOneBytes};
    return MapOf({kMapPng, kMapBytes}, other, kWidth, kHeight);
}
// The sign of the split-screen race, over either map: a picture of its own, so that it can go again (kTwoPlayers).
void TwoPlayersSign(Image& map) {
    if (!TwoPlayers()) return;
    const auto& s = kTwoPlayersSigns[lang::Current() == lang::Language::kPolish];
    const PngImage p = DecodePng({reinterpret_cast<const uint8_t*>(s.words), s.bytes});
    for (int y = 0; y < p.height; y++)
        for (int x = 0; x < p.width; x++) {
            const uint8_t* q = &p.rgba[(size_t(y) * size_t(p.width) + size_t(x)) * 4];
            uint32_t& d = map.rgba[size_t(s.y + y) * size_t(map.width) + size_t(s.x + x)];
            if (q[3]) d = Over(d, q[0], q[1], q[2], q[3] / 255.0);
        }
}
// Puts the "$" over the "Cr" of our pictures' coins, `r` in radius. Their colour runs from the top to the bottom.
void Dollar(Image& p, int cx, int cy, double r) {
    const int w = int(r * .62), h = int(r * .6);
    for (int y = cy - h; y <= cy + h; y++) {
        uint32_t* row = &p.rgba[size_t(y) * size_t(p.width)];
        const uint32_t fill = row[cx - int(r * .72)];
        for (int x = cx - w; x <= cx + w; x++) row[x] = fill;
    }
    for (int y = int(cy - r); y <= int(cy + r); y++)
        for (int x = int(cx - r); x <= int(cx + r); x++)
            if (const double a = dollar::Ink(x - cx, y - cy, 1, r * 1.45, 0); a > 0) {
                uint32_t& at = p.rgba[size_t(y) * size_t(p.width) + size_t(x)];
                at = Over(at, 16, 17, 20, a);
            }
}
constexpr int kBarCoinX = 736, kBarCoinY = 1022; // in the bar of all the 1920 x 1080 pictures
void BarDollar(Image& p) { Dollar(p, kBarCoinX, kBarCoinY, 27); }
const Image& Town(size_t index) {
    static constexpr File kFiles[][2] = {{{kNorthPng, kNorthBytes}, {kNorthPlPng, kNorthPlBytes}},
                                         {{kNorth2Png, kNorth2Bytes}, {kNorth2PlPng, kNorth2PlBytes}},
                                         {{kSouthPng, kSouthBytes}, {kSouthPlPng, kSouthPlBytes}},
                                         {{kSouth2Png, kSouth2Bytes}, {kSouth2PlPng, kSouth2PlBytes}},
                                         {{kEastPng, kEastBytes}, {kEastPlPng, kEastPlBytes}},
                                         {{kEast2Png, kEast2Bytes}, {kEast2PlPng, kEast2PlBytes}},
                                         {{kWestPng, kWestBytes}, {kWestPlPng, kWestPlBytes}},
                                         {{kWest2Png, kWest2Bytes}, {kWest2PlPng, kWest2PlBytes}}};
    static_assert(std::size(kFiles) == std::size(town_map::kPages));
    static size_t shown = std::size(kFiles);
    static Image picture;
    static int spoken = -1;
    if (Turned(spoken) || index != shown) picture = MapOf(kFiles[index][0], Polish() ? kFiles[index][1] : File{}, town_map::kWidth, town_map::kHeight), BarDollar(picture), shown = index;
    return picture;
}
constexpr File kPhotos[tuning_page::kPages] = {{kPhoto0Png, kPhoto0Bytes}, {kPhoto1Png, kPhoto1Bytes}, {kPhoto2Png, kPhoto2Bytes}, {kPhoto3Png, kPhoto3Bytes}, {kPhoto4Png, kPhoto4Bytes},
                                             {kPhoto5Png, kPhoto5Bytes}, {kPhoto6Png, kPhoto6Bytes}, {kPhoto7Png, kPhoto7Bytes}, {kPhoto8Png, kPhoto8Bytes}};
// The photograph, the light around the chosen sign, the signs.
const Image& Tuning(int number) {
    using namespace tuning_page;
    static constexpr File kSigns[kPages] = {{kSigns0Png, kSigns0Bytes}, {kSigns1Png, kSigns1Bytes}, {kSigns2Png, kSigns2Bytes}, {kSigns3Png, kSigns3Bytes}, {kSigns4Png, kSigns4Bytes},
                                            {kSigns5Png, kSigns5Bytes}, {kSigns6Png, kSigns6Bytes}, {kSigns7Png, kSigns7Bytes}, {kSigns8Png, kSigns8Bytes}};
    static int shown = 0, loaded = -1;
    static Image photo, signs, picture;
    static int spoken = -1;
    if (Turned(spoken)) shown = 0, loaded = -1;
    if (number == shown) return picture;
    const int index = number % 100 - kFirstPicture, lit = number / 100 - 1;
    if (index != loaded)
        photo = Decode(kPhotos[index].words, kPhotos[index].bytes, tuning_page::kWidth, tuning_page::kHeight), signs = Decode(kSigns[index].words, kSigns[index].bytes, tuning_page::kWidth, tuning_page::kHeight), Painted(signs, ui::Picture::kDrawn), loaded = index;
    picture = photo;
    const ui::Colour bar = ui::Old() ? ui::Colour{242, 118, 0} : ui::kMain, glow = ui::Old() ? ui::Colour{255, 190, 60} : ui::Colour{120, 184, 255};
    if (lit >= 0 && lit < int(std::size(tuning_page::kPlaces))) {
        const Box& b = tuning_page::kPlaces[lit].box;
        constexpr int kGlow = 22;
        for (int y = std::max(0, b.y0 - kGlow); y < std::min(picture.height, b.y1 + kGlow); y++)
            for (int x = std::max(0, b.x0 - kGlow); x < std::min(picture.width, b.x1 + kGlow); x++) {
                uint32_t& d = picture.rgba[size_t(y) * size_t(picture.width) + size_t(x)];
                if (!b.radius) { // a bar that fades out to the right
                    if (x < b.x0 || x >= b.x1 || y < b.y0 || y >= b.y1) continue;
                    const double t = double(x - b.x0) / (b.x1 - b.x0), start = std::min(1.0, (x - b.x0 + 1) / 24.0);
                    d = Over(d, bar.r, bar.g, bar.b, (y < b.y0 + 3 || y >= b.y1 - 3 ? .95 : .5) * (1 - t) * start);
                    continue;
                }
                const double dx = std::max({b.x0 + b.radius - (x + .5), x + .5 - (b.x1 - b.radius), 0.0}), dy = std::max({b.y0 + b.radius - (y + .5), y + .5 - (b.y1 - b.radius), 0.0});
                const double away = std::hypot(dx, dy) - b.radius;
                if (away > 0) d = Over(d, glow.r, glow.g, glow.b, .85 * std::pow(std::clamp(1 - away / kGlow, 0.0, 1.0), 2));
            }
    }
    for (size_t i = 0; i < picture.rgba.size(); i++) {
        const uint32_t s = signs.rgba[i], a = s >> 24;
        if (a == 255) picture.rgba[i] = s;
        else if (a) picture.rgba[i] = Over(picture.rgba[i], int(s & 255), int(s >> 8 & 255), int(s >> 16 & 255), a / 255.0);
    }
    if (lit >= 0 && lit < int(std::size(tuning_page::kPlaces)) && tuning_page::kPlaces[lit].box.radius) { // its white edge, over the sign's dark one
        const Box& b = tuning_page::kPlaces[lit].box;
        for (int y = b.y0 - 7; y < b.y1 + 7; y++)
            for (int x = b.x0 - 7; x < b.x1 + 7; x++) {
                if (x < 0 || y < 0 || x >= picture.width || y >= picture.height) continue;
                const double dx = std::max({b.x0 + b.radius - (x + .5), x + .5 - (b.x1 - b.radius), 0.0}), dy = std::max({b.y0 + b.radius - (y + .5), y + .5 - (b.y1 - b.radius), 0.0});
                const double away = dx > 0 || dy > 0 ? std::hypot(dx, dy) - b.radius : -double(b.radius);
                uint32_t& d = picture.rgba[size_t(y) * size_t(picture.width) + size_t(x)];
                d = Over(d, 255, 255, 255, std::clamp(3.0 - std::abs(away - 2.5), 0.0, 1.0));
            }
    }
    BarDollar(picture), shown = number;
    return picture;
}
const Image& Licence(size_t index) {
    static_assert(std::size(kLicFiles) == std::size(licence_page::kPages));
    static size_t shown = std::size(kLicFiles);
    static Image picture;
    static int spoken = -1;
    if (Turned(spoken) || index != shown) picture = Decode(kLicFiles[index].first, kLicFiles[index].second, licence_page::kWidth, licence_page::kHeight), BarDollar(picture), shown = index;
    return picture;
}
const Image& Home(size_t index) {
    static_assert(std::size(kHomeFiles) == std::size(home_page::kPages));
    static size_t shown = std::size(kHomeFiles);
    static Image picture;
    static int spoken = -1;
    if (Turned(spoken) || index != shown) {
        picture = Decode(kHomeFiles[index].first, kHomeFiles[index].second, home_page::kWidth, home_page::kHeight);
        static constexpr ui::Region kMedals[] = {{1180, 680, 1300, 940, false}}, kStage[] = {{325, 370, 1600, 945, true}}; // the garage's dim frame
        const uint32_t page = home_page::kPages[index];
        Painted(picture, ui::Picture::kPhoto, page == home_page::kStatus ? std::span<const ui::Region>(kMedals) : page == 0x397 ? std::span<const ui::Region>(kStage) : std::span<const ui::Region>());
        BarDollar(picture), shown = index;
        if (home_page::kPages[index] == home_page::kStatus) Dollar(picture, 736, 402, 29), Dollar(picture, 734, 899, 25); // the prizes, the value of the cars
    }
    return picture;
}
} // namespace
const Image& Picture(int number) {
    if (const int page = number % 100 - tuning_page::kFirstPicture; page >= 0 && page < tuning_page::kPages) return Tuning(number);
    if (const int page = number - home_page::kFirstPicture; page >= 0 && page < int(std::size(kHomeFiles))) return Home(size_t(page));
    if (number >= licence_page::kFirstPicture) return Licence(size_t(number - licence_page::kFirstPicture));
    if (number >= 3) return Town(size_t(number - 3));
    static int shown = 0;
    static Image map;
    static int spoken = -1;
    if (Turned(spoken)) shown = 0;
    if (number = number == 2 ? 2 : 1; number != shown)
        map = MainMap(number == 2), TwoPlayersSign(map), shown = number;
    return map;
}
bool TwoPlayers() {
    static const bool off = [] { const char* v = std::getenv("GT2_NO_SPLIT"); return v && *v && *v != '0'; }();
    return kTwoPlayers && !off;
}
bool Old(bool cities) {
    static const std::string old = [] { const char* v = std::getenv("GT2_OLD_MAPS"); return std::string(v ? v : ""); }();
    return old == "1" || (cities && old == "cities");
}
} // namespace city_map

const std::vector<uint32_t>& tuning_page::Photograph(int department, int width, int height) {
    static std::vector<uint32_t> out;
    static int shown = -1;
    if (department == shown && out.size() == size_t(width) * size_t(height)) return out;
    const auto& file = city_map::kPhotos[std::clamp(department, 0, kPages - 2) + 1];
    const auto photo = department == kIntercoolers ? city_map::Decode(city_map::kIntercoolerPng, city_map::kIntercoolerBytes, kWidth, kHeight) : city_map::Decode(file.words, file.bytes, kWidth, kHeight);
    out.resize(size_t(width) * size_t(height)), shown = department;
    for (int y = 0; y < height; y++)
        for (int x = 0; x < width; x++) { // the mean of the texels it covers
            const int x0 = x * kWidth / width, x1 = std::max(x0 + 1, (x + 1) * kWidth / width), y0 = y * kHeight / height, y1 = std::max(y0 + 1, (y + 1) * kHeight / height);
            uint32_t sum = 0;
            for (int j = y0; j < y1; j++) for (int i = x0; i < x1; i++) sum += photo.rgba[size_t(j) * size_t(kWidth) + size_t(i)] & 255;
            out[size_t(y) * size_t(width) + size_t(x)] = sum / uint32_t((x1 - x0) * (y1 - y0)) * 0x010101u | 0xFF000000u;
        }
    return out;
}

bool licence_page::Old() {
    static const bool old = [] { const char* v = std::getenv("GT2_OLD_LICENSES"); return v && *v && *v != '0'; }();
    return old;
}

const city_map::Image& licence_page::Stamps() {
    static city_map::Image stamps;
    static int seen = -1;
    if (city_map::Turned(seen)) stamps = city_map::Decode(city_map::kLicStampsPng, city_map::kLicStampsBytes, 0, 0);
    return stamps;
}

bool home_page::Old() {
    static const bool old = [] { const char* v = std::getenv("GT2_OLD_HOME"); return v && *v && *v != '0'; }();
    return old;
}

const city_map::Image& home_page::Badges() {
    static city_map::Image badges;
    static int seen = -1;
    if (city_map::Turned(seen)) badges = city_map::Decode(city_map::kHomeBadgesPng, city_map::kHomeBadgesBytes, 0, 0);
    return badges;
}

// A sheet's part over a picture, by the part's alpha.
static void Lay(city_map::Image& out, int x0, int y0, const city_map::Image& sheet, int sx, int sy, int w, int h) {
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            const uint32_t c = sheet.rgba[size_t(sy + y) * size_t(sheet.width) + size_t(sx + x)], a = c >> 24;
            uint32_t& to = out.rgba[size_t(y0 + y) * size_t(out.width) + size_t(x0 + x)];
            uint32_t mixed = 0xFF000000u;
            for (int k = 0; k < 24; k += 8) mixed |= (((c >> k & 0xFF) * a + (to >> k & 0xFF) * (255 - a) + 127) / 255) << k;
            to = mixed;
        }
}

const city_map::Image& MenuFrame::Picture() const {
    if (board) return *board;
    namespace lp = licence_page;
    namespace hp = home_page;
    const city_map::Image& base = city_map::Picture(cityMap);
    if (cityMap >= hp::kFirstPicture && cityMap < hp::kFirstPicture + int(std::size(hp::kPages)) && hp::kPages[cityMap - hp::kFirstPicture] == hp::kStatus) {
        static city_map::Image status;
        status = base;
        int level = 0; // the highest licence held (0x800191C4), 6 = none
        while (level < 6 && !lp::Held(licences, level)) level++;
        Lay(status, hp::kBadgeX, hp::kBadgeY, hp::Badges(), level * hp::kBadgeW, 0, hp::kBadgeW, hp::kBadgeH);
        return status;
    }
    if (cityMap < lp::kFirstPicture || cityMap >= lp::kFirstPicture + int(std::size(lp::kPages))) return base;
    const city_map::Image& stamps = lp::Stamps();
    static city_map::Image out;
    out = base;
    for (const lp::Spot& s : lp::kSpots) {
        if (s.page != lp::kPages[cityMap - lp::kFirstPicture]) continue;
        const int result = s.test >= 0 ? licences[size_t(s.licence)][size_t(s.test)] : 0;
        int stamp = -1;
        switch (s.kind) {
        case lp::kMedal: stamp = result - 1; break;
        case lp::kDot: stamp = result ? 3 + result : -1; break;
        case lp::kPassed: stamp = lp::Held(licences, s.licence) ? 8 : -1; break;
        case lp::kSuper: stamp = lp::Held(licences, s.licence) ? 9 : 10; break;
        }
        if (stamp < 0) continue;
        const lp::Stamp& from = lp::kStamps[stamp];
        Lay(out, s.x - from.w / 2, s.y - from.h / 2, stamps, from.x, from.y, from.w, from.h);
    }
    return out;
}

// ---------------------------------------------------------------- page renderer

void ComposeMenuVram(const MenuAssets& assets, const MenuPage& page, MenuVram& vram, int* backgroundRows, int* pageRows) {
    vram.UploadTimToPage(assets.cursorTim, 9);
    vram.UploadTimToPage(assets.itemsTim, 0x18);
    vram.UploadTimToPage(assets.fontTim, 10);
    vram.Upload(704, 0, 64, 256, assets.iconImage);
    ComposeMenuPictures(assets, page, vram, backgroundRows, pageRows);
}

void PaintMenuVram(const MenuAssets& assets, MenuVram& vram) {
    const auto repaint = [&](int x, int y, int count, const auto& colour) {
        std::vector<uint8_t> row;
        for (int i = 0; i < count; i++) {
            const uint16_t w = vram.Word(x + i, y);
            const uint32_t c = colour(uint32_t(w & 31) << 3 | uint32_t(w >> 5 & 31) << 11 | uint32_t(w >> 10 & 31) << 19);
            const uint16_t n = uint16_t((w & 0x8000) | (c >> 3 & 31) | (c >> 11 & 31) << 5 | (c >> 19 & 31) << 10);
            row.push_back(uint8_t(n)), row.push_back(uint8_t(n >> 8));
        }
        vram.Upload(x, y, count, 1, row);
    };
    // The arrow: white on something to choose, grey on nothing.
    for (const uint32_t at : {kCursorFree, kCursorOnItem}) {
        const MenuTableSprite s = ReadMenuTableSprite(assets.ovl4, at);
        repaint((s.clut & 63) * 16, s.clut >> 6, (s.tpage >> 7 & 3) == 1 ? 256 : 16, [&](uint32_t c) {
            const ui::Hue h = ui::HueOf(c);
            if (h.s < .3f) return c;
            return uint32_t(std::lround(h.v * (at == kCursorOnItem ? 255 : 150))) * 0x10101u;
        });
    }
    // The signs of the pages drawn from the disc: the palettes of their two pictures. Only the orange and the red-orange of the signs, not the makes' yellows and reds.
    const auto sign = [](uint32_t c) {
        const ui::Hue h = ui::HueOf(c);
        if (h.s < .8f || h.v < .2f) return c;
        return h.h >= 28 && h.h < 43 ? ui::Toned(c, h, ui::kMain) : h.h >= 10 && h.h < 24 ? ui::Toned(c, h, ui::kKey) : c;
    };
    for (int y = 0; y < 8; y++) repaint(0, 504 + y, 512, sign), repaint(576, 248 + y, 64, sign);
    for (int y = 251; y < 256; y++) repaint(704, y, 64, sign); // the last rows of iconimg.dat are the palettes of the small icons
    for (uint32_t i = 0; i < 5; i++) { // FF, FR, MR, RR, 4WD: the car with its driven wheels in red
        const MenuTableSprite d = ReadMenuTableSprite(assets.ovl4, kDriveSprites + i * 12);
        repaint((d.clut & 63) * 16, d.clut >> 6, (d.tpage >> 7 & 3) == 1 ? 256 : 16, sign);
    }
}

void ComposeMenuPictures(const MenuAssets& assets, const MenuPage& page, MenuVram& vram, int* backgroundRows, int* pageRows) {
    const GtmpPicture bg = assets.Background(page.picture);
    std::vector<uint8_t> clutBytes(bg.clut.size() * 2);
    std::memcpy(clutBytes.data(), bg.clut.data(), clutBytes.size());
    vram.Upload(0, 504, 512, 8, clutBytes);
    vram.Upload(768, 0, 256, bg.Rows(), bg.pixels);
    std::vector<uint8_t> pageClut(page.own.clut.size() * 2);
    std::memcpy(pageClut.data(), page.own.clut.data(), pageClut.size());
    vram.Upload(576, 248, 64, 8, pageClut);
    vram.Upload(640, 256, 128, page.own.Rows(), page.own.pixels);
    if (backgroundRows) *backgroundRows = bg.Rows();
    if (pageRows) *pageRows = page.own.Rows();
    if (page.signRow) UploadSignRow(assets, page, vram);
}

static void DollarCoin(const dollar::Coin& c, std::vector<MenuPrim>& list) {
    for (int y = int(c.y - c.ry); y <= int(c.y + c.ry); y++) {
        const auto colour = [&](int x) -> int64_t { // -1 = outside
            const double dx = (x + .5 - c.x) / c.rx, dy = (y + .5 - c.y) / c.ry;
            if (dx * dx + dy * dy > 1) return -1;
            const int a = int(std::lround(dollar::Ink(x + .5 - c.x, y + .5 - c.y, 1, c.height, .16) * 8)); // a few steps, so that a row is a few rectangles
            const auto mix = [&](int shift) { return (int64_t(c.fill >> shift & 255) * (8 - a) + int64_t(c.ink >> shift & 255) * a) / 8 << shift; };
            return mix(0) | mix(8) | mix(16);
        };
        const int right = int(c.x + c.rx) + 1;
        for (int x = int(c.x - c.rx), end = 0; x <= right; x = end) {
            const int64_t v = colour(x);
            for (end = x + 1; end <= right && colour(end) == v;) end++;
            if (v < 0) continue;
            MenuPrim p;
            p.kind = MenuPrim::kTile;
            p.x[0] = int16_t(x), p.y[0] = int16_t(y), p.w = int16_t(end - x), p.h = 1;
            p.colour[0] = uint32_t(v);
            list.push_back(p);
        }
    }
}

// What the disc draws a page from, for our own picture of it (disc_pages.h).
static baked_page::Photo DiscPhoto(const MenuAssets& assets, const MenuPage& page) {
    baked_page::Photo photo;
    auto kept = std::make_unique<MenuVram>();
    MenuVram& vram = *kept;
    ComposeMenuVram(assets, page, vram);
    const auto drawn = [&](bool own, uint32_t under) {
        auto canvas = std::make_unique<MenuCanvas>();
        canvas->Fill(0, 0, MenuCanvas::kWidth, MenuCanvas::kHeight, uint8_t(under), uint8_t(under >> 8), uint8_t(under >> 16));
        const auto put = [&](const MenuTile& t) {
            if (t.flat) { if (!own || t.r || t.g || t.b) canvas->Fill(t.x, t.y, 16, 8, t.r, t.g, t.b); }
            else canvas->Sprite(vram, t.x, t.y, 16, 8, t.u, t.v, t.tpage, t.clut);
        };
        if (!own) for (uint32_t w : assets.Background(page.picture).tiles) put(DecodeBackgroundTile(w));
        else for (uint32_t w : page.own.tiles) if (const MenuTile t = DecodePageTile(w); t.y >= 88) put(t); // under the old row of signs
        const auto bytes = canvas->Rgba();
        std::vector<uint32_t> px(bytes.size() / 4);
        std::memcpy(px.data(), bytes.data(), bytes.size());
        return px;
    };
    photo.back = drawn(false, 0);
    // The page's own tiles: what comes out the same over two different grounds.
    photo.own = drawn(true, 0);
    const auto other = drawn(true, 0xFFFFFF);
    for (size_t i = 0; i < photo.own.size(); i++) photo.own[i] = photo.own[i] == other[i] ? photo.own[i] | 0xFF000000u : 0;
    if (const std::string path = hd::Asset("gt-background-" + std::to_string(page.picture) + ".png"); !path.empty()) try {
        std::ifstream in(std::filesystem::path(path), std::ios::binary);
        const std::vector<uint8_t> file((std::istreambuf_iterator<char>(in)), {});
        const auto png = DecodePng(file);
        photo.sharpW = int(png.width), photo.sharpH = int(png.height), photo.sharp.resize(png.rgba.size() / 4);
        std::memcpy(photo.sharp.data(), png.rgba.data(), png.rgba.size());
    } catch (const std::exception&) { photo.sharp.clear(); } // the disc's own will do
    return photo;
}

MenuFrame BuildMenuFrame(const MenuAssets& assets, const MenuPage& page, const MenuRenderState& state) {
    using namespace menu_item_flag;
    MenuFrame out;
    out.clearBehind = page.ClearsBehind();
    std::vector<MenuPrim>& list = out.prims;
    auto tile = [&](const MenuTile& t) {
        MenuPrim p;
        p.x[0] = int16_t(t.x);
        p.y[0] = int16_t(t.y);
        p.w = 16;
        p.h = 8;
        if (t.flat) {
            if (page.ClearsBehind() && t.r == 0 && t.g == 0 && t.b == 0) return;
            p.kind = MenuPrim::kTile;
            p.colour[0] = uint32_t(t.r) | (uint32_t(t.g) << 8) | (uint32_t(t.b) << 16);
        } else {
            p.kind = MenuPrim::kSprite;
            p.u = t.u;
            p.v = t.v;
            p.tpage = t.tpage;
            p.clut = t.clut;
        }
        list.push_back(p);
    };
    const bool drawn = !page.cityMap && !page.townMap && !page.tunePicture && !page.licencePage && !page.homePage && !page.raceBoard && !page.baked && !state.ownPicture; // else our picture has all of it
    if (page.cityMap) out.cityMap = page.cityMap;
    if (page.townMap) out.cityMap = page.townMap;
    if (page.tunePicture) {
        out.cityMap = page.tunePicture;
        if (state.cursorItem >= 0 && size_t(state.cursorItem) < page.items.size()) {
            const MenuItem& at = page.items[size_t(state.cursorItem)];
            for (size_t i = 0; i < std::size(tuning_page::kPlaces); i++)
                if (const auto& p = tuning_page::kPlaces[i]; p.page == page.id && p.x0 == at.x0 && p.y0 == at.y0) out.cityMap += 100 * int(i + 1);
        }
    }
    if (page.homePage) out.cityMap = page.homePage;
    if (page.baked) out.cityMap = baked_page::kNumber + int(page.id), out.board = &page.baked->Picture(page.id, [&] { return DiscPhoto(assets, page); });
    if (page.licencePage) out.cityMap = page.licencePage;
    if (page.licencePage || (page.homePage && page.id == home_page::kStatus)) {
        for (size_t l = 0; l < state.licences.size(); l++)
            for (size_t t = 0; t < state.licences[l].size(); t++) out.licences[l][t] = std::min<uint8_t>(state.licences[l][t], 4);
    }
    if (drawn)
        for (uint32_t w : assets.Background(page.picture).tiles) tile(DecodeBackgroundTile(w)); // 0x80021F88
    out.backgroundId = int(page.picture);
    out.backgroundPrims = list.size();
    const bool dynoSign = drawn && page.dynoSign && page.CarWashSign(), shopSigns = drawn && page.shopSigns;
    if (drawn) for (uint32_t w : page.own.tiles) {                          // 0x8002202C
        const MenuTile t = DecodePageTile(w);
        if (dynoSign && t.x >= 48 && t.x < 128 && t.y >= 104 && t.y < 128) continue; // the "CAR WASH" label
        if (shopSigns && t.x >= 288 && t.x < 384 && t.y >= 88 && t.y < 120) continue; // the "WHEEL SHOP" label
        tile(t);
    }
    if (drawn && page.signRow)
        for (int x = 0; x < page.signRow->area.w; x += 128) { // ours: the dealer's signs with USED among them
            const auto& area = page.signRow->area;
            MenuPrim p;
            p.kind = MenuPrim::kSprite;
            p.x[0] = int16_t(area.x + x), p.y[0] = int16_t(area.y);
            p.w = int16_t(std::min(128, area.w - x)), p.h = int16_t(area.h);
            p.tpage = uint16_t(0x100 | (kSignRowX + x) / 64), p.v = uint8_t(kSignRowY);
            list.push_back(p);
        }
    auto art = [&](int x, int y, int w, int h, const uint16_t* pixels) {
        for (int j = 0; j < h; j++)
            for (int i = 0, end = 0; i < w; i = end) {
                const uint16_t c = pixels[j * w + i];
                for (end = i + 1; end < w && pixels[j * w + end] == c;) end++;
                if (c & 0x8000) continue;
                MenuPrim p;
                p.kind = MenuPrim::kTile;
                p.x[0] = int16_t(x + i), p.y[0] = int16_t(y + j), p.w = int16_t(end - i), p.h = 1;
                p.colour[0] = uint32_t(c & 31) << 3 | uint32_t(c >> 5 & 31) << 11 | uint32_t(c >> 10 & 31) << 19;
                list.push_back(p);
            }
    };
    if (dynoSign) {
        art(dyno_sign::kIconX, dyno_sign::kIconY, dyno_sign::kIconW, dyno_sign::kIconH, dyno_sign::kIcon);
        art(dyno_sign::kLabelX, dyno_sign::kLabelY, dyno_sign::kLabelW, dyno_sign::kLabelH, dyno_sign::kLabel);
    }
    if (drawn && page.tuneSign == 1)
        for (const auto* s : {&shop_sign::kService, &shop_sign::kGauges}) art(s->x, s->y, s->w, s->h, s->pixels);
    if (drawn && page.tuneSign && page.id == MenuPages::kTuningEngine) {
        for (const auto& [s, to] : shop_sign::kEngineLines) art(s.x, s.y, s.w, s.h, s.pixels);
    }
    if (drawn && page.tuneSign)
        for (const auto* s : {&shop_sign::kTuneTitle, &shop_sign::kTuneCrumb}) art(s->x - (page.tuneSign == 2 && s == &shop_sign::kTuneCrumb ? 109 : 0), s->y, s->w, s->h, s->pixels);
    if (page.setupSign && !page.baked) art(setup_sign::kX, setup_sign::kY, setup_sign::kW, setup_sign::kH, setup_sign::kPixels);
    if (shopSigns) {
        art(body_sign::kIconX, body_sign::kIconY, body_sign::kIconW, body_sign::kIconH, body_sign::kIcon);
        art(body_sign::kLabelX, body_sign::kLabelY, body_sign::kLabelW, body_sign::kLabelH, body_sign::kLabel);
        for (const auto* s : {&shop_sign::kOwn, &shop_sign::kTune, &shop_sign::kTrack, &shop_sign::kUsed}) art(s->x, s->y, s->w, s->h, s->pixels);
    }
    for (const auto& [shown, s] : {std::pair{page.gt4Sign, &shop_sign::kGt4}, std::pair{page.moreSign && drawn, &shop_sign::kMore}})
        if (shown) art(s->x, s->y, s->w, s->h, s->pixels);
    if (drawn) for (const MenuGroup& g : page.groups)            // 0x800220C8
        for (const MenuSprite& s : g.sprites) {
            MenuPrim p;
            p.x[0] = s.x;
            p.y[0] = s.y;
            p.w = s.w;
            p.h = s.h;
            p.u = s.u;
            p.v = s.v;
            p.tpage = uint16_t(s.tpage & 0x1F);
            p.clut = s.clut;
            list.push_back(p);
        }

    if (drawn) // ours: money in dollars, over the coins of the disc's pages
        for (const MenuItem& it : page.items) {
            if (!it.nativeLabel.empty()) continue;
            const auto at = [&](int x0, int y0) { return it.x0 == x0 && std::abs(it.y0 - y0) <= 1; };
            const auto coin = [&](double x, double y, double rx, double ry, double height, uint32_t fill = 0x0090F0, uint32_t ink = 0x181818) { DollarCoin({x, y, rx, ry, fill, ink, height}, list); };
            const uint16_t type = it.Type();
            if (type == 0x4D && at(172, 412)) coin(162.4, 430.8, 9.2, 12.8, 19);
            else if (type == 0x4E && at(293, 378)) coin(it.x0 - 11.8, it.y0 + 18, 7.2, 9, 13.5);
            else if (type == 0x4E && at(74, 365)) coin(51.4, it.y0 + 13.9, 17, 21.2, 32);
            else if (type == 0xD0 && at(191, 183)) coin(170.2, 202.9, 17.2, 21.2, 32, 0x0080E0, 0);
            else if (it.Has(kEventPrize) && it.x1 - it.x0 == 80 && it.y1 - it.y0 == 25) coin(it.x0 - 9.8, it.y0 + 19, 7.2, 9, 13.5); // a make's own race
            else if (type == 0x06 && !it.Has(kHidePrice) && it.x1 - it.x0 == 200 && it.y1 - it.y0 == 38) coin(it.x0 + 11.1, it.y0 + 51.8, 7, 9.3, 14, 0, 0xC8C8C8); // a car in a dealer's list
        }

    // Items (0x8001B9AC).
    if (page.nativePanel) {
        MenuPrim panel;panel.kind=MenuPrim::kTile;panel.w=512;panel.h=448;panel.colour[0]=0x18120E;
        list.push_back(panel);
    }
    std::vector<MenuPrim> prims, custom, late;
    MenuTextWriter text(assets.fonts, prims);
    auto Widen = MenuTextWriter::Widen;
    auto Thousands = MenuThousands;
    auto CentredSprite = [](std::vector<MenuPrim>& v, const MenuTableSprite& s, int cx, int cy, int ex = 0, int ey = 0) { v.push_back(MenuCentredSprite(s, cx, cy, ex, ey)); };
    const GuestImage& o4 = assets.ovl4;
    char buf[64];
    for (const MenuItem& it : page.items) {
        if (!it.nativeLabel.empty()) {
            // Broken at the spaces into as many lines as it takes.
            auto label=MenuTextWriter::Said(it.nativeLabel);
            const int width=it.x1-it.x0;
            for (int y=it.y1;!label.empty();y+=20) {
                size_t n=label.size();
                if (text.Width(label,true,false)>width) {
                    while(n>1 && text.Width(label.substr(0,n),true,false)>width) --n;
                    const auto space=label.rfind(u' ',n);if(space!=std::u16string::npos && space>0)n=space;
                }
                text.Left(label.substr(0,n),true,false,it.x0,y,0xE8E0D0);
                label.erase(0,n+(n<label.size() && label[n]==u' '));
            }
        }
        const bool second = it.Has(kSecondFont);
        uint16_t type = it.Type();
        const size_t before = prims.size(), customBefore = custom.size();
        if ((page.raceBoard || page.baked) && type <= 1) continue; // drawn by the page itself
        if (page.licencePage && (type <= 1 || (type >= 0x53 && type <= 0x93))) continue; // our picture has the medals and the badges
        if (page.homePage && type == home_page::kLicence) continue; // ... and the licence held
        if (state.customItem && state.customItem(it, custom)) {
            if (custom.size() != customBefore)
                out.notes.push_back("item " + std::to_string(&it - page.items.data()) + " type " + std::to_string(type) + ": " + std::to_string(custom.size() - customBefore) +
                                    " custom primitives");
            continue;
        }
        if (it.Has(kEvent)) {
            const std::string name = it.Name();
            const std::optional<MenuRenderState::EventInfo> info = state.eventInfo ? state.eventInfo(name) : std::nullopt;
            const int result = state.eventResult ? state.eventResult(name) : 0;
            if (type == 0xCF && info) text.Right(Widen(Thousands(uint32_t(info->bonus))), false, second, it.x1, it.y1, kTextColour);
            if (it.Has(kEventResult) && result != 0) {
                if (result < 0 || result > 3) {
                    std::snprintf(buf, sizeof buf, "%d", result);
                    text.Left(MenuTextWriter::Said(buf), true, second, it.CenterX() - 4, it.CenterY() + 4, kTextColour);
                } else {
                    CentredSprite(prims, ReadMenuTableSprite(o4, kMedalSprites + uint32_t(4 - result) * 12), it.CenterX(), it.CenterY());
                }
            }
            if (it.Has(kEventTrophy) && result != 0) {
                if (result == 1) {
                    CentredSprite(prims, ReadMenuTableSprite(o4, kTrophySprite), it.CenterX(), it.CenterY(), -2, 6);
                } else {
                    std::snprintf(buf, sizeof buf, "%d", result);
                    text.Left(MenuTextWriter::Said(buf), true, second, it.x0, it.y1, kTextColour);
                }
            }
            if (it.Has(kEventPrize) && info && it.Byte4B() >= 1 && it.Byte4B() <= 6)
                text.Right(Widen(Thousands(uint32_t(info->prize[size_t(it.Byte4B() - 1)]))), false, second, it.x1, it.y1, kTextColour);
            if (it.Has(kEventPower) && info) {
                std::string s = assets.String(0x801C30E2u); // "free"
                if (info->powerLimit > 0) {
                    std::snprintf(buf, sizeof buf, DisplayPowerText(assets.String(0x801C30DCu)).c_str(), DisplayPower(info->powerLimit)); // "~%dhp"
                    s = buf;
                }
                text.Left(MenuTextWriter::Said(s), true, second, it.x0, it.y1, kTextColour);
            }
            if (it.Has(kEventLicence) && info && info->licence + 1 >= 0)
                CentredSprite(prims, ReadMenuTableSprite(o4, kLicenceNeedSprites + uint32_t(info->licence + 1) * 12), it.CenterX(), it.CenterY());
        }
        if (state.lateItem && state.lateItem(it, late)) type = 0xFFFF;             // the second OT (view +0x88)
        else if (state.dynamicItem && state.dynamicItem(it, prims)) type = 0xFFFF; // handled by the caller
        switch (type) {
        case 0x06:
            if (!it.Has(kHidePrice) && state.carPrice)
                if (const std::optional<uint32_t> price = state.carPrice(it.CarId()))
                    text.Right(Widen(Thousands(*price)), false, second, it.x1 - 0x50, it.y1 + 0x14, 0x2808080u);
            if(state.carHasNativeCockpit && state.carHasNativeCockpit(it.CarId()))
                text.Right(MenuTextWriter::Said("Cockpit"), true, false, it.x1, it.y1 + 0x14, 0x80C0A0u);
            break;
        case 0x47:
            if (!state.currentCar.empty()) text.Fitted(Widen(state.currentCar), second, it.x0, it.y1, MenuCanvas::kWidth - 6, kTextColour); // 0x8001B818 simplified
            break;
        case 0x4D: text.Right(Widen(state.money == 0 ? "0" : Thousands(uint32_t(state.money))), false, second, it.x1, it.y1, kTextColour); break;
        case 0x4F:
            std::snprintf(buf, sizeof buf, lang::Current() == lang::Language::kPolish ? "%u." : "%u", state.day); // "12. DZIEŃ"; 0x80020110 "%d" (member 4 0x800242A4)
            text.Right(Widen(buf), false, second, it.x1, it.y1, kTextColour);
            break;
        default: break;
        }
        if (prims.size() != before) out.notes.push_back("item " + std::to_string(&it - page.items.data()) + " type " + std::to_string(type) + ": " +
                                                        std::to_string(prims.size() - before) + " sprites");
    }
    list.insert(list.end(), prims.rbegin(), prims.rend());
    list.insert(list.end(), custom.begin(), custom.end());
    out.layer3dAt = list.size();
    list.insert(list.end(), late.rbegin(), late.rend());

    if ((page.licencePage || page.homePage) && state.cursor && state.cursorOnItem) { // ours: the test, the licence or the sign under the arrow is lit
        const MenuItem* at = state.cursorAt ? nullptr : page.DefaultItem();
        for (const MenuItem& it : page.items)
            if (state.cursorAt && MenuItemSelectable(it) && it.x0 <= (*state.cursorAt)[0] && (*state.cursorAt)[0] < it.x1 && it.y0 <= (*state.cursorAt)[1] && (*state.cursorAt)[1] < it.y1) at = &it;
        if (at && (page.licencePage || at->Type() <= 1) && at->y0 > 50 && at->x1 - at->x0 > 60) {
            MenuPrim p;
            p.kind = MenuPrim::kTile;
            p.semi = true, p.tpage = 0x20; // added to the picture
            const bool bar = at->Has(kEvent); // a bar runs to the wide screen's edge
            p.x[0] = at->x0, p.y[0] = at->y0, p.w = int16_t((bar ? int(city_map::kFrameRight) + 1 : at->x1) - at->x0), p.h = int16_t(at->y1 - at->y0);
            p.colour[0] = bar ? 0x003070u : 0x001828u;
            list.push_back(p);
        }
    }
    if (page.baked && state.cursor && state.cursorOnItem) { // ours too: the item under the arrow is lit
        const MenuItem* at = state.cursorAt ? nullptr : page.DefaultItem();
        for (const MenuItem& it : page.items)
            if (state.cursorAt && MenuItemSelectable(it) && it.x0 <= (*state.cursorAt)[0] && (*state.cursorAt)[0] < it.x1 && it.y0 <= (*state.cursorAt)[1] && (*state.cursorAt)[1] < it.y1) at = &it;
        const size_t index = at ? size_t(at - page.items.data()) : page.items.size();
        if (index < page.bakedLights.size() && page.bakedLights[index].x1 > page.bakedLights[index].x0) {
            const auto& b = page.bakedLights[index];
            MenuPrim p;
            p.kind = MenuPrim::kTile;
            p.semi = true, p.tpage = 0x20; // added to the picture
            p.x[0] = b.x0, p.y[0] = b.y0, p.w = int16_t(b.x1 - b.x0), p.h = int16_t(b.y1 - b.y0);
            p.colour[0] = 0x001828u;
            list.push_back(p);
        }
    }
    if (state.cursor) { // 0x8001E924 + 0x8001EA24: the arrow's tip at the item centre
        const MenuItem* at = nullptr;
        int x = kCursorStartX, y = kCursorStartY;
        bool onItem = state.cursorOnItem;
        if (state.cursorAt) {
            x = (*state.cursorAt)[0];
            y = (*state.cursorAt)[1];
        } else {
            at = page.DefaultItem();
            if (at) {
                x = at->CenterX();
                y = at->CenterY();
            } else {
                for (const MenuItem& it : page.items) // 0x8001D954: a selectable item under the cursor
                    if (MenuItemSelectable(it) && it.x0 < x && x < it.x1 && it.y0 < y && y < it.y1) {
                        at = &it;
                        break;
                    }
            }
            onItem = at != nullptr;
        }
        const MenuTableSprite s = ReadMenuTableSprite(o4, onItem ? kCursorOnItem : kCursorFree);
        MenuPrim p;
        p.x[0] = int16_t(x);
        p.y[0] = int16_t(y);
        p.w = int16_t(s.w);
        p.h = int16_t(s.h);
        p.u = s.u;
        p.v = s.v;
        p.tpage = s.tpage;
        p.clut = s.clut;
        list.push_back(p);
    }
    return out;
}

MenuRender RenderMenuPage(const MenuAssets& assets, const MenuPage& page, const MenuRenderState& state) {
    MenuRender out;
    ComposeMenuVram(assets, page, out.vram, &out.backgroundRows, &out.pageRows);
    MenuFrame frame = BuildMenuFrame(assets, page, state);
    if (frame.cityMap) { // the middle of the picture, each canvas pixel the mean of the texels it covers
        const auto& map = frame.Picture();
        const auto left = [&](int x) { return map.width / 8 + x * map.width * 3 / 4 / MenuCanvas::kWidth; };
        const auto top = [&](int y) { return y * map.height / MenuCanvas::kHeight; };
        for (int y = 0; y < MenuCanvas::kHeight; y++)
            for (int x = 0; x < MenuCanvas::kWidth; x++) {
                uint32_t sum[3]{}, n = 0;
                for (int j = top(y); j < top(y + 1); j++)
                    for (int i = left(x); i < left(x + 1); i++, n++)
                        for (int k = 0; k < 3; k++) sum[k] += map.rgba[size_t(j) * size_t(map.width) + size_t(i)] >> (8 * k) & 0xFF;
                out.canvas.Fill(x, y, 1, 1, uint8_t(sum[0] / n), uint8_t(sum[1] / n), uint8_t(sum[2] / n));
            }
    }
    for (const MenuPrim& p : frame.prims) out.canvas.Draw(out.vram, p);
    out.notes = std::move(frame.notes);
    return out;
}

} // namespace gt2

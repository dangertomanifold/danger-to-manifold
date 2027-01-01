#include "gt2formats/disc_pages.h"
#include "gt2formats/png_reader.h"
#include "gt2formats/ui_colours.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <map>
#include <span>
namespace gt2::disc_page {
namespace {
struct Piece { const char* name; int x, y; size_t at, size; };
#include "gt2formats/disc_pages.inc"

constexpr int kW = 1920, kH = 1080, kLeft = 240, kPhotoW = 1440, kBarTop = 966, kDiscW = 512, kDiscH = 480;
using Mask = std::vector<uint8_t>;                                     // of the disc's 512 x 480
struct Pixels { int w = 0, h = 0; std::vector<uint32_t> px; };

const Piece* Find(const std::string& name) {
    for (const Piece& p : kPieces) if (name == p.name) return &p;
    return nullptr;
}

const Pixels& Drawn(const Piece& p) { // in the mod's colours; most pages share them
    static std::map<const Piece*, Pixels> kept;
    if (const auto found = kept.find(&p); found != kept.end()) return found->second;
    const auto png = DecodePng(std::span(reinterpret_cast<const uint8_t*>(kPng) + p.at, p.size));
    Pixels out{int(png.width), int(png.height), {}};
    out.px.resize(size_t(out.w) * size_t(out.h));
    std::memcpy(out.px.data(), png.rgba.data(), out.px.size() * 4);
    const ui::Region whole[] = {{0, 0, out.w, out.h, true}}; // of a sign also the orange in shadow
    ui::Paint(out.px, out.w, out.h, ui::Picture::kPhoto, std::strstr(p.name, "sign-") ? std::span<const ui::Region>(whole) : std::span<const ui::Region>());
    if (std::strstr(p.name, "story-")) { static Pixels last; last = std::move(out); return last; } // one page's only
    return kept[&p] = std::move(out);
}

uint32_t Over(uint32_t to, uint32_t c) {
    const uint32_t a = c >> 24;
    uint32_t mixed = 0xFF000000u;
    for (int k = 0; k < 24; k += 8) mixed |= (((c >> k & 0xFF) * a + (to >> k & 0xFF) * (255 - a) + 127) / 255) << k;
    return mixed;
}

void Lay(std::vector<uint32_t>& px, const Pixels& p, int x0, int y0) {
    for (int y = std::max(0, -y0); y < p.h && y0 + y < kH; y++)
        for (int x = std::max(0, -x0); x < p.w && x0 + x < kW; x++)
            if (const uint32_t c = p.px[size_t(y) * size_t(p.w) + size_t(x)]; c >> 24) {
                uint32_t& to = px[size_t(y0 + y) * kW + size_t(x0 + x)];
                to = Over(to, c);
            }
}

void Grow(Mask& m, int times) {
    for (; times > 0; times--) {
        const Mask was = m;
        for (int y = 0; y < kDiscH; y++)
            for (int x = 0; x < kDiscW; x++)
                for (int j = std::max(0, y - 1); j <= std::min(kDiscH - 1, y + 1) && !m[size_t(y * kDiscW + x)]; j++)
                    for (int i = std::max(0, x - 1); i <= std::min(kDiscW - 1, x + 1); i++) m[size_t(y * kDiscW + x)] |= was[size_t(j * kDiscW + i)];
    }
}

// What the disc has written on the photograph and we write anew.
Mask Written(const std::vector<uint32_t>& disc, const baked_page::Page& page, bool story) {
    Mask bar(disc.size()), words(disc.size());
    const auto rgb = [&](int x, int y) { const uint32_t c = disc[size_t(y * kDiscW + x)]; return std::array{int(c & 255), int(c >> 8 & 255), int(c >> 16 & 255)}; };
    for (const auto& [a, b] : {std::pair{0, 78}, {150, 176}, {294, 350}}) // the signs of the old bar
        for (int y = 410; y < 452; y++)
            for (int x = a; x < b; x++) {
                const auto [r, g, bl] = rgb(x, y);
                bar[size_t(y * kDiscW + x)] = (r > 60 && r - bl > 50 && g < r) || std::max({r, g, bl}) < 40;
            }
    Grow(bar, 2);
    if (story && page.text) {
        const auto& t = *page.text;
        const auto inside = [&](int x, int y) { return x >= t.words.x0 && x < t.words.x1 && y >= t.words.y0 && y < t.words.y1; };
        for (int y = 0; y < kDiscH; y++)
            for (int x = 0; x < kDiscW; x++) {
                const auto [r, g, b] = rgb(x, y);
                words[size_t(y * kDiscW + x)] = inside(x, y) && r > 150 && g > 70 && g * 5 < r * 4 && b < 75 && r - b > 110;
            }
        Grow(words, 2 + t.grow);
        for (int y = std::max<int>(0, t.flag.y0); y < t.flag.y1; y++)
            for (int x = std::max<int>(0, t.flag.x0); x < t.flag.x1; x++) words[size_t(y * kDiscW + x)] = 1;
        for (size_t i = 0; i < bar.size(); i++) bar[i] |= words[i];
    }
    return bar;
}

// The marked places filled from what is around them: averages of ever larger squares, then back, smoothly.
void Fill(Pixels& p, const Mask& mask) {
    struct Level { int w, h; std::vector<std::array<float, 4>> v; };
    std::vector<Level> levels(1);
    levels[0].w = p.w, levels[0].h = p.h, levels[0].v.resize(p.px.size());
    for (int y = 0; y < p.h; y++)
        for (int x = 0; x < p.w; x++) {
            const uint32_t c = p.px[size_t(y) * size_t(p.w) + size_t(x)];
            if (!mask[size_t(y * kDiscH / p.h) * kDiscW + size_t(x * kDiscW / p.w)]) levels[0].v[size_t(y) * size_t(p.w) + size_t(x)] = {float(c & 255), float(c >> 8 & 255), float(c >> 16 & 255), 1};
        }
    while (levels.back().w > 2 && levels.back().h > 2) {
        const Level& a = levels.back();
        Level b{(a.w + 1) / 2, (a.h + 1) / 2, {}};
        b.v.resize(size_t(b.w) * size_t(b.h));
        for (int y = 0; y < a.h; y++)
            for (int x = 0; x < a.w; x++)
                for (int k = 0; k < 4; k++) b.v[size_t(y / 2) * size_t(b.w) + size_t(x / 2)][size_t(k)] += a.v[size_t(y) * size_t(a.w) + size_t(x)][size_t(k)];
        for (auto& c : b.v) if (c[3] > 0) for (int k = 0; k < 4; k++) c[size_t(k)] /= k == 3 ? c[3] : c[3];
        levels.push_back(std::move(b));
    }
    for (size_t l = levels.size() - 1; l-- > 0;) {
        Level& a = levels[l];
        const Level& b = levels[l + 1];
        for (int y = 0; y < a.h; y++)
            for (int x = 0; x < a.w; x++) {
                auto& c = a.v[size_t(y) * size_t(a.w) + size_t(x)];
                if (c[3] > 0) continue;
                const float fx = std::clamp((float(x) + .5f) / 2 - .5f, 0.f, float(b.w - 1)), fy = std::clamp((float(y) + .5f) / 2 - .5f, 0.f, float(b.h - 1));
                const int x0 = int(fx), y0 = int(fy), x1 = std::min(x0 + 1, b.w - 1), y1 = std::min(y0 + 1, b.h - 1);
                float sum = 0;
                for (const auto& [i, j, s] : {std::tuple{x0, y0, (1 - fx + float(x0)) * (1 - fy + float(y0))}, {x1, y0, (fx - float(x0)) * (1 - fy + float(y0))}, {x0, y1, (1 - fx + float(x0)) * (fy - float(y0))}, {x1, y1, (fx - float(x0)) * (fy - float(y0))}}) {
                    const auto& q = b.v[size_t(j) * size_t(b.w) + size_t(i)];
                    if (q[3] <= 0 || s <= 0) continue;
                    for (int k = 0; k < 3; k++) c[size_t(k)] += q[size_t(k)] * s;
                    sum += s;
                }
                if (sum > 0) { for (int k = 0; k < 3; k++) c[size_t(k)] /= sum; c[3] = 1; }
            }
    }
    for (size_t i = 0; i < p.px.size(); i++) {
        const auto& c = levels[0].v[i];
        p.px[i] = 0xFF000000u | uint32_t(std::lround(c[0])) | uint32_t(std::lround(c[1])) << 8 | uint32_t(std::lround(c[2])) << 16;
    }
}

// `from`, all of the disc's 512 x 480, at the photograph's size in the page (its outer 2 menu pixels cut), by cubic curves. With alpha.
std::vector<uint32_t> Sized(const Pixels& from) {
    struct Tap { std::array<int, 4> at; std::array<float, 4> k; };
    const auto taps = [](int out, int in, double cut) {
        std::vector<Tap> t(static_cast<size_t>(out));
        for (int i = 0; i < out; i++) {
            const double u = (cut + (i + .5) / out * (1 - 2 * cut)) * in - .5, f = u - std::floor(u);
            const int b = int(std::floor(u));
            const double k[4] = {((-f + 2) * f - 1) * f / 2, ((3 * f - 5) * f * f + 2) / 2, ((-3 * f + 4) * f + 1) * f / 2, (f - 1) * f * f / 2};
            for (int j = 0; j < 4; j++) t[size_t(i)].at[size_t(j)] = std::clamp(b - 1 + j, 0, in - 1), t[size_t(i)].k[size_t(j)] = float(k[j]);
        }
        return t;
    };
    const auto across = taps(kPhotoW, from.w, 2.0 / kDiscW), down = taps(kH, from.h, 1.0 / kDiscH);
    std::vector<std::array<float, 4>> rows(size_t(kPhotoW) * size_t(from.h));
    for (int y = 0; y < from.h; y++)
        for (int x = 0; x < kPhotoW; x++) {
            auto& o = rows[size_t(y) * kPhotoW + size_t(x)];
            for (size_t j = 0; j < 4; j++) {
                const uint32_t c = from.px[size_t(y) * size_t(from.w) + size_t(across[size_t(x)].at[j])];
                const float a = float(c >> 24) / 255 * across[size_t(x)].k[j];
                o[0] += float(c & 255) * a, o[1] += float(c >> 8 & 255) * a, o[2] += float(c >> 16 & 255) * a, o[3] += a;
            }
        }
    std::vector<uint32_t> out(size_t(kPhotoW) * kH);
    for (int y = 0; y < kH; y++)
        for (int x = 0; x < kPhotoW; x++) {
            std::array<float, 4> s{};
            for (size_t j = 0; j < 4; j++)
                for (size_t k = 0; k < 4; k++) s[k] += rows[size_t(down[size_t(y)].at[j]) * kPhotoW + size_t(x)][k] * down[size_t(y)].k[j];
            if (s[3] <= .01f) continue;
            uint32_t c = uint32_t(std::lround(std::clamp(s[3], 0.f, 1.f) * 255)) << 24;
            for (int k = 0; k < 3; k++) c |= uint32_t(std::lround(std::clamp(s[size_t(k)] / s[3], 0.f, 255.f))) << 8 * k;
            out[size_t(y) * kPhotoW + size_t(x)] = c;
        }
    return out;
}

// The wide screen's sides: the photograph's edges, stretched, blurred and dimmed.
void Sides(std::vector<uint32_t>& px) {
    for (const bool right : {false, true}) {
        std::vector<std::array<float, 3>> edge(kH);
        for (int y = 0; y < kH; y++)
            for (int i = 0; i < 12; i++) {
                const uint32_t c = px[size_t(y) * kW + size_t(right ? kLeft + kPhotoW - 1 - i : kLeft + i)];
                for (int k = 0; k < 3; k++) edge[size_t(y)][size_t(k)] += float(c >> 8 * k & 255) / 12;
            }
        for (int pass = 0; pass < 3; pass++) {
            const auto was = edge;
            for (int y = 0; y < kH; y++)
                for (size_t k = 0; k < 3; k++) {
                    float s = 0;
                    for (int j = -15; j <= 15; j++) s += was[size_t(std::clamp(y + j, 0, kH - 1))][k];
                    edge[size_t(y)][k] = s / 31;
                }
        }
        for (int y = 0; y < kH; y++)
            for (int i = 0; i < kLeft; i++) { // i: from the photograph outwards
                const float light = 1 - (.18f + .6f * float(i) / kLeft);
                uint32_t c = 0xFF000000u;
                for (int k = 0; k < 3; k++) c |= uint32_t(std::lround(edge[size_t(y)][size_t(k)] * light)) << 8 * k;
                px[size_t(y) * kW + size_t(right ? kLeft + kPhotoW + i : kLeft - 1 - i)] = c;
            }
    }
}

// The orange lines and dots between the races of a make: the red of our own pages.
void RedLines(std::vector<uint32_t>& px) {
    for (int y = 0; y < kBarTop; y++)
        for (int x = 0; x < kW; x++) {
            uint32_t& c = px[size_t(y) * kW + size_t(x)];
            const float r = float(c & 255), g = float(c >> 8 & 255), b = float(c >> 16 & 255);
            if (r < 90 || g < r * .25f || g > r * .52f || b > g * .75f || r - b < r * .6f) continue;
            const float part = std::min(1.f, (r - b - r * .6f) / (r * .25f)); // no hard edge between the changed and the kept
            c = 0xFF000000u | uint32_t(r) | uint32_t(g + (r * .17f - g) * part) << 8 | uint32_t(b + (r * .2f - b) * part) << 16;
        }
}
} // namespace

std::string List() {
    std::string all;
    for (const char* part : kList) all += part;
    return all;
}

city_map::Image Compose(const baked_page::Page& page, const baked_page::Photo& photo, bool polish) {
    city_map::Image image;
    image.width = kW, image.height = kH;
    auto& px = image.rgba;
    px.assign(size_t(kW) * kH, 0xFF000000u);
    const auto piece = [&](const std::string& name) { const Piece* p = polish ? Find("pl-" + name) : nullptr; return p ? p : Find(name); };
    const bool story = std::any_of(page.lay.begin(), page.lay.end(), [&](const auto& l) { return l.piece.starts_with("story-") && piece(l.piece); });
    if (page.picture != "@black" && photo.back.size() == size_t(kDiscW) * kDiscH) {
        Pixels base{kDiscW, kDiscH, photo.back};
        for (uint32_t& c : base.px) c |= 0xFF000000u;
        const Mask old = Written(base.px, page, story);
        if (!photo.sharp.empty() && photo.sharp.size() == size_t(photo.sharpW) * size_t(photo.sharpH)) {
            base = {photo.sharpW, photo.sharpH, photo.sharp};
            for (uint32_t& c : base.px) c |= 0xFF000000u;
        }
        Fill(base, old);
        const auto put = [&](const std::vector<uint32_t>& from) {
            for (int y = 0; y < kH; y++)
                for (int x = 0; x < kPhotoW; x++)
                    if (const uint32_t c = from[size_t(y) * kPhotoW + size_t(x)]; c >> 24) { uint32_t& to = px[size_t(y) * kW + size_t(kLeft + x)]; to = Over(to, c); }
        };
        put(Sized(base));
        const bool scene = page.picture == "@scene"; // the races of a make: its names of the races are the page's own
        if (scene && photo.own.size() == size_t(kDiscW) * kDiscH) put(Sized({kDiscW, kDiscH, photo.own}));
        Sides(px);
        if (scene) RedLines(px);
        std::fill(px.begin() + ptrdiff_t(kBarTop) * kW, px.end(), 0xFF000000u);
    }
    for (const auto& l : page.lay) {
        const Piece* p = piece(l.piece);
        if (!p) continue;
        Lay(px, Drawn(*p), l.placed ? l.x + p->x - kW / 2 : p->x, l.placed ? l.y + p->y - kH / 2 : p->y);
    }
    return image;
}
} // namespace gt2::disc_page

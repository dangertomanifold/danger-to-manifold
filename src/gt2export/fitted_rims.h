#pragma once
// Aftermarket wheels of the expansion (carparam/rims/, built from the player's own discs): GT4's 3D rims and GT2's pictures, each in
// several diameters. Their wheel words are 0x9: the number in the list << 17, the size << 13; the disc's own words stay below 0x90000000.
// They change the look only: the physics keep the wheel sizes of the car's tyre rows.
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

#include "gt2export/car_mesh.h"
#include "gt2vfs/gtfs.h"

namespace gt2::rims {
constexpr int kFirstInch = 12, kLastInch = 22;
constexpr double kLargest = .87; // of the tyre's radius: what is left is the lowest profile

constexpr bool Ours(uint32_t word) { return word >> 28 == 9; }
constexpr size_t Number(uint32_t word) { return word >> 17 & 0x7FF; }
constexpr int Inches(uint32_t word) { return kFirstInch + int(word >> 13 & 15); }
constexpr uint32_t Word(size_t number, int inches) { return 0x90000000u | uint32_t(number) << 17 | uint32_t(inches - kFirstInch) << 13; }

// The rim against the tyre; radius in 1/4096 m, as the game keeps it.
// The size of a wheel is measured where the tyre sits; the lip one sees is about an inch larger. Many of the game's bodies have
// tyres taller than the real car's, so only half of what they stand above 31 cm counts: the same size looks alike on all cars.
inline double Ratio(int inches, double radius) {
    constexpr double kUsual = .31 * 4096;
    return radius > 0 ? (inches + 1) * .0127 * 4096 / (radius > kUsual ? (radius + kUsual) / 2 : radius) : 1;
}
inline void ApplySize(std::array<WheelAxleDims, 2>& dims, uint32_t word) {
    if (!Ours(word)) return;
    for (auto& d : dims) d.ratio = int16_t(4096 * std::clamp(Ratio(Inches(word), d.radius), .4, .88));
}

struct Entry { std::string maker, name, file; bool model = false; }; // a 3D rim, or the disc's picture

inline std::vector<Entry> LoadList(const GtfsVolume& vol) { // empty: a pack without them
    std::vector<Entry> out;
    if (!vol.Has("carparam/rims/rims.txt")) return out;
    const auto bytes = vol.Read("carparam/rims/rims.txt");
    std::string line;
    for (const uint8_t b : bytes) {
        if (b == '\r') continue;
        if (b != '\n') { line += char(b); continue; }
        const size_t a = line.find('\t'), c = a == std::string::npos ? a : line.find('\t', a + 1);
        if (c == std::string::npos) throw std::runtime_error("carparam/rims/rims.txt: bad line");
        Entry e{line.substr(0, a), line.substr(a + 1, c - a - 1), line.substr(c + 1)};
        e.model = e.file.ends_with(".rim");
        out.push_back(std::move(e));
        line.clear();
    }
    return out;
}

// A 3D rim: a triangle list around the axle, +x out of the wheel, radius 1, the tyre's face at x = 0.
struct Rim {
    struct Vertex { float x, y, z, u, v, shade; uint32_t image; };
    struct Image { uint32_t width, height, first; }; // first texel in `texels`
    std::vector<Vertex> vertices;
    std::vector<Image> images;
    std::vector<uint32_t> texels;
    float depth = 0; // of its deepest point behind the tyre's face
};

inline Rim Parse(const std::vector<uint8_t>& b) {
    const auto u16 = [&](size_t at) { if (at + 2 > b.size()) throw std::runtime_error("rim: truncated"); return uint32_t(b[at] | b[at + 1] << 8); };
    if (b.size() < 8 || std::memcmp(b.data(), "RIM1", 4) != 0) throw std::runtime_error("rim: bad magic");
    Rim r;
    const uint32_t images = u16(4), count = u16(6);
    if (!images || images > 8 || !count || count % 3 || count > 8000) throw std::runtime_error("rim: bad counts");
    size_t at = 8, texels = 0;
    for (uint32_t i = 0; i < images; i++, at += 4) {
        const uint32_t w = u16(at), h = u16(at + 2);
        if (!w || !h || w > 256 || h > 256) throw std::runtime_error("rim: bad picture");
        r.images.push_back({w, h, uint32_t(texels)});
        texels += size_t(w) * h;
    }
    if (texels > 32768 || b.size() != at + count * 12 + texels * 4) throw std::runtime_error("rim: bad size");
    for (uint32_t i = 0; i < count; i++, at += 12) {
        const auto s = [&](size_t k) { return float(int16_t(u16(at + 2 * k))); };
        const Rim::Vertex v{s(0) / 16384, s(1) / 16384, s(2) / 16384, s(3) / 4096, s(4) / 4096, b[at + 10] / 255.f, b[at + 11]};
        if (v.image >= images) throw std::runtime_error("rim: bad picture number");
        r.depth = std::max(r.depth, -v.x);
        r.vertices.push_back(v);
    }
    r.texels.resize(texels);
    std::memcpy(r.texels.data(), b.data() + at, texels * 4);
    return r;
}

// On GT4's chrome rims the picture's alpha is how much they reflect, and the pack's texels were cut where it is low: holes in the
// spokes and the lip. The colours are still there, so the rim's own pictures are filled; the small badges keep their outlines.
inline void Fill(Rim& r) {
    for (const auto& image : r.images)
        if (image.width >= 128)
            for (uint32_t i = 0; i < image.width * image.height; i++) r.texels[image.first + i] |= 0xFF000000u;
}
} // namespace gt2::rims

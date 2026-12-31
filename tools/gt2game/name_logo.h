#pragma once
// The name of a car as the menus' name logo (menu::MenuCarLogo), for the cars that have none on the disc: GT4's and our own.
#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "game/menu/menu_car.h"
#include "gt2formats/car_info.h"
#include "gt2formats/gt_menu.h"
#include "gt2formats/gtmode_tables.h"
#include "page_canvas.h"

namespace gt2game {

// The model without its make, its year and the codes in brackets, as the disc's logos write them.
inline std::string LogoWords(std::string_view name, std::string_view make, bool firstWord) {
    std::string s;
    int depth = 0;
    for (const char ch : name) {
        if (ch == '(') depth++;
        else if (ch == ')') depth = std::max(0, depth - 1);
        else if (!depth && (ch != ' ' || (!s.empty() && s.back() != ' '))) s += ch;
    }
    while (!s.empty() && s.back() == ' ') s.pop_back();
    if (s.size() > 4 && s[s.size() - 4] == ' ' && s[s.size() - 3] == '\'' && s[s.size() - 2] >= '0' && s[s.size() - 2] <= '9') s.resize(s.size() - 4);
    if (firstWord) make = std::string_view(s).substr(0, s.find(' ')); // our own builds and the disc's cars: the first word
    for (size_t at = 0; at < make.size();) { // "Mercedes-Benz / AMG"
        const size_t end = std::min(make.find(" / ", at), make.size());
        const std::string word = std::string(make.substr(at, end - at)) + " ";
        if (s.size() > word.size() && s.starts_with(word)) return s.substr(word.size());
        at = end + 3;
    }
    return s;
}

// Of the car with this body; a racing body has the number of its car but for the last letter.
inline std::string LogoName(const gt2::MenuPages& pages, const gt2::CarInfoDirectory& cars, uint32_t model) {
    const gt2::MenuPages::ShowroomCar* kin = nullptr;
    for (const auto& c : pages.ShowroomCars()) {
        if (c.id >> 6 != model >> 6) continue;
        kin = &c;
        if (c.id == model) break;
    }
    if (kin) return LogoWords(kin->name, kin->make, kin->make == pages.ShowroomOwnBrand());
    const auto* info = cars.Find(model);
    return info ? LogoWords(info->name, "", true) : std::string();
}

// Leaning white letters, one line or two, at the size of the disc's logos. Nothing for an empty name.
inline std::optional<gt2::menu::MenuCarLogo> NameLogo(const std::string& name) {
    using namespace page;
    constexpr int kMaxW = 236, kScale = 4;
    constexpr double kLean = .16;
    const auto& f = font::kLarge;
    if (name.empty()) return std::nullopt;
    std::vector<std::string> lines{name};
    if (Canvas::Width(f, name) * 30 > kMaxW * f.height * 13 / 10) { // too long to read in one line: at the space nearest the middle
        size_t best = std::string::npos;
        int least = 1 << 30;
        for (size_t at = name.find(' '); at != std::string::npos; at = name.find(' ', at + 1)) {
            const int wide = std::max(Canvas::Width(f, name.substr(0, at)), Canvas::Width(f, name.substr(at + 1)));
            if (wide < least) least = wide, best = at;
        }
        if (best != std::string::npos) lines = {name.substr(0, best), name.substr(best + 1)};
    }
    int wide = 1;
    for (const auto& s : lines) wide = std::max(wide, Canvas::Width(f, s));
    const int line = lines.size() > 1 ? 24 : 40; // rows
    const double sy = double(line) / f.height, sx = std::min(sy * 1.15, (kMaxW - line * kLean) / wide);
    gt2::menu::MenuCarLogo logo;
    const int w = std::min(256, (int(wide * sx + line * kLean) + 2 + 3) / 4 * 4), h = line * int(lines.size());
    std::vector<double> ink(size_t(w) * size_t(h));
    for (size_t n = 0; n < lines.size(); n++) {
        std::vector<const font::Glyph*> glyphs;
        Canvas::Each(lines[n], [&](char16_t c) { glyphs.push_back(Canvas::Find(f, c)); });
        const int own = Canvas::Width(f, lines[n]);
        const double left = (w - own * sx - line * kLean) / 2;
        std::vector<uint8_t> row(size_t(own) + 64);
        std::vector<std::vector<uint8_t>> rows(size_t(f.height), row);
        int x = 0;
        for (const auto* g : glyphs) {
            for (int j = 0; j < f.height; j++)
                for (int i = 0; i < g->width && x + i < int(row.size()); i++) {
                    uint8_t& to = rows[size_t(j)][size_t(x + i)];
                    to = std::max(to, f.coverage[g->offset + uint32_t(j * g->width + i)]);
                }
            x += g->advance;
        }
        for (int y = 0; y < line; y++)
            for (int px = 0; px < w; px++) {
                double sum = 0;
                for (int b = 0; b < kScale; b++)
                    for (int a = 0; a < kScale; a++) {
                        const double v = (y + (b + .5) / kScale) / sy, u = (px + (a + .5) / kScale - left - (line - y - (b + .5) / kScale) * kLean) / sx;
                        if (u >= 0 && u < double(row.size()) && v < f.height) sum += rows[size_t(v)][size_t(u)];
                    }
                ink[(n * size_t(line) + size_t(y)) * size_t(w) + size_t(px)] = sum / (255.0 * kScale * kScale);
            }
    }
    logo.clutWords = 16, logo.clutRows = 1, logo.clut.assign(32, 0); // 0 = nothing, 1..15 greys
    for (int i = 1; i < 16; i++) {
        const int v = 1 + i * 29 / 15;
        const uint16_t c = uint16_t(v | v << 5 | v << 10);
        logo.clut[size_t(i) * 2] = uint8_t(c), logo.clut[size_t(i) * 2 + 1] = uint8_t(c >> 8);
    }
    logo.imageWords = uint16_t(w / 4), logo.imageRows = uint16_t(h), logo.image.assign(size_t(w / 2) * size_t(h), 0);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            const double shade = 1 - .3 * (y % line) / line; // darker towards the foot, as the shops' titles
            const int v = std::clamp(int(ink[size_t(y) * size_t(w) + size_t(x)] * shade * 15 + .5), 0, 15);
            logo.image[size_t(y) * size_t(w / 2) + size_t(x / 2)] |= uint8_t(x & 1 ? v << 4 : v);
        }
    return logo;
}

} // namespace gt2game

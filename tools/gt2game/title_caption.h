#pragma once
// Our lettering on the title screen: the name of this version along the logo's GRAN TURISMO and its number in the corner.
// The pictures are large; they are brought to the exact size on the screen here, so every output height gets clean edges.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>
#include <vector>

#include "gt2formats/png_reader.h"
#include "gt2view/movie_view.h"
#include "gt2view/scene_renderer.h"
#include "gt2formats/translate.h"
#include "page_canvas.h"
#include "rally_board.h"

namespace gt2game::title_caption {
namespace data {
#include "title_caption.inc"
}
constexpr uint32_t kTexels = gt2view::MovieView::kTexelBase + 2048 * 1536; // the last quarter of the movies' store: 1M texels

struct Picture { int width = 0, height = 0; std::vector<uint32_t> pixels; }; // straight alpha in the top byte

inline gt2::PngImage Decode(const uint64_t* words, size_t bytes) { return gt2::DecodePng({reinterpret_cast<const uint8_t*>(words), bytes}); }

// `scale` pixels of the source for one of the result, every source pixel weighted by its covered area; an empty edge of one pixel around.
inline Picture Shrink(const gt2::PngImage& in, int x0, int width, double scale) {
    Picture out{int(std::ceil(width / scale)) + 2, int(std::ceil(in.height / scale)) + 2, {}};
    out.pixels.resize(size_t(out.width) * size_t(out.height));
    for (int y = 0; y < out.height; y++)
        for (int x = 0; x < out.width; x++) {
            const double l = std::max(0.0, (x - 1) * scale), r = std::min(double(width), x * scale), t = std::max(0.0, (y - 1) * scale), b = std::min(double(in.height), y * scale);
            double sum[4] = {};
            for (int j = int(t); j < b; j++)
                for (int i = int(l); i < r; i++) {
                    const uint8_t* p = &in.rgba[(size_t(j) * size_t(in.width) + size_t(x0 + i)) * 4];
                    const double a = p[3] * std::max(0.0, std::min(r, i + 1.0) - std::max(l, double(i))) * std::max(0.0, std::min(b, j + 1.0) - std::max(t, double(j)));
                    for (int c = 0; c < 3; c++) sum[c] += p[c] * a;
                    sum[3] += a;
                }
            if (sum[3] <= 0) continue;
            uint32_t v = uint32_t(std::min(255.0, sum[3] / (scale * scale) + .5)) << 24;
            for (int c = 0; c < 3; c++) v |= uint32_t(std::min(255.0, sum[c] / sum[3] + .5)) << (8 * c);
            out.pixels[size_t(y) * size_t(out.width) + size_t(x)] = v;
        }
    return out;
}

inline Picture Number(std::string_view digits, double scale) {
    static const gt2::PngImage strip = Decode(data::kVersionPng, data::kVersionBytes);
    gt2::PngImage line; // in the source's size, then shrunk once
    line.height = strip.height;
    std::vector<int> parts{0};
    for (char c : digits) if (c >= '0' && c <= '9') parts.push_back(c - '0' + 1);
    const auto gap = [](size_t i) { return (i == 0 ? 0 : i == 1 ? 5 : 1) * data::kScale; };
    for (size_t i = 0; i < parts.size(); i++) line.width += gap(i) + data::kParts[parts[i]].width;
    line.rgba.resize(size_t(line.width) * size_t(line.height) * 4);
    int x = 0;
    for (size_t i = 0; i < parts.size(); i++) {
        const auto& p = data::kParts[parts[i]];
        x += gap(i);
        for (int y = 0; y < line.height; y++)
            std::copy_n(&strip.rgba[(size_t(y) * size_t(strip.width) + size_t(p.x)) * 4], size_t(p.width) * 4, &line.rgba[(size_t(y) * size_t(line.width) + size_t(x)) * 4]);
        x += p.width;
    }
    return Shrink(line, 0, line.width, scale);
}

inline void Append(gt2view::SceneRenderer& renderer, std::vector<gt2view::DrawItem>& items, uint32_t vertexBase, std::string_view digits, float light) { // light: 0 .. 1, as the picture behind it
    const int W = int(renderer.Extent().width), H = int(renderer.Extent().height);
    if (W <= 0 || H <= 0 || light <= 0) return;
    const double unit = std::min(H / 720.0, W / 960.0), drawn = std::clamp(unit, .25, 4.0); // the 4:3 picture is 960 x 720 units
    static Picture name, number;
    static double made = 0;
    if (made != drawn) {
        name = [&] { const auto png = Decode(data::kNamePng, data::kNameBytes); return Shrink(png, 0, png.width, data::kScale / drawn); }();
        number = Number(digits, data::kScale / drawn);
        made = drawn;
    }
    // Every frame: a movie may have been in the store since the last one.
    const uint32_t second = kTexels + uint32_t(name.pixels.size());
    renderer.UploadExternalTexture(kTexels, uint32_t(name.pixels.size()), name.pixels.data());
    renderer.UploadExternalTexture(second, uint32_t(number.pixels.size()), number.pixels.data());
    std::vector<gt2view::SceneVertex> vertices;
    const auto quad = [&](const Picture& p, uint32_t texels, double left, double top) {
        const double k = unit / drawn;
        if (k == 1) left = std::round(left), top = std::round(top); // texel on pixel
        for (int i : {0, 1, 2, 0, 2, 3}) {
            const double u = i == 1 || i == 2 ? p.width : 0, v = i >= 2 ? p.height : 0;
            gt2view::SceneVertex o{};
            o.pos[0] = float((left + u * k) / W * 2 - 1), o.pos[1] = float((top + v * k) / H * 2 - 1), o.pos[2] = 1;
            o.texel[0] = float(u), o.texel[1] = float(v);
            o.color[0] = o.color[1] = o.color[2] = light;
            o.flags = gt2view::kTextured | gt2view::kExternalTexture | gt2view::kReconstructedUi | gt2view::kModelClampU | gt2view::kModelClampV; // filtered, straight alpha
            o.page = texels, o.clut = uint32_t(p.width) | uint32_t(p.height) << 16;
            vertices.push_back(o);
        }
    };
    quad(name, kTexels, W / 2.0 + (data::kNameX - 640) * unit, H / 2.0 + (data::kNameY - 360) * unit);
    quad(number, second, W - 22 * unit - number.width * unit / drawn, H - 38 * unit);
    renderer.SetVertices(vertexBase, vertices);
    gt2view::DrawItem item;
    item.firstVertex = vertexBase, item.vertexCount = uint32_t(vertices.size());
    item.mvp[0] = item.mvp[5] = item.mvp[10] = item.mvp[15] = 1;
    item.blend = gt2view::kBlendAlpha;
    items.push_back(item);
}

// The way to the Game Menu, with the buttons of what the player holds (page::controls), in the black under the map.
inline void AppendHint(gt2view::SceneRenderer& renderer, std::vector<gt2view::DrawItem>& items, uint32_t vertexBase) {
    const int W = int(renderer.Extent().width), H = int(renderer.Extent().height);
    if (W <= 0 || H <= 0) return;
    const double unit = std::min(H / 1080.0, W / 1440.0), drawn = std::clamp(unit, .2, 2.7);
    static rally::Board hint(8, 8, 1);
    static double made = 0;
    static page::Controls shown{};
    static gt2::lang::Language spoken{};
    if (made != drawn || shown != page::controls || spoken != gt2::lang::Current()) {
        using page::Controls;
        using rally::Board;
        const auto& font = rally::font::kBold;
        constexpr double kLine = 31, kRoom = 390; // as far as the words under the name; the space in "SELECT ": the button's own name, not the word of the menus
        double size = 26;
        std::string_view text = gt2::lang::Tr(page::controls == Controls::kKeyboard ? "{F10}  Game Menu" : page::controls == Controls::kOther ? "{SELECT } + {START}  Game Menu" : "{View} + {Start}  Game Menu");
        const auto line = [&](Board& c, bool draw) { // gives the width
            double at = 2;
            while (!text.empty()) {
                const size_t open = std::min(text.find('{'), text.size()), close = std::min(text.find('}', open), text.size());
                if (draw) c.Text(font, size, at, kLine, text.substr(0, open), rally::kWhite);
                at += Board::Width(font, size, text.substr(0, open));
                if (close == text.size()) break;
                const std::string_view key = page::Canvas::Label(text.substr(open + 1, close - open - 1));
                const double w = Board::Width(font, size * .8, key) + 24;
                if (draw) c.Plate(at + 3, 3, w, 38, rally::kWhite, 3), c.Text(font, size * .8, at + 3 + w / 2, kLine - 2, key, rally::kDark, 1);
                at += w + 10, text.remove_prefix(close + 1);
            }
            return at + 8;
        };
        const std::string_view whole = text;
        double width = line(hint, false);
        if (width > kRoom) size *= (kRoom - 60) / (width - 60), text = whole, width = line(hint, false);
        text = whole, hint = Board(width, 46, drawn), line(hint, true);
        made = drawn, shown = page::controls, spoken = gt2::lang::Current();
    }
    renderer.UploadExternalTexture(kTexels, uint32_t(hint.px.size()), hint.px.data()); // every frame, as above
    const double k = unit / drawn, right = W / 2.0 + 699 * unit, top = H / 2.0 + 428 * unit;
    const double left = std::round(right - hint.W * k), y0 = std::round(top);
    std::vector<gt2view::SceneVertex> vertices;
    for (int i : {0, 1, 2, 0, 2, 3}) {
        const double u = i == 1 || i == 2 ? hint.W : 0, v = i >= 2 ? hint.H : 0;
        gt2view::SceneVertex o{};
        o.pos[0] = float((left + u * k) / W * 2 - 1), o.pos[1] = float((y0 + v * k) / H * 2 - 1), o.pos[2] = 1;
        o.texel[0] = float(u), o.texel[1] = float(v);
        o.color[0] = o.color[1] = o.color[2] = 1;
        o.flags = gt2view::kTextured | gt2view::kExternalTexture | gt2view::kReconstructedUi | gt2view::kModelClampU | gt2view::kModelClampV;
        o.page = kTexels, o.clut = uint32_t(hint.W) | uint32_t(hint.H) << 16;
        vertices.push_back(o);
    }
    renderer.SetVertices(vertexBase, vertices);
    gt2view::DrawItem item;
    item.firstVertex = vertexBase, item.vertexCount = uint32_t(vertices.size());
    item.mvp[0] = item.mvp[5] = item.mvp[10] = item.mvp[15] = 1;
    item.blend = gt2view::kBlendAlpha;
    items.push_back(item);
}
} // namespace gt2game::title_caption

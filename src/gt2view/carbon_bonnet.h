#pragma once
#include <map>
#include <optional>
#include <span>
#include <vector>

#include "gt2export/car_mesh.h"
#include "gt2export/carbon_hood.h"
#include "gt2formats/car_texture.h"
#include "gt2formats/model_set.h"
#include "gt2formats/paint_delta.h"

// Ours: weight reduction stage 3 comes with a carbon bonnet (gt2export/carbon_hood.h), on GT2 and GT4 bodies alike.
namespace gt2view {

inline std::optional<gt2::carbon::Hood> FindBonnet(std::span<const gt2::CarMeshVertex> mesh, const gt2::CarTexture& texture) {
    std::vector<gt2::carbon::Triangle> triangles(mesh.size() / 3);
    for (size_t i = 0; i < triangles.size() * 3; i++) triangles[i / 3].pos[i % 3] = {mesh[i].pos[0], mesh[i].pos[1], mesh[i].pos[2]};
    if (texture.paints.empty()) return std::nullopt;
    const bool several = texture.paints.size() > 1;
    return gt2::carbon::Find(triangles, [&](size_t t, float b, float c) {
        const gt2::CarMeshVertex* v = &mesh[t * 3];
        gt2::carbon::Sample s;
        const auto shade = [&](size_t k, float full) { return uint8_t(std::min(255.f, full * (v->rawTexture ? 1.f : std::min(2.f, v->color[k] * 2)))); };
        if (!v->textured) {
            for (size_t k = 0; k < 3; k++) s.rgba[k] = shade(k, 127);
            s.rgba[3] = 255;
            return s;
        }
        const auto at = [&](size_t k) { return int(v[0].texel[k] * (1 - b - c) + v[1].texel[k] * b + v[2].texel[k] * c); };
        const size_t x = size_t(std::clamp(at(0), 0, gt2::CarTexture::kWidth - 1)), y = size_t(std::clamp(at(1), 0, gt2::CarTexture::kHeight - 1));
        const uint8_t index = texture.indices[y * gt2::CarTexture::kWidth + x];
        const uint16_t word = texture.paints[0].cluts[v->palette & 15][index];
        for (size_t k = 0; k < 3; k++) s.rgba[k] = shade(k, float((word >> (5 * k) & 31) * 255 / 31));
        s.rgba[3] = word ? 255 : 0;
        s.fixed = several && std::all_of(texture.paints.begin(), texture.paints.end(), [&](const auto& p) { return p.cluts[v->palette & 15][index] == word; });
        return s;
    });
}

// The bonnet's triangles once more, with the carbon texture (CarMeshVertex::carbon).
template <class Vertex>
std::vector<Vertex> CarbonCopy(const gt2::carbon::Hood& hood, std::span<const Vertex> mesh) {
    std::vector<Vertex> out;
    for (size_t i = 0; i + 2 < mesh.size(); i += 3) {
        std::array<std::array<float, 3>, 3> t{};
        for (size_t k = 0; k < 3; k++) t[k] = {mesh[i + k].pos[0], mesh[i + k].pos[1], mesh[i + k].pos[2]};
        if (!hood.Takes(t)) continue;
        for (size_t k = 0; k < 3; k++) {
            Vertex v = mesh[i + k];
            const auto uv = hood.Texel(v.pos);
            v.texel[0] = uv[0], v.texel[1] = uv[1];
            out.push_back(v);
        }
    }
    return out;
}

// What the bonnet is made of on a GT4 body: not the reflections drawn over the same places, lamps or glass.
inline bool BonnetSkin(const gt2::GltfMaterial& m) {
    return !m.reflection && m.nativeGt4Type != 2 && m.nativeDepthWrite && !m.lampStates && m.wheelAttachment < 0;
}

// The body says itself which of its triangles are the bonnet (330ci/make_e46_body.py).
inline bool NamedBonnet(const gt2::GltfMaterial& m) { return m.name.starts_with("bonnet"); }

// An imported GT4 body: a further image, and for each material on the bonnet a copy of it that shows the image.
inline bool AddCarbonBonnet(gt2::ModelSetCar& car) {
    if (car.nativeMaterials.empty()) return false;
    struct Place { const gt2::GltfPrimitive* primitive; size_t first; };
    std::vector<gt2::carbon::Triangle> triangles, panel;
    std::vector<Place> places;
    for (const auto& p : car.exterior.primitives)
        for (size_t i = 0; p.material >= 0 && i + 2 < p.indices.size(); i += 3) {
            const gt2::GltfMaterial& m = car.exterior.materials[size_t(p.material)];
            if (!BonnetSkin(m) && !(m.alphaBlend && !m.reflection && m.nativeGt4Type != 2)) break;
            gt2::carbon::Triangle t;
            for (size_t k = 0; k < 3; k++) t.pos[k] = p.vertices.at(p.indices[i + k]).position;
            triangles.push_back(t), places.push_back({&p, i});
            if (NamedBonnet(m)) panel.push_back(t);
        }
    std::map<int, std::vector<uint8_t>> fixed; // per image: the same in every paint
    const auto isFixed = [&](int image) -> const std::vector<uint8_t>& {
        auto [it, added] = fixed.try_emplace(image);
        if (added) {
            const gt2::PngImage& png = car.exterior.images[size_t(image)];
            it->second.assign(png.rgba.size() / 4, 1);
            int looked = 0;
            for (const auto& paint : car.paints) {
                const auto file = size_t(image) < car.imageNames[0].size() ? paint.find(car.imageNames[0][size_t(image)]) : paint.end();
                if (file == paint.end() || ++looked > 4) continue;
                const gt2::PngImage other = gt2::ReadPaintVariant(png, file->second.string());
                if (other.rgba.size() != png.rgba.size()) continue;
                for (size_t i = 0; i < it->second.size(); i++)
                    for (size_t k = 0; k < 3; k++) if (std::abs(int(other.rgba[i * 4 + k]) - int(png.rgba[i * 4 + k])) > 6) it->second[i] = 0;
            }
        }
        return it->second;
    };
    const bool several = std::any_of(car.paints.begin(), car.paints.end(), [](const auto& p) { return !p.empty(); });
    const auto hood = !panel.empty() ? gt2::carbon::FromPanel(triangles, panel) : gt2::carbon::Find(triangles, [&](size_t at, float b, float c) {
        const auto& p = *places[at].primitive;
        const auto& m = car.exterior.materials[size_t(p.material)];
        gt2::carbon::Sample s;
        s.rgba = {90, 90, 90, 255};
        s.fixed = several;
        if (m.baseColorImage < 0 || !p.hasUvs) return s;
        const gt2::PngImage& png = car.exterior.images[size_t(m.baseColorImage)];
        if (png.width <= 0 || png.height <= 0) return s;
        const gt2::GltfVertex* v[3];
        for (size_t k = 0; k < 3; k++) v[k] = &p.vertices[p.indices[places[at].first + k]];
        const auto texel = [&](size_t k, int size) {
            const float u = v[0]->uv[k] * (1 - b - c) + v[1]->uv[k] * b + v[2]->uv[k] * c;
            const bool clamp = k ? m.clampV : m.clampU;
            return std::clamp(int((clamp ? u : u - std::floor(u)) * float(size)), 0, size - 1);
        };
        const size_t i = size_t(texel(1, png.height)) * size_t(png.width) + size_t(texel(0, png.width));
        for (size_t k = 0; k < 3; k++) s.rgba[k] = png.rgba[i * 4 + k];
        s.rgba[3] = png.rgba[i * 4 + 3] > (m.alphaBlend ? 40 : 0) ? 255 : 0; // the alpha of the paint is its shine
        s.fixed = several && isFixed(m.baseColorImage)[i];
        if (m.alphaBlend) s.rgba[0] = s.rgba[1] = s.rgba[2] = 15, s.glass = true;
        return s;
    });
    if (!hood) return false;
    gt2::PngImage weave;
    weave.width = hood->width, weave.height = hood->depth;
    weave.rgba.reserve(hood->texels.size() * 4);
    // These bodies light their paint about twice as strongly, and the alpha is the shine: lacquered, but duller than paint.
    for (const uint32_t t : hood->texels)
        for (int k = 0; k < 4; k++) weave.rgba.push_back(k == 3 ? (t >> 24 ? 120 : 0) : uint8_t((t >> (8 * k) & 255) * 11 / 20));

    std::map<int, int> copies; // material -> its carbon copy, the same number in every mesh of the car
    const int image = int(car.exterior.images.size());
    const auto cover = [&](gt2::GltfMesh& mesh) {
        std::vector<gt2::GltfPrimitive> all; // each copy right behind its own, so that the reflections still come over it
        for (auto& source : mesh.primitives) {
            all.push_back(std::move(source));
            const gt2::GltfPrimitive p = all.back();
            if (p.material < 0) continue;
            const gt2::GltfMaterial& skin = car.nativeMaterials[size_t(p.material)];
            if (!BonnetSkin(skin) || skin.alphaBlend || (!panel.empty() && !NamedBonnet(skin))) continue;
            gt2::GltfPrimitive q;
            for (size_t i = 0; i + 2 < p.indices.size(); i += 3) {
                std::array<std::array<float, 3>, 3> t{};
                for (size_t k = 0; k < 3; k++) t[k] = p.vertices[p.indices[i + k]].position;
                if (panel.empty() && !hood->Takes(t)) continue;
                for (size_t k = 0; k < 3; k++) {
                    gt2::GltfVertex v = p.vertices[p.indices[i + k]];
                    const auto uv = hood->Texel(v.position.data());
                    v.uv = {uv[0] / float(hood->width), uv[1] / float(hood->depth)};
                    q.indices.push_back(uint32_t(q.vertices.size()));
                    q.vertices.push_back(v);
                }
            }
            if (q.vertices.empty()) continue;
            q.hasNormals = p.hasNormals, q.hasUvs = true, q.hasColors = p.hasColors, q.nodeName = p.nodeName;
            const auto [it, added] = copies.try_emplace(p.material, int(car.nativeMaterials.size()));
            if (added) {
                gt2::GltfMaterial m = car.nativeMaterials[size_t(p.material)];
                m.baseColorImage = image, m.clampU = m.clampV = true;
                m.nativeTextureFunction = 0, m.nativeTextureAlpha = 1;
                m.nativeAlphaFunc = 6, m.nativeAlphaRef = 0, m.nativeAlphaFail = 0; // only where the weave is
                car.nativeMaterials.push_back(m);
                for (auto& paint : car.nativePaintMaterials) paint.push_back(paint[size_t(p.material)]);
            }
            q.material = it->second;
            all.push_back(std::move(q));
        }
        mesh.primitives = std::move(all);
    };
    cover(car.exterior);
    if (!car.cockpit.primitives.empty()) cover(car.cockpit);
    for (gt2::GltfMesh* mesh : {&car.exterior, &car.cockpit, &car.lamps, &car.reflections, &car.attachments}) {
        if (mesh->materials.empty()) continue;
        for (size_t i = mesh->materials.size(); i < car.nativeMaterials.size(); i++) mesh->materials.push_back(car.nativeMaterials[i]);
        if (mesh == &car.exterior || mesh == &car.cockpit) mesh->images.push_back(weave);
    }
    for (auto& names : car.imageNames) if (!names.empty()) names.resize(size_t(image) + 1);
    return true;
}

} // namespace gt2view

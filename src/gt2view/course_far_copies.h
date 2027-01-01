#pragma once
// Some GT4 courses carry their ground twice: in detail, and once more in fewer, longer triangles for the distance. GT4 draws
// either of them by where the camera stands. We draw every model, and both lie at the same height, so the coarse asphalt
// came up through the fine one in patches that moved with the car. This finds the coarse copies, to be left out.
#include "gt2formats/gltf_reader.h"
#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <vector>
namespace gt2view {
constexpr float kFarCopyDrop = .75f; // metres; more than the coarse triangles stand out of the fine ground

// For every model: 0 = draw it, 2 = a coarse copy, leave it out, 1 = a copy that also has a good deal standing on its ground,
// of which the fine models may have nothing: draw it kFarCopyDrop lower.
inline std::vector<uint8_t> CourseFarCopies(const gt2::GltfMesh& mesh) {
    struct Face { const float* p[3]; int model; float area; bool up; };
    struct Ground { float area = 0, all = 0; std::vector<uint32_t> faces; };
    std::vector<Face> faces;
    std::vector<Ground> models;
    for (const auto& p : mesh.primitives) {
        if (p.courseSlot != 1 || p.courseModel < 0 || p.courseModel > 65535) continue;
        const auto* mat = p.material >= 0 ? &mesh.materials.at(size_t(p.material)) : nullptr;
        if (size_t(p.courseModel) >= models.size()) models.resize(size_t(p.courseModel) + 1);
        if (mat && mat->alphaBlend) continue;
        for (size_t i = 0; i + 2 < p.indices.size(); i += 3) {
            Face f{{p.vertices.at(p.indices[i]).position.data(), p.vertices.at(p.indices[i + 1]).position.data(), p.vertices.at(p.indices[i + 2]).position.data()}, p.courseModel, 0, false};
            const float ux = f.p[1][0] - f.p[0][0], uy = f.p[1][1] - f.p[0][1], uz = f.p[1][2] - f.p[0][2];
            const float vx = f.p[2][0] - f.p[0][0], vy = f.p[2][1] - f.p[0][1], vz = f.p[2][2] - f.p[0][2];
            const float nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx, length = std::sqrt(nx * nx + ny * ny + nz * nz);
            models[size_t(p.courseModel)].all += .5f * length;
            if (length < .02f || std::abs(ny) < .8f * length) continue; // ground only
            f.area = .5f * length, f.up = ny > 0;
            models[size_t(p.courseModel)].area += f.area;
            models[size_t(p.courseModel)].faces.push_back(uint32_t(faces.size()));
            faces.push_back(f);
        }
    }
    std::vector<uint8_t> copies(models.size(), 0);
    constexpr float kCell = 16;
    const auto key = [](int x, int z) { return (uint64_t(uint32_t(x)) << 32) | uint32_t(z); };
    const auto cell = [](float v) { return int(std::floor(v / kCell)); };
    std::unordered_map<uint64_t, std::vector<uint32_t>> grid;
    for (uint32_t i = 0; i < faces.size(); i++) {
        const auto& p = faces[i].p;
        const auto [x0, x1] = std::minmax({p[0][0], p[1][0], p[2][0]});
        const auto [z0, z1] = std::minmax({p[0][2], p[1][2], p[2][2]});
        if (x1 - x0 > 800 || z1 - z0 > 800) continue;
        for (int x = cell(x0); x <= cell(x1); x++) for (int z = cell(z0); z <= cell(z1); z++) grid[key(x, z)].push_back(i);
    }
    // Points spread evenly over every model's ground: which other models have ground at that height?
    constexpr int kPoints = 64;
    struct Hit { int model; float gap, mine, theirs; }; // gap > 0: this model lies above the other
    std::vector<std::vector<std::vector<Hit>>> seen(models.size());
    for (size_t m = 0; m < models.size(); m++) {
        if (models[m].area < 20) continue;
        seen[m].resize(kPoints);
        float passed = 0;
        size_t at = 0;
        for (int n = 0; n < kPoints; n++) {
            const float want = (float(n) + .5f) / kPoints * models[m].area;
            while (at + 1 < models[m].faces.size() && passed + faces[models[m].faces[at]].area < want) passed += faces[models[m].faces[at++]].area;
            const Face& f = faces[models[m].faces[at]];
            const float r = std::sqrt(std::fmod((float(n) + .5f) * .754877666f, 1.f)), s = std::fmod((float(n) + .5f) * .569840291f, 1.f);
            float q[3];
            for (int k = 0; k < 3; k++) q[k] = f.p[0][k] * (1 - r) + f.p[1][k] * r * (1 - s) + f.p[2][k] * r * s;
            const auto near = grid.find(key(cell(q[0]), cell(q[2])));
            if (near == grid.end()) continue;
            auto& hits = seen[m][size_t(n)];
            for (uint32_t i : near->second) {
                const Face& o = faces[i];
                if (o.model == int(m) || o.up != f.up) continue;
                const float ux = o.p[1][0] - o.p[0][0], uz = o.p[1][2] - o.p[0][2], vx = o.p[2][0] - o.p[0][0], vz = o.p[2][2] - o.p[0][2];
                const float det = ux * vz - uz * vx, x = q[0] - o.p[0][0], z = q[2] - o.p[0][2];
                if (std::abs(det) < 1e-6f) continue;
                const float a = (x * vz - z * vx) / det, b = (ux * z - uz * x) / det;
                if (a < 0 || b < 0 || a + b > 1) continue;
                const float gap = q[1] - (o.p[0][1] + a * (o.p[1][1] - o.p[0][1]) + b * (o.p[2][1] - o.p[0][1]));
                if (std::abs(gap) >= kFarCopyDrop) continue;
                const auto same = std::find_if(hits.begin(), hits.end(), [&](const Hit& h) { return h.model == o.model; });
                if (same == hits.end()) hits.push_back({o.model, gap, f.area, o.area});
                else if (std::abs(gap) < std::abs(same->gap)) *same = {o.model, gap, f.area, o.area};
            }
        }
    }
    // How much longer a model's triangles are than those it shares ground with. GT4 numbers the coarse models in one row,
    // so the neighbours in the numbering are asked too: a single field can be drawn the same way in both.
    std::vector<float> own(models.size(), 0), vote(models.size(), 0);
    std::vector<uint8_t> asked(models.size(), 0), far(models.size(), 0);
    for (size_t m = 0; m < models.size(); m++) {
        float sum = 0;
        int count = 0;
        for (const auto& hits : seen[m]) for (const Hit& h : hits) sum += std::log(h.mine / h.theirs), count++;
        if (count * 5 >= kPoints) own[m] = std::clamp(sum / float(count), -1.f, 1.f), asked[m] = 1;
    }
    for (size_t m = 0; m < models.size(); m++) {
        float sum = 0;
        int count = 0;
        for (size_t k = m < 5 ? 0 : m - 5; k < std::min(models.size(), m + 6); k++) if (asked[k]) sum += own[k], count++;
        vote[m] = count ? sum / float(count) : 0;
    }
    float total = 0;
    for (size_t m = 0; m < models.size(); m++) {
        float sum = 0;
        std::vector<float> gaps;
        for (const auto& hits : seen[m]) for (const Hit& h : hits) sum += vote[m] - vote[size_t(h.model)], gaps.push_back(h.gap);
        if (gaps.size() * 2 < kPoints || sum < .2f * float(gaps.size())) continue;
        // Ground that lies clearly over other ground all along is no copy of it.
        std::nth_element(gaps.begin(), gaps.begin() + long(gaps.size() / 2), gaps.end());
        if (gaps[gaps.size() / 2] > .2f) continue;
        far[m] = 1, total += models[m].area;
    }
    if (total < 20000) return copies; // a yard or a roof here and there, not a second course
    for (size_t m = 0; m < models.size(); m++) {
        if (!far[m]) continue;
        const auto points = std::count_if(seen[m].begin(), seen[m].end(), [&](const auto& hits) {
            return std::any_of(hits.begin(), hits.end(), [&](const Hit& h) { return !far[size_t(h.model)]; });
        });
        if (points * 10 >= kPoints * 9) copies[m] = models[m].area > .6f * models[m].all ? 2 : 1; // and nothing may be missing where it was
#ifdef FAR_COPIES_TRACE
        if (copies[m] != 2) std::printf(" %zu(%ld/%d, %.0f of %.0f m2)", m, long(points), kPoints, models[m].area, models[m].all);
#endif
    }
    return copies;
}
}

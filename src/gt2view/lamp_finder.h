#pragma once
// Ours: where the headlamps of a GT2 body are. The disc has every car twice, by day and with its lamps lit (.cno and
// .cnp); what is much brighter on the nose of the second is a lamp. LampFit::From only guesses from the car's shape.
#include <optional>

#include "gt2export/car_mesh.h"
#include "gt2formats/car_texture.h"
#include "gt2view/headlights.h"

namespace gt2view {
// The body's own nearest point to somebody ahead of it, straight in front of (x, y): metres towards the nose, or -9.
inline float NoseAt(std::span<const SceneVertex> body, float x, float y) {
    float best = -9;
    for (size_t i = 0; i + 2 < body.size(); i += 3) {
        const auto *a = body[i].pos, *b = body[i + 1].pos, *c = body[i + 2].pos;
        const float d = (b[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (b[1] - a[1]);
        if (std::abs(d) < 1e-7f) continue;
        const float u = ((x - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (y - a[1])) / d, v = ((b[0] - a[0]) * (y - a[1]) - (x - a[0]) * (b[1] - a[1])) / d;
        if (u < -.001f || v < -.001f || u + v > 1.001f) continue;
        best = std::max(best, -(a[2] + (b[2] - a[2]) * u + (c[2] - a[2]) * v));
    }
    return best;
}

// Turn the light the way the bodywork runs around the lamp, and bring it just clear of it: most lamps are slanted, and an
// upright disc would sink into the wing.
inline void LayOnGlass(LampFit& fit, std::span<const SceneVertex> body) {
    std::vector<std::array<float, 3>> points; // outwards, upwards, forwards from the lamp
    for (int i = -3; i <= 3; i++) for (int k = -2; k <= 2; k++)
        if (const float u = float(i) * .04f, v = float(k) * .025f, z = NoseAt(body, fit.offset + u, fit.height + v) - fit.nose; std::abs(z) < .25f) points.push_back({u, v, z});
    float n = float(points.size()), mean[3]{}, uu = 1e-4f, vv = 1e-4f, uv = 0, uz = 0, vz = 0;
    if (n < 6) { fit.nose += .008f; return; }
    for (const auto& p : points) for (size_t k = 0; k < 3; k++) mean[k] += p[k] / n;
    for (const auto& p : points) {
        const float u = p[0] - mean[0], v = p[1] - mean[1], z = p[2] - mean[2];
        uu += u * u, vv += v * v, uv += u * v, uz += u * z, vz += v * z;
    }
    const float d = uu * vv - uv * uv;
    if (d > 1e-9f) fit.lean = {std::clamp((uz * vv - vz * uv) / d, -1.2f, .4f), std::clamp((vz * uu - uz * uv) / d, -1.5f, .5f)};
    float clear = 0;
    for (const auto& p : points) clear = std::max(clear, p[2] - LampFit::Forward(fit.lean, p[0], p[1]));
    fit.nose += std::min(clear, .1f) + .012f;
}

// Put the lamps on the body: as high as `fit` has them, or lower, where the bodywork is no further back than `behind`.
// A guess above a low bonnet, and a pop-up lamp of a body that has it shut, would otherwise shine in the air.
inline LampFit SeatLamps(LampFit fit, std::span<const SceneVertex> body, float behind) {
    std::vector<SceneVertex> ahead;
    for (size_t i = 0; i + 2 < body.size(); i += 3) {
        float x0 = 9, x1 = -9, front = -9;
        for (size_t k = i; k < i + 3; k++) x0 = std::min(x0, body[k].pos[0]), x1 = std::max(x1, body[k].pos[0]), front = std::max(front, -body[k].pos[2]);
        if (x0 <= fit.offset + .13f && x1 >= fit.offset - .13f && front >= behind - .2f) ahead.insert(ahead.end(), body.begin() + std::ptrdiff_t(i), body.begin() + std::ptrdiff_t(i) + 3);
    }
    for (float y = fit.height; y > std::max(.2f, fit.height - .5f); y -= .01f)
        if (const float z = NoseAt(ahead, fit.offset, y); z >= behind) {
            fit.height = y, fit.nose = z;
            LayOnGlass(fit, ahead);
            return fit;
        }
    return fit;
}

// The lamps that light up between the two bodies, seated on `body` (the one that is drawn). Nothing if none do.
inline std::optional<LampFit> FindLamps(const gt2::CarTexture& day, const gt2::CarModel& nightModel, const gt2::CarTexture& night, std::span<const SceneVertex> body) {
    if (day.paints.empty() || night.paints.empty() || nightModel.lods.empty()) return {};
    gt2::CarMeshOptions options;
    options.wheels = false;
    const auto mesh = gt2::BuildCarMesh(nightModel, options);
    float front = 0;
    for (const auto& v : mesh) front = std::max(front, -v.pos[2]);
    const auto light = [](uint16_t c) { return (c & 31) * 3 + (c >> 5 & 31) * 6 + (c >> 10 & 31); }; // 0..310
    struct Row { float area = 0, x = 0, y = 0, z = 0; };
    std::vector<SceneVertex> nose; // of the body that is drawn
    for (size_t i = 0; i + 2 < body.size(); i += 3)
        if (std::min({body[i].pos[2], body[i + 1].pos[2], body[i + 2].pos[2]}) < -front + 1.2f) nose.insert(nose.end(), body.begin() + std::ptrdiff_t(i), body.begin() + std::ptrdiff_t(i) + 3);
    std::array<Row, 60> rows{}; // the lit spots by height, 2 cm each: fog lamps lie below the headlamps
    for (size_t i = 0; i + 2 < mesh.size(); i += 3) {
        const auto* t = &mesh[i];
        if (!t->textured || -(t[0].pos[2] + t[1].pos[2] + t[2].pos[2]) / 3 < front - .9f) continue;
        const float area = std::abs((t[1].pos[0] - t[0].pos[0]) * (t[2].pos[1] - t[0].pos[1]) - (t[2].pos[0] - t[0].pos[0]) * (t[1].pos[1] - t[0].pos[1])); // as seen from ahead
        // A pop-up lamp stands where the body by day has nothing: both pictures show it lit.
        float middle[3]{};
        for (int k = 0; k < 9; k++) middle[k % 3] += t[k / 3].pos[k % 3] / 3;
        const bool raised = middle[1] > .4f && -middle[2] > NoseAt(nose, middle[0], middle[1]) + .05f;
        constexpr int kSteps = 12;
        for (int a = 0; a < kSteps; a++) for (int b = 0; a + b < kSteps; b++) {
            const float u = (float(a) + .33f) / kSteps, v = (float(b) + .33f) / kSteps, w = 1 - u - v;
            const auto mix = [&](auto get) { return get(t[0]) * w + get(t[1]) * u + get(t[2]) * v; };
            const int s = int(mix([](const auto& p) { return p.texel[0]; })), r = int(mix([](const auto& p) { return p.texel[1]; }));
            if (s < 0 || r < 0 || s >= gt2::CarTexture::kWidth || r >= gt2::CarTexture::kHeight) continue;
            const size_t at = size_t(r) * gt2::CarTexture::kWidth + size_t(s);
            const uint16_t lit = night.paints[0].cluts[t->palette][night.indices[at]], dark = day.paints[0].cluts[t->palette][day.indices[at]];
            if (light(lit) < 200 || (!raised && light(lit) - light(dark) < 30)) continue;
            const float x = std::abs(mix([](const auto& p) { return p.pos[0]; })), y = mix([](const auto& p) { return p.pos[1]; });
            if (x < .2f || y < .2f || y >= 1.2f) continue;
            Row& row = rows[size_t(y / .02f)];
            row.area += area, row.x += area * x, row.y += area * y, row.z -= area * mix([](const auto& p) { return p.pos[2]; });
        }
    }
    Row best, run;
    for (const Row& row : rows) { // upwards: of two groups the higher one, unless it is a mere glint
        if (row.area > 0) run.area += row.area, run.x += row.x, run.y += row.y, run.z += row.z;
        else run = {};
        if (run.area > 0 && run.area >= best.area * .2f) best = run;
    }
    if (best.area < .02f || best.y < best.area * .29f) return {}; // a lamp this low is a fog lamp: the headlamps look the same in both pictures
    const LampFit fit{best.x / best.area, best.y / best.area, best.z / best.area};
    return SeatLamps(fit, nose, fit.nose - .15f); // .15: onto the lid of a pop-up lamp that is shut by day
}
} // namespace gt2view

#pragma once
// A picture of a 3D rim for the wheel shop's shelves, drawn from the rim itself: straight from outside, its lettering the right way round.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "gt2export/fitted_rims.h"

namespace gt2game {

// size x size, with alpha. The rim fills it but for a thin edge.
inline std::vector<uint32_t> DrawRim(const gt2::rims::Rim& rim, int size) {
    constexpr int kFine = 3; // samples across a pixel
    const int n = size * kFine;
    const float scale = n * .49f, middle = n / 2.f;
    std::vector<uint32_t> fine(size_t(n) * size_t(n), 0);
    std::vector<float> depth(fine.size(), -9.f);
    const auto wrap = [](int v, int w) { return (v % w + w) % w; };
    for (size_t t = 0; t + 3 <= rim.vertices.size(); t += 3) {
        const auto* v = &rim.vertices[t];
        const auto& image = rim.images[v->image];
        float x[3], y[3];
        for (int i = 0; i < 3; i++) x[i] = middle + v[i].z * scale, y[i] = middle - v[i].y * scale;
        const float area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
        if (std::abs(area) < 1e-6f) continue;
        const int x0 = std::max(0, int(std::min({x[0], x[1], x[2]}))), x1 = std::min(n - 1, int(std::max({x[0], x[1], x[2]})) + 1);
        const int y0 = std::max(0, int(std::min({y[0], y[1], y[2]}))), y1 = std::min(n - 1, int(std::max({y[0], y[1], y[2]})) + 1);
        for (int j = y0; j <= y1; j++)
            for (int i = x0; i <= x1; i++) {
                const float px = float(i) + .5f, py = float(j) + .5f;
                const float a = ((x[1] - px) * (y[2] - py) - (x[2] - px) * (y[1] - py)) / area, b = ((x[2] - px) * (y[0] - py) - (x[0] - px) * (y[2] - py)) / area, c = 1 - a - b;
                if (a < 0 || b < 0 || c < 0) continue;
                const size_t at = size_t(j) * size_t(n) + size_t(i);
                const float d = a * v[0].x + b * v[1].x + c * v[2].x;
                if (d <= depth[at]) continue;
                const float u = (a * v[0].u + b * v[1].u + c * v[2].u) * float(image.width) - .5f, w = (a * v[0].v + b * v[1].v + c * v[2].v) * float(image.height) - .5f;
                const int iu = int(std::floor(u)), iw = int(std::floor(w));
                float sum[4]{}; // between the texels
                for (int k = 0; k < 4; k++) {
                    const uint32_t q = rim.texels[image.first + uint32_t(wrap(iw + (k >> 1), int(image.height))) * image.width + uint32_t(wrap(iu + (k & 1), int(image.width)))];
                    const float weight = (k & 1 ? u - float(iu) : 1 - u + float(iu)) * (k & 2 ? w - float(iw) : 1 - w + float(iw)) * float(q >> 24) / 255.f;
                    sum[3] += weight;
                    for (int s = 0; s < 3; s++) sum[s] += weight * float(q >> s * 8 & 255);
                }
                if (sum[3] < .5f) continue;
                const float light = (a * v[0].shade + b * v[1].shade + c * v[2].shade) * 1.12f / sum[3];
                uint32_t out = 0xFF000000u;
                for (int s = 0; s < 3; s++) out |= uint32_t(std::min(255.f, sum[s] * light + 6)) << s * 8;
                fine[at] = out, depth[at] = d;
            }
    }
    std::vector<uint32_t> px(size_t(size) * size_t(size));
    for (int j = 0; j < size; j++)
        for (int i = 0; i < size; i++) {
            uint32_t sum[3]{}, hits = 0;
            for (int k = 0; k < kFine * kFine; k++) {
                const uint32_t q = fine[size_t(j * kFine + k / kFine) * size_t(n) + size_t(i * kFine + k % kFine)];
                if (!q) continue;
                hits++;
                for (int s = 0; s < 3; s++) sum[s] += q >> s * 8 & 255;
            }
            if (hits) px[size_t(j) * size_t(size) + size_t(i)] = sum[0] / hits | sum[1] / hits << 8 | sum[2] / hits << 16 | (hits * 255 / (kFine * kFine)) << 24;
        }
    return px;
}

} // namespace gt2game

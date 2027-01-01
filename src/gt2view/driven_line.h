#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <vector>

#include "gt2formats/course_data.h"

namespace gt2 {

// Where everyone drives: the racing line of a course (race list 6, straights and arcs) as points every 3 m or so, in
// world metres (x, z), and the distance of any point of the road from it.
class DrivenLine {
public:
    static constexpr float kFar = 30; // no line this far off

    DrivenLine() = default;
    explicit DrivenLine(const std::vector<TrackRaceRecord>& r) {
        for (size_t i = 0; i < r.size(); ++i) {
            const size_t first = points_.size();
            const auto& next = r[(i + 1) % r.size()];
            const float ax = float(r[i].x) / 4096, az = float(r[i].y) / -4096, dx = float(next.x) / 4096 - ax, dz = float(next.y) / -4096 - az;
            const float chord = std::hypot(dx, dz), radius = std::abs(float(r[i].radius) / 4096);
            if (chord < .01f || chord > 5000) continue;
            const int n = std::max(1, int(chord / 3));
            for (int k = 0; k < n; ++k) {
                const float t = float(k) / float(n), along = (t - .5f) * chord;
                float bulge = 0;
                if (r[i].type != 0 && radius > chord * .5f)
                    bulge = (std::sqrt(radius * radius - along * along) - std::sqrt(radius * radius - chord * chord * .25f)) * (r[i].radius > 0 ? 1.f : -1.f);
                points_.push_back({ax + dx * t - dz / chord * bulge, az + dz * t + dx / chord * bulge});
            }
            // A licence test or a hill climb ends somewhere else than it starts: no way back from the last point.
            if (i + 1 == r.size() && first > 1 && points_.size() > first + 1) {
                const auto &a = points_[first - 1], &b = points_[first], &c = points_[first + 1];
                const float in = std::atan2(b[1] - a[1], b[0] - a[0]), out = std::atan2(c[1] - b[1], c[0] - b[0]);
                if (std::abs(std::remainder(out - in, 6.2831853f)) > .7f && chord > 100) points_.resize(first + 1), open_ = true;
            }
        }
        for (size_t i = 0; i < points_.size(); ++i) cells_[Cell(points_[i][0], points_[i][1])].push_back(uint32_t(i));
    }
    const std::vector<std::array<float, 2>>& Points() const { return points_; }

    // Signed metres beside the line, kFar at most.
    float Beside(float x, float z) const {
        float best = kFar * kFar, side = kFar;
        for (int cx = -1; cx <= 1; ++cx) for (int cz = -1; cz <= 1; ++cz) {
            const auto cell = cells_.find(Cell(x + float(cx) * kCell, z + float(cz) * kCell));
            if (cell == cells_.end()) continue;
            for (const uint32_t i : cell->second) {
                if (open_ && i + 1 == points_.size()) continue;
                const auto &a = points_[i], &b = points_[(i + 1) % points_.size()];
                const float ex = b[0] - a[0], ez = b[1] - a[1], px = x - a[0], pz = z - a[1];
                const float t = std::clamp((px * ex + pz * ez) / std::max(ex * ex + ez * ez, 1e-6f), 0.f, 1.f), qx = px - ex * t, qz = pz - ez * t;
                const float d2 = qx * qx + qz * qz;
                if (d2 < best) best = d2, side = ex * pz - ez * px < 0 ? -std::sqrt(d2) : std::sqrt(d2);
            }
        }
        return side;
    }

private:
    static constexpr float kCell = 34;
    static uint64_t Cell(float x, float z) { return uint64_t(uint32_t(int32_t(std::floor(x / kCell)))) << 32 | uint32_t(int32_t(std::floor(z / kCell))); }
    std::vector<std::array<float, 2>> points_;
    bool open_ = false;
    std::unordered_map<uint64_t, std::vector<uint32_t>> cells_;
};

} // namespace gt2

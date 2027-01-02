#pragma once
// Ours: where a course runs under a roof, and how much of a tunnel it is there. From the course's own geometry, so it works for
// every course of both games without a list.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace gt2view {

class TunnelMap {
public:
    static constexpr float kStep = 3;       // metres between two points
    static constexpr float kGap = 9;        // a hole in the roof or a joint between two models does not end a tunnel
    static constexpr float kShortest = 12;  // a gantry or a footbridge has no echo
    static constexpr float kFull = 70;      // from this length on it is a whole tunnel
    static constexpr float kMouth = 15;     // metres inside until the echo is all there
    static constexpr float kOutside = 9;    // and outside, where it can already be heard
    struct Tunnel { float from = 0, length = 0, height = 0; };

    void Clear() { amount_.clear(), tunnels_.clear(); }
    // `roof` = metres from the road to what is above it at every point, 0 = the sky. `open`: the course is no circuit.
    void Set(const std::vector<float>& roof, bool open) {
        Clear();
        const size_t n = roof.size();
        amount_.assign(n, 0.f);
        if (n < 2) return;
        size_t first = 0; // a circuit starts under the sky, so that a tunnel over the finish line stays in one piece
        if (!open) while (first < n && roof[first] > 0) first++;
        if (first == n) first = 0;
        const size_t gap = size_t(kGap / kStep);
        for (size_t k = 0; k < n;) {
            if (roof[(first + k) % n] <= 0) { k++; continue; }
            size_t last = k;
            for (size_t j = k + 1; j < n && j - last <= gap + 1; j++) if (roof[(first + j) % n] > 0) last = j;
            Add(roof, (first + k) % n, last - k + 1, open);
            k = last + 1;
        }
    }
    // `along` = metres from the course's start.
    float At(float along) const {
        const size_t n = amount_.size();
        if (n < 2 || !std::isfinite(along)) return 0;
        const float round = float(n) * kStep, p = (along - std::floor(along / round) * round) / kStep;
        const size_t i = std::min(size_t(p), n - 1);
        return amount_[i] + (amount_[(i + 1) % n] - amount_[i]) * std::clamp(p - float(i), 0.f, 1.f);
    }
    const std::vector<Tunnel>& Tunnels() const { return tunnels_; }

private:
    void Add(const std::vector<float>& roof, size_t from, size_t count, bool open) {
        const size_t n = roof.size();
        const float length = float(count) * kStep;
        if (length < kShortest) return;
        float height = 0, covered = 0;
        for (size_t k = 0; k < count; k++) if (const float h = roof[(from + k) % n]; h > 0) height += h, covered++;
        height /= covered;
        tunnels_.push_back({float(from) * kStep, length, height});
        const float whole = .2f + .8f * std::clamp((length - kShortest) / (kFull - kShortest), 0.f, 1.f);
        const float high = std::clamp(1.3f - height / 20, .4f, 1.f); // far walls and roof give less back
        const int out = int(kOutside / kStep);
        for (int k = -out; k < int(count) + out; k++) {
            const int at = int(from) + k;
            if (open && (at < 0 || at >= int(n))) continue;
            const float inside = float(std::min(k, int(count) - 1 - k)) * kStep; // metres from the nearer mouth, negative outside
            const float edge = inside < 0 ? .35f * (1 + inside / (kOutside + kStep)) : .35f + .65f * std::min(inside / kMouth, 1.f);
            float& a = amount_[size_t((at + int(n)) % int(n))];
            a = std::max(a, whole * high * edge);
        }
    }
    std::vector<float> amount_;
    std::vector<Tunnel> tunnels_;
};

} // namespace gt2view

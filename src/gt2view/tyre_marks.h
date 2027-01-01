#pragma once
// Ours: the rubber that sliding tyres leave on the road. One strip per wheel of every car, laid on the track's own surface in
// world space, so that a finished strip is never touched again. A fixed number of pieces; the oldest fade and make room.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>
#include "gt2view/scene_types.h"

namespace gt2view {

class TyreMarks {
public:
    using Vec = std::array<float, 3>;
    struct Contact { // one wheel after a step of the race, metres
        Vec at{};                         // where the tyre meets the road
        float axleX = 1, axleZ = 0;       // the axle's direction over the ground, unit length
        float width = .19f, slide = 0;    // width of the tyre, TyreSlide() on asphalt; 0 = leaves nothing
    };
    static constexpr int kPieces = 64, kBlocks = SceneRendererState::kTyreMarkPieces / kPieces, kCorners = 18, kFading = 6;
    static constexpr uint32_t kBlockVertices = kPieces * kCorners;
    static_assert(kBlocks > kFading * 2 && SceneRendererState::kTyreMarkPieces % kPieces == 0);

    void Reset() {
        wheels_.clear();
        for (Block& block : blocks_) { block.dirty |= block.used > 0; block.used = 0; block.pieces.clear(); }
        head_ = 0, random_ = 1;
    }
    bool Empty() const { return std::all_of(blocks_.begin(), blocks_.end(), [](const Block& b) { return b.used == 0; }); }
    int Pieces() const { int n = 0; for (const Block& b : blocks_) n += b.used; return n; }

    // How dark a slide draws: nothing in a hard corner, all of it once the tyre is really sliding.
    static float Level(float slide) {
        const float t = std::clamp((slide - .16f) / .5f, 0.f, 1.f);
        return t * t * (3 - 2 * t);
    }

    // `height(point)` = the road under a point (its y), or a value far from it where there is no road. The strip is laid one step
    // late: between two steps the picture shows the car on its way to this one, and no mark may run ahead of its tyre.
    template <class Height> void Step(size_t wheel, const Contact& now, Height&& height) {
        if (wheel >= wheels_.size()) wheels_.resize(wheel + 1);
        Wheel& w = wheels_[wheel];
        const Contact c = w.waiting;
        const bool known = w.known;
        w.waiting = now, w.known = true;
        if (!known) return;
        const float level = Level(c.slide);
        if (!w.open) {
            if (level > 0) w.open = true, w.edge = false, w.last = c, w.level = 0;
            return;
        }
        const float dx = c.at[0] - w.last.at[0], dz = c.at[2] - w.last.at[2], moved = std::sqrt(dx * dx + dz * dz);
        if (moved > kJump || std::abs(c.at[1] - w.last.at[1]) > 1.5f) { w.open = false; return; } // put back on the road, a repaired car
        if (moved < (level > 0 ? kShortest : .05f)) { if (level <= 0) w.open = false; return; }
        const float nx = -dz / moved, nz = dx / moved; // to the side of the way the tyre goes
        const float along = std::abs(c.axleX * nx + c.axleZ * nz), across = std::sqrt(std::max(0.f, 1 - along * along));
        const float half = .5f * (c.width * along + kPatch * across);
        const auto edge = [&](const Contact& p, float side) {
            Vec v{p.at[0] + nx * side, p.at[1], p.at[2] + nz * side};
            const float y = height(Vec{v[0], v[1] + .2f, v[2]});
            if (std::abs(y - v[1]) < .5f) v[1] = y;
            v[1] += kLift;
            return v;
        };
        if (!w.edge) w.left = edge(w.last, -half), w.right = edge(w.last, half), w.edge = true;
        Piece piece{w.left, w.right, edge(c, -half), edge(c, half), w.level, level * (.82f + .18f * Random())};
        w.left = piece.left1, w.right = piece.right1, w.level = piece.to, w.last = c;
        Add(piece);
        if (level <= 0) w.open = false;
    }

    // What changed since the last picture goes to the card, then `draw(first, count, low, high)` for every run of pieces in use.
    template <class Renderer, class Draw> void Show(Renderer& renderer, Draw&& draw) {
        if (Empty() && !reserved_) return;
        if (!reserved_) renderer.SetVertices(SceneRendererState::kTyreMarkVertexBase, std::vector<SceneVertex>(size_t(kBlocks) * kBlockVertices)), reserved_ = true; // in one piece, so it never has to move
        for (int i = 0; i < kBlocks; i++) {
            Block& b = blocks_[size_t(i)];
            if (b.dirty && b.used) {
                std::vector<SceneVertex> out;
                out.reserve(size_t(b.used) * kCorners);
                const float share = Share(i);
                for (const Piece& p : b.pieces) Lay(p, share, out);
                renderer.SetVertices(First(i), out);
            }
            b.dirty = false;
            if (b.used) draw(First(i), uint32_t(b.used) * kCorners, b.low, b.high);
        }
    }

    // False when the whole box lies outside one side of the picture.
    static bool Visible(const Vec& low, const Vec& high, const float* vp) {
        int left = 0, right = 0, up = 0, down = 0, behind = 0;
        for (int k = 0; k < 8; k++) {
            const float p[3] = {k & 1 ? high[0] : low[0], k & 2 ? high[1] : low[1], k & 4 ? high[2] : low[2]};
            const auto row = [&](int r) { return vp[r] * p[0] + vp[4 + r] * p[1] + vp[8 + r] * p[2] + vp[12 + r]; };
            const float x = row(0), y = row(1), w = row(3);
            left += x < -w, right += x > w, up += y < -w, down += y > w, behind += w <= 0;
        }
        return left < 8 && right < 8 && up < 8 && down < 8 && behind < 8;
    }

private:
    static constexpr float kShortest = .45f, kJump = 6.f, kPatch = .14f, kLift = .012f, kDark = .17f;
    struct Piece { Vec left0, right0, left1, right1; float from = 0, to = 0; };
    struct Block { int used = 0; bool dirty = false; Vec low{}, high{}; std::vector<Piece> pieces; };
    struct Wheel { Contact waiting, last; Vec left{}, right{}; float level = 0; bool known = false, open = false, edge = false; };

    static uint32_t First(int block) { return SceneRendererState::kTyreMarkVertexBase + uint32_t(block) * kBlockVertices; }
    float Random() { random_ = random_ * 1664525u + 1013904223u; return float(random_ >> 16) / 65535.f; }
    // The blocks that are next to be overwritten are already paler.
    float Share(int block) const {
        const int ahead = (block - head_ + kBlocks) % kBlocks;
        return ahead == 0 || ahead > kFading ? 1.f : float(ahead) / (kFading + 1);
    }
    void Add(const Piece& piece) {
        if (blocks_[size_t(head_)].used == kPieces) {
            head_ = (head_ + 1) % kBlocks;
            blocks_[size_t(head_)].used = 0, blocks_[size_t(head_)].pieces.clear();
            for (int k = 1; k <= kFading; k++) blocks_[size_t((head_ + k) % kBlocks)].dirty = true;
        }
        Block& b = blocks_[size_t(head_)];
        if (b.used == 0) b.low = b.high = piece.left0;
        for (const Vec* v : {&piece.left0, &piece.right0, &piece.left1, &piece.right1})
            for (size_t k = 0; k < 3; k++) b.low[k] = std::min(b.low[k], (*v)[k]), b.high[k] = std::max(b.high[k], (*v)[k]);
        b.pieces.push_back(piece);
        b.used++, b.dirty = true;
    }
    static void Lay(const Piece& p, float share, std::vector<SceneVertex>& out) { // dark in the middle, soft at both sides
        constexpr float at[4] = {0, .22f, .78f, 1}, dark[4] = {0, 1, 1, 0};
        const auto corner = [&](int side, bool end) {
            const Vec &l = end ? p.left1 : p.left0, &r = end ? p.right1 : p.right0;
            SceneVertex v{};
            for (size_t k = 0; k < 3; k++) v.pos[k] = l[k] + (r[k] - l[k]) * at[side];
            v.color[0] = v.color[1] = v.color[2] = (end ? p.to : p.from) * share * dark[side] * kDark;
            v.flags = kCourseDecal; // stays above the road it lies on
            v.coverage = kTyreMark;
            return v;
        };
        for (int s = 0; s < 3; s++)
            for (const auto& [side, end] : {std::pair{s, false}, {s + 1, false}, {s + 1, true}, {s, false}, {s + 1, true}, {s, true}}) out.push_back(corner(side, end));
    }

    std::vector<Wheel> wheels_;
    std::array<Block, size_t(kBlocks)> blocks_{};
    int head_ = 0;
    uint32_t random_ = 1;
    bool reserved_ = false;
};

} // namespace gt2view

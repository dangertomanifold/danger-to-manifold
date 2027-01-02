#pragma once
// Ours: what a race gives the racing line (gt2view/racing_line.h), and how a view draws it. Shared with the split screen.
// The way and the speeds are those of the computer's drivers, worked out for the player's own car: its grip, its brakes, its
// tyres as they are now.
#include "game/sim/race_sim.h"
#include "gt2view/race_road_contact.h"
#include "gt2view/racing_line.h"

namespace gt2view {

class RaceLine {
public:
    void Reset() { ready_ = tried_ = placed_ = false, since_ = 0, before_.clear(), vertices_.clear(), shown_ = false; }

    // After every step of the race. `show` = RacingLine::Show.
    void Step(const sim::RaceSim& race, size_t car, bool pointToPoint, int show) {
        shown_ = false;
        const sim::CarBody& body = race.CarAt(car).body;
        if (!placed_) placed_ = true, start_ = {body.courseDistance / 65536.f, {body.position[0] / 4096.f, body.position[1] / -4096.f}, body.position[2] / 4096.f, uint16_t(body.chunkIndex)};
        if (show == RacingLine::kOff) return;
        if (body.finishFlag != 0 || body.raceState == 7) return;
        if (!tried_) tried_ = true, ready_ = Lay(race, body, pointToPoint);
        if (!ready_) return;
        if (!before_.empty()) LeaveStart(body.courseDistance / 65536.f);
        if (since_++ % 30 == 0) Limits(race, body), line_.Solve();
        vertices_ = line_.Build(float(body.courseDistance / 65536.), std::max(0.f, body.forwardSpeed / 4096.f), show);
        shown_ = !vertices_.empty(), sent_ = false;
    }
    // After the course and the tyre marks, before the cars. `place` = which of the two players.
    void Append(SceneRenderer& renderer, std::vector<DrawItem>& items, const float* vp, uint32_t place = 0) {
        if (!shown_) return;
        const uint32_t first = SceneRendererState::kRacingLineVertexBase + place * SceneRendererState::kRacingLineVertices, half = uint32_t(vertices_.size() / 2);
        if (!reserved_) renderer.SetVertices(first, std::vector<SceneVertex>(size_t(SceneRendererState::kRacingLineVertices))), reserved_ = true; // in one piece, so it never has to move
        if (!sent_) renderer.SetVertices(first, vertices_), sent_ = true;
        for (uint32_t pass = 0; pass < 2; pass++) {
            DrawItem item;
            item.firstVertex = first + pass * half, item.vertexCount = half;
            item.blend = pass == 0 ? 2 : 1; // B - F, B + F
            std::copy(vp, vp + 16, item.mvp);
            items.push_back(item);
        }
    }
    const RacingLine& Line() const { return line_; }

private:
    static constexpr int kLine = 6; // the main line of the lists
    static size_t SectionAt(const sim::RaceSectionList& list, int32_t distance) { // before the first one: still the last one
        size_t at = size_t(list.count - 1);
        for (int i = 0; i < list.count && list.sections[i].distance <= distance; i++) at = size_t(i);
        return at;
    }
    bool Lay(const sim::RaceSim& race, const sim::CarBody& body, bool open) {
        const sim::AiCourseData& course = race.Ai().course;
        const sim::RaceSectionList& list = course.lines[kLine];
        const double length = course.courseLength / 65536.;
        if (!list.sections || list.count < 2 || length < 30) return false;
        const int n = int(length / RacingLine::kStep);
        std::vector<RacingLine::Point> points(static_cast<size_t>(n));
        std::vector<std::array<float, 2>> at(static_cast<size_t>(n));
        sections_.assign(size_t(n), 0);
        int last = n;
        for (int i = 0; i < n; i++) {
            const int32_t distance = int32_t(int64_t(i) * int64_t(RacingLine::kStep * 65536));
            int32_t x = 0, y = 0;
            sections_[size_t(i)] = uint32_t(SectionAt(list, distance));
            if (!sim::LinePoint(course, kLine, int32_t(sections_[size_t(i)]), distance, x, y)) return false;
            at[size_t(i)] = {float(x / 4096.), float(y / -4096.)};
            if (open && distance > list.sections[list.count - 1].distance) last = std::min(last, i);
        }
        // The road under it, from the car onwards: each point starts from the height and the place of the one before, so a bridge
        // and the road below it stay apart.
        const int start = std::clamp(int(body.courseDistance / 65536. / RacingLine::kStep), 0, n - 1);
        Road(race, at, points, start, n, last, uint16_t(body.chunkIndex), body.position[2] / 4096.f);
        FromStart(race, at, points, last, open);
        line_.Set(std::move(points), open);
        since_ = 0;
        return true;
    }
    using Flat = std::array<float, 2>;
    static void Road(const sim::RaceSim& race, const std::vector<Flat>& at, std::vector<RacingLine::Point>& points, int start, int count, int last, uint16_t chunk, float height) {
        const int n = int(points.size());
        for (int k = 0; k < count; k++) {
            const int i = (start + k) % n, next = (i + 1) % n, before = (i + n - 1) % n;
            RacingLine::Point& p = points[size_t(i)];
            const auto &c = at[size_t(i)], &a = at[size_t(before)], &b = at[size_t(next)];
            float dx = b[0] - a[0], dz = b[1] - a[1];
            const float both = std::max(.01f, std::hypot(dx, dz));
            dx /= both, dz /= both;
            p.length = std::hypot(b[0] - c[0], b[1] - c[1]);
            const auto road = [&](float side, RacingLine::Vec& out) {
                sim::ContactQuery query{};
                query.chunkIndex = chunk;
                out = {c[0] - dz * side, height, c[1] + dx * side};
                query.x = int32_t(std::lround(out[0] * 65536.f)), query.height = int32_t(std::lround(height * 65536.f)), query.y = -int32_t(std::lround(out[2] * 65536.f));
                sim::QueryContact(race.Course().Surface(), query);
                if (query.surfaceHeight == sim::kNoSurfaceHeight) return false;
                chunk = query.chunkIndex, out[1] = query.surfaceHeight / 65536.f;
                return true;
            };
            p.road = i < last && p.length < RacingLine::kStep * 3 && road(-RacingLine::kHalfWidth, p.left) && road(RacingLine::kHalfWidth, p.right) &&
                     std::abs(p.left[1] - p.right[1]) < 1.3f; // the steepest banking, not the edge of a wall
            if (p.road) height = (p.left[1] + p.right[1]) / 2;
        }
    }
    // The first metres of the race start at the car's own place on the grid. What was there before waits in before_ for the next lap.
    void FromStart(const sim::RaceSim& race, std::vector<Flat> at, std::vector<RacingLine::Point>& points, int last, bool open) {
        const int n = int(points.size()), from = std::clamp(int(start_.distance / RacingLine::kStep), 0, n - 1);
        const auto side = [&](int i) { // across the road, to the right
            const Flat &a = at[size_t((i + n - 1) % n)], &b = at[size_t((i + 1) % n)];
            const float dx = b[0] - a[0], dz = b[1] - a[1], both = std::max(.01f, std::hypot(dx, dz));
            return Flat{-dz / both, dx / both};
        };
        const Flat s = side(from), &c = at[size_t(from)];
        const float aside = (start_.at[0] - c[0]) * s[0] + (start_.at[1] - c[1]) * s[1];
        const int count = int(RacingLine::StartLength(aside) / RacingLine::kStep) + 2;
        if (std::abs(aside) < .2f || std::abs(aside) > 20 || count * 4 > n) return;
        if (open && (from < 2 || from + count >= n)) return;
        std::vector<Flat> moved = at;
        for (int k = -2; k < count; k++) {
            const size_t i = size_t((from + k + n) % n);
            const Flat across = side(int(i));
            const float by = aside * RacingLine::StartShare(float(std::max(k, 0)) * RacingLine::kStep, aside);
            moved[i] = {at[i][0] + across[0] * by, at[i][1] + across[1] * by};
        }
        startFrom_ = (from + n - 1) % n;
        for (int k = 0; k <= count; k++) before_.push_back(points[size_t((startFrom_ + k) % n)]);
        Road(race, moved, points, startFrom_, count + 1, last, start_.chunk, start_.height);
    }
    void LeaveStart(float distance) { // once it is behind the car
        std::vector<RacingLine::Point>& points = line_.Points();
        const int n = int(points.size()), gone = (int(distance / RacingLine::kStep) - startFrom_ + n * 2) % n;
        if (gone <= int(before_.size()) || gone > n / 2) return;
        for (size_t k = 0; k < before_.size(); k++) points[(size_t(startFrom_) + k) % points.size()] = before_[k];
        before_.clear(), since_ = 0;
    }
    void Limits(const sim::RaceSim& race, const sim::CarBody& body) {
        const sim::AiContext& ai = race.Ai();
        const sim::RaceSectionList& list = ai.course.lines[kLine];
        std::vector<std::array<float, 2>> of(static_cast<size_t>(list.count)); // limit, braking
        constexpr int32_t kFrom = 40 * 4096;
        for (int i = 0; i < list.count; i++) {
            const sim::RaceSection& s = list.sections[i];
            of[size_t(i)] = {s.type > 0 && s.type < 3 ? sim::SectionTargetSpeed(body, list, i, ai.classTuning, ai.wear) / 4096.f : 999.f,
                             std::clamp(sim::BrakingDistance(ai, body, s, kFrom, 0) / 4096.f / (40 * 40), .01f, .5f)};
            if (of[size_t(i)][0] >= body.topSpeed / 4096.f) of[size_t(i)][0] = 999; // flat out
        }
        for (size_t i = 0; i < line_.Points().size(); i++) line_.Points()[i].limit = of[sections_[i]][0], line_.Points()[i].braking = of[sections_[i]][1];
    }

    RacingLine line_;
    struct { float distance; std::array<float, 2> at; float height; uint16_t chunk; } start_{}; // where the car stood when the race began
    std::vector<RacingLine::Point> before_; // the line itself where the way from the grid is drawn instead, until that is behind
    int startFrom_ = 0;
    std::vector<uint32_t> sections_;
    std::vector<SceneVertex> vertices_;
    bool tried_ = false, placed_ = false, ready_ = false, shown_ = false, sent_ = false, reserved_ = false;
    int since_ = 0;
};

} // namespace gt2view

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
    void Reset() { ready_ = tried_ = false, since_ = 0, vertices_.clear(), shown_ = false; }

    // After every step of the race. `show` = RacingLine::Show.
    void Step(const sim::RaceSim& race, size_t car, bool pointToPoint, int show) {
        shown_ = false;
        if (show == RacingLine::kOff) return;
        const sim::CarBody& body = race.CarAt(car).body;
        if (body.finishFlag != 0 || body.raceState == 7) return;
        if (!tried_) tried_ = true, ready_ = Lay(race, body, pointToPoint);
        if (!ready_) return;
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
        uint16_t chunk = uint16_t(body.chunkIndex);
        float height = body.position[2] / 4096.f;
        for (int k = 0; k < n; k++) {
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
        line_.Set(std::move(points), open);
        since_ = 0;
        return true;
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
    std::vector<uint32_t> sections_;
    std::vector<SceneVertex> vertices_;
    bool tried_ = false, ready_ = false, shown_ = false, sent_ = false, reserved_ = false;
    int since_ = 0;
};

} // namespace gt2view

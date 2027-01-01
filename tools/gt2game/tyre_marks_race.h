#pragma once
// Ours: what a race gives the tyre marks (gt2view/tyre_marks.h), and how a view draws them. Shared with the split screen.
#include <cmath>
#include <cstdlib>
#include "gt2view/particles.h"
#include "gt2view/race_road_contact.h"
#include "gt2view/smoke.h"
#include "gt2view/tyre_marks.h"

namespace gt2view {

inline void MarkRoad(TyreMarks& marks, const sim::RaceSim& race, size_t car, const SmokePool::CarInput& in) {
    const sim::CarBody& body = race.CarAt(car).body;
    sim::ContactNeighborhood nearby;
    const auto road = [&](const TyreMarks::Vec& p) { return p[1] - RaceRoadClearance(race.Course(), uint16_t(body.chunkIndex), p, &nearby); };
    for (size_t w = 0; w < 4; w++) {
        const sim::Wheel& wheel = body.wheels[w];
        const float x = in.wheels[w].x / 4096.f, y = (in.wheels[w].y - body.wheelRadius[w >> 1]) / 4096.f, z = in.wheels[w].z / 4096.f;
        const float point[3] = {x, y, z}, beside[3] = {x + 1, y, z};
        float at[3], axle[3];
        SmokePool::WorldPoint(in, point, at);
        SmokePool::WorldPoint(in, beside, axle);
        TyreMarks::Contact contact;
        contact.at = {at[0], at[1], at[2]};
        const float dx = axle[0] - at[0], dz = axle[2] - at[2], length = std::max(.01f, std::sqrt(dx * dx + dz * dz));
        contact.axleX = dx / length, contact.axleZ = dz / length;
        const bool touches = wheel.load > 0 && !(wheel.contactFlags & 1) && wheel.surface < 2; // asphalt and kerbs
        static const bool all = std::getenv("GT2_TEST_SMOKE") != nullptr; // as the smoke: every tyre of every car slides
        contact.slide = !touches ? 0.f : all ? 1.f : TyreSlide(wheel.slipRatio / 4096.f, wheel.slipAngle * 90.f / 0x400, std::abs(body.forwardSpeed) / 4096.f);
        marks.Step(car * 4 + w, contact, road);
    }
}

// After the course, before the cars: a subtractive pass like the cars' shadows. A dark sky leaves less to subtract from.
inline void AppendTyreMarks(TyreMarks& marks, SceneRenderer& renderer, std::vector<DrawItem>& items, const float* vp) {
    bool joined = false;
    marks.Show(renderer, [&](uint32_t first, uint32_t count, const TyreMarks::Vec& low, const TyreMarks::Vec& high) {
        if (!TyreMarks::Visible(low, high, vp)) return;
        if (joined && items.back().firstVertex + items.back().vertexCount == first) { items.back().vertexCount += count; return; }
        DrawItem item;
        item.firstVertex = first, item.vertexCount = count;
        item.blend = 2;
        std::copy(vp, vp + 16, item.mvp);
        items.push_back(item);
        joined = true;
    });
}

} // namespace gt2view

#pragma once
// Ours: the tunnels of the course being raced (gt2view/tunnel_map.h): walks along the course's own middle line and looks up.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <vector>
#include "game/sim/race_sim.h"
#include "gt2formats/track.h"
#include "gt2view/tunnel_map.h"

namespace gt2view {

// Metres from the road to the roof every TunnelMap::kStep metres, 0 = the sky. `roofHeight` = the lowest thing above a point of
// the world, above 1e29 for the sky (SceneAssets::RoofHeight). `road` takes a place, the chunk it is in and the height of the
// road just before it, and gives the height there: the line itself can lie metres under or over the road. The walk starts
// `from` metres along, where the road is at `height`.
template <class RoofHeight, class Road>
std::vector<float> RoofsAlong(const gt2::Track& track, double length, bool open, double from, float height, const RoofHeight& roofHeight, const Road& road) {
    struct Point { double along; std::array<double, 2> at; size_t chunk; };
    std::vector<Point> line;
    for (size_t i = 0; i < track.chunks.size(); i++) line.push_back({track.chunks[i].distance / 65536., {track.chunks[i].origin[0] / 65536., track.chunks[i].origin[2] / 65536.}, i});
    std::stable_sort(line.begin(), line.end(), [](const Point& a, const Point& b) { return a.along < b.along; });
    if (line.size() < 2 || length < 30) return {};
    if (!open) line.push_back({line.front().along + length, line.front().at, line.front().chunk});
    std::vector<float> roof(size_t(length / TunnelMap::kStep), 0.f);
    const size_t n = roof.size(), first = std::min(size_t(std::max(from, 0.) / TunnelMap::kStep), n - 1);
    for (size_t i = 0; i < n; i++) {
        const size_t here = (first + i) % n;
        const double along = double(here) * TunnelMap::kStep;
        const size_t k = size_t(std::clamp<std::ptrdiff_t>(std::upper_bound(line.begin(), line.end(), along, [](double d, const Point& p) { return d < p.along; }) - line.begin() - 1, 0, std::ptrdiff_t(line.size()) - 2));
        const Point &a = line[k], &b = line[k + 1];
        const double dx = b.at[0] - a.at[0], dz = b.at[1] - a.at[1], both = std::hypot(dx, dz);
        if (along < a.along || along > b.along || both < .01 || both > 120) continue;
        const double t = (along - a.along) / (b.along - a.along);
        const auto at = [&](double side) { return std::array<double, 2>{a.at[0] + dx * t - dz / both * side, a.at[1] + dz * t + dx / both * side}; };
        height = road(at(0), a.chunk, height);
        float sum = 0;
        int covered = 0;
        for (const double side : {-2.5, 0., 2.5}) { // from above the heads: a banked or a humped road is no roof
            const auto p = at(side);
            const float h = roofHeight(std::array<float, 3>{float(p[0]), height + 3.3f, float(p[1])}) - height;
            if (h < 22) sum += h, covered++; // higher up it is a bridge in the sky
        }
        if (covered >= 2) roof[here] = sum / float(covered);
    }
    return roof;
}

// Of a race that is set up, from the car on the grid onwards.
template <class RoofHeight>
TunnelMap TunnelsOf(const gt2::Track& track, const sim::RaceSim& race, double length, bool open, const RoofHeight& roofHeight) {
    const sim::CarBody& body = race.CarAt(0).body;
    const auto road = [&](const std::array<double, 2>& p, size_t chunk, float before) {
        sim::ContactQuery query{};
        query.chunkIndex = uint16_t(chunk);
        query.x = int32_t(std::lround(p[0] * 65536)), query.height = int32_t(std::lround(before * 65536.f)), query.y = -int32_t(std::lround(p[1] * 65536));
        sim::QueryContact(race.Course().Surface(), query);
        return query.surfaceHeight == sim::kNoSurfaceHeight ? before : query.surfaceHeight / 65536.f;
    };
    TunnelMap map;
    map.Set(RoofsAlong(track, length, open, body.courseDistance / 65536., body.position[2] / 4096.f, roofHeight, road), open);
    std::printf("tunnels: %zu", map.Tunnels().size());
    for (const auto& t : map.Tunnels()) std::printf(", %.0f m at %.0f m (%.1f m high)", t.length, t.from, t.height);
    std::printf("\n");
    return map;
}

} // namespace gt2view

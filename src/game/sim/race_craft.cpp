#include "game/sim/race_craft.h"

#include <algorithm>
#include <cmath>

#include "game/sim/cpu_variation.h"

namespace gt2::sim {
namespace {

constexpr int32_t kRacingLine = 6;
constexpr double kUnit = 1.0 / 4096, kFar = 1e9;

// How a driver behaves among others, by the persona's archetype (cpu_variation.cpp): metronome, bruiser, erratic, smooth, novice.
struct Manner {
    double room;      // m left beside another car
    double patience;  // s behind a car before it tries without being faster
    double attack;    // s of gap at which a pass is prepared
    double dive;      // corner speed on top when it goes for the inside
    bool covers;      // the inside, when somebody is close behind
};
constexpr Manner kManners[5] = {{.8, 2.0, 1.0, .004, true}, {.5, .8, 1.3, .015, true}, {.6, 1.2, 1.2, .010, false}, {1.0, 3.0, .9, 0, false}, {1.1, 4.0, .8, 0, false}};

// Easy opponents wait and leave the door open; hard ones do not wait, and all of them defend.
Manner MannerOf(const AiPersona& persona) {
    Manner m = kManners[persona.archetype % 5];
    if (persona.level == kCpuEasy) m.patience *= 2, m.attack *= .8, m.dive = 0, m.covers = false, m.room += .3;
    else if (persona.level == kCpuHard) m.patience *= .5, m.attack = std::max(m.attack, 1.2), m.dive = std::max(m.dive, .008), m.covers = true;
    return m;
}

bool PointOf(const AiCourseData& course, int32_t line, int32_t hint, int32_t distance, double& x, double& y) {
    const RaceSectionList& list = course.lines[line];
    if (list.sections == nullptr || list.count <= 0) return false;
    int32_t px = 0, py = 0;
    if (!LinePoint(course, line, std::min(hint, list.count - 1), distance, px, py)) return false;
    x = px * kUnit, y = py * kUnit;
    return true;
}

struct Range { double right = 0, left = 0; }; // m from the racing line

// How far the course's overtaking lines go to either side of the racing line.
Range RoadAt(const AiCourseData& course, int32_t hint, int32_t distance) {
    Range r;
    const int32_t wrapped = course.courseLength > 0 ? ((distance % course.courseLength) + course.courseLength) % course.courseLength : distance;
    for (const int32_t line : {1, 2}) {
        double x = 0, y = 0, lateral = 0;
        if (!PointOf(course, line, hint, wrapped, x, y)) continue;
        if (!LateralFromLine(course, kRacingLine, hint, wrapped, int32_t(std::lround(x / kUnit)), int32_t(std::lround(y / kUnit)), lateral) || std::abs(lateral) > 15) continue;
        r.left = std::max(r.left, lateral), r.right = std::min(r.right, lateral);
    }
    return r;
}

// The next corner of the racing line: +1 a left-hander, -1 a right-hander, 0 none within `reach` metres.
struct Corner { int side = 0; double away = kFar; int32_t section = -1; };
Corner NextCorner(const AiCourseData& course, const CarBody& body, double reach) {
    const RaceSectionList& list = course.lines[kRacingLine];
    Corner c;
    if (list.count <= 0) return c;
    const double length = course.courseLength / 65536.0;
    const int32_t from = std::min(int32_t(body.aiSection), list.count - 1);
    for (int32_t i = 0; i < list.count; i++) {
        const int32_t index = (from + i) % list.count;
        const RaceSection& s = list.sections[index];
        double away = (s.distance - body.courseDistance) / 65536.0;
        if (away < -length / 2) away += length;
        if (away > reach) break;
        if ((s.type == 1 || s.type == 2) && std::abs(s.curvature) * kUnit < 250) {
            c.side = s.curvature > 0 ? 1 : -1, c.away = std::max(away, 0.0), c.section = index;
            break;
        }
    }
    return c;
}

} // namespace

bool LateralFromLine(const AiCourseData& course, int32_t line, int32_t hint, int32_t distance, int32_t x, int32_t y, double& lateral) {
    double x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    if (!PointOf(course, line, hint, distance, x0, y0) || !PointOf(course, line, hint, distance + 0x20000, x1, y1)) return false;
    const double dx = x1 - x0, dy = y1 - y0, n = std::hypot(dx, dy);
    if (n < .1) return false;
    lateral = (dx * (y * kUnit - y0) - dy * (x * kUnit - x0)) / n;
    return true;
}

void RaceCraft::Update(const AiContext& context, std::span<const CarBody* const> cars, std::span<const AiPersona* const> personas, const RaceFlags& flags, double dt) {
    if (states_.size() != cars.size()) Reset(cars.size());
    const AiCourseData& course = context.course;
    const double length = course.courseLength / 65536.0;
    if (length <= 0 || course.lines[kRacingLine].sections == nullptr) {
        orders_.assign(cars.size(), {});
        return;
    }
    for (size_t i = 0; i < cars.size(); i++) {
        const CarBody& b = *cars[i];
        RaceCraftCar& c = seen_[i];
        c = {};
        c.distance = b.courseDistance / 65536.0, c.speed = b.forwardSpeed * kUnit;
        c.front = b.frontExtent * kUnit, c.rear = b.rearExtent * kUnit, c.width = b.width * kUnit;
        const int32_t hint = b.aiLine == kRacingLine ? int32_t(b.aiSection) : 0;
        c.racing = b.contactType == 0 && b.raceState == 0 && b.aiLine != 3 && b.aiLine != 4 &&
                   LateralFromLine(course, kRacingLine, hint, b.courseDistance, b.position[0], b.position[1], c.lateral) && std::abs(c.lateral) < 40;
        c.drives = c.racing && personas[i] != nullptr && int8_t(b.controlClass) != 0 && b.finishFlag == 0 && b.aiRecovery == 0;
    }
    std::vector<RaceCraftCar> near;
    for (size_t i = 0; i < cars.size(); i++) {
        const CarBody& body = *cars[i];
        near = seen_;
        RaceCraftCar& me = near[i];
        RaceCraftState& s = states_[i];
        AiCraft& order = orders_[i];
        order = {};
        if (!me.drives) {
            s = {};
            continue;
        }
        const AiPersona& persona = *personas[i];
        const Manner manner = MannerOf(persona);
        const int32_t hint = body.aiLine == kRacingLine ? int32_t(body.aiSection) : 0;
        const double v = std::max(me.speed, 0.0);
        Range road = RoadAt(course, hint, body.courseDistance);
        const Range later = RoadAt(course, hint, body.courseDistance + int32_t(std::max(15.0, v) * 65536));
        road = {std::max(road.right, later.right), std::min(road.left, later.left)};
        if (!s.set) s.target = s.follow = me.lateral, s.drift = 0, s.set = true;
        // Every car cuts in and runs wide of the line much alike: the places of the others count from there, not from the line.
        s.follow += (s.target - s.follow) * std::min(1.0, dt / .5);
        s.drift += (me.lateral - s.follow - s.drift) * std::min(1.0, dt / .25);
        for (RaceCraftCar& c : near) c.lateral -= s.drift;
        const Corner corner = NextCorner(course, body, std::clamp(v * 5, 60.0, 300.0));
        const bool straight = body.aiPreviousType == 0 && corner.away > 5;

        // Who is where: `gap` runs from bumper to bumper, `along` from centre to centre.
        const auto along = [&](size_t k) { return std::remainder(near[k].distance - me.distance, length); };
        int ahead = -1, behind = -1;
        double gapAhead = kFar, gapBehind = kFar;
        for (size_t k = 0; k < cars.size(); k++) {
            if (k == i || !near[k].racing) continue;
            const double d = along(k), across = std::abs(near[k].lateral - me.lateral);
            if (d > 0 && across < 6) {
                const double gap = d - near[k].rear - me.front;
                if (gap > -1 && gap < gapAhead) gapAhead = gap, ahead = int(k);
            } else if (d < 0 && across < 8) {
                const double gap = -d - near[k].front - me.rear;
                if (gap > -1 && gap < gapBehind) gapBehind = gap, behind = int(k);
            }
        }
        const auto apart = [&](size_t k) { return (near[k].width + me.width) / 2 + manner.room + .5; };

        double want = 0, cap = kFar, pace = 1;
        if (s.hold > 0) s.hold--;
        // ---- the car ahead: follow in its slipstream, then pass
        const double closing = ahead >= 0 ? v - near[size_t(ahead)].speed : 0;
        const bool close = ahead >= 0 && gapAhead < std::max({8.0, v * manner.attack, closing * 3.5});
        s.stuck = close && ahead == s.rival ? s.stuck + 1 : 0;
        if (!close && s.side != 0 && s.hold == 0) s.side = 0, s.rival = -1;
        if (close) {
            const RaceCraftCar& other = near[size_t(ahead)];
            // Under a yellow flag only a car that hardly moves is passed; behind any other it stays in line.
            const bool held = flags.Holds(i) && other.speed > 10;
            if (held) s.side = 0, s.hold = 0;
            const bool ready = closing > .5 || s.stuck * dt > manner.patience || other.speed < 15;
            if (ahead != s.rival) s.rival = ahead, s.side = 0;
            if (s.hold == 0 && !held) {
                double best = kFar;
                int side = 0;
                for (const int which : {1, -1}) {
                    const double place = other.lateral + which * apart(size_t(ahead));
                    if (place > road.left + .6 || place < road.right - .6) continue;
                    bool taken = false;
                    for (size_t k = 0; k < cars.size(); k++) {
                        if (k == i || int(k) == ahead || !near[k].racing) continue;
                        const double d = along(k);
                        taken |= d > -me.rear - near[k].front - 2 && d < gapAhead + 12 && std::abs(near[k].lateral - place) < apart(k) - .2;
                    }
                    if (taken) continue;
                    double cost = std::abs(place - me.lateral);
                    if (corner.side != 0) cost += (corner.side == which ? -2.5 : 1.0) * std::clamp(1.5 - corner.away / 200, 0.0, 1.0);
                    if (which == s.side) cost -= 1.5;
                    if (cost < best) best = cost, side = which;
                }
                if (ready || s.side != 0) {
                    if (side != s.side) s.hold = int(1.2 / dt);
                    s.side = side;
                }
            }
            if (s.side != 0) {
                want = other.lateral + s.side * apart(size_t(ahead));
                if (corner.side == s.side && corner.away < 120) pace += manner.dive;
            } else if ((straight || held) && gapAhead > 3) {
                want = other.lateral; // the tow
            }
            // Not into the back of it: with room to spare on the brakes, unless the paths are already clear of each other.
            const double clear = std::abs(other.lateral - me.lateral) - (other.width + me.width) / 2;
            const double limit = std::sqrt(std::max(0.0, other.speed * other.speed + 2 * 3.5 * std::max(0.0, gapAhead - 2.0))) + (gapAhead > 2.0 ? .4 : -.6);
            // On its way out: it may keep the speed that brings it alongside only once there is room.
            const double sideways = std::clamp(v / 14.0, .6, 3.2) * (straight ? 1 : .7);
            const double run = s.side != 0 ? other.speed + std::max(0.0, gapAhead - 1) / std::max(.15, (.3 - clear) / sideways) : 0;
            if (clear < .25 || held) cap = std::min(cap, std::max(limit, run));
        }
        // ---- the car behind: cover the inside, once for a corner and before anybody is alongside
        if (s.side == 0 && manner.covers && behind >= 0 && corner.side != 0 && corner.away > 40 && corner.away < 250 && s.covered != corner.section) {
            const RaceCraftCar& other = near[size_t(behind)];
            if (gapBehind > 2 && gapBehind < std::max(6.0, v * .6) && other.speed > v - .5) {
                s.covered = corner.section;
                s.cover = corner.side > 0 ? road.left * .7 : road.right * .7;
            }
        }
        if (s.cover != 0) {
            if (corner.section != s.covered || corner.away <= 0) s.cover = 0;
            else if (s.side == 0) want = s.cover;
        }
        // ---- a mistake: too fast into the corner, and wide out of it
        const int32_t section = corner.section;
        if (persona.error > 0 && section >= 0 && corner.away < 60) {
            const uint32_t roll = CpuVariationRng(persona.seed, persona.car, uint32_t(body.lap) ^ 0x33CC33CCu, CpuVariationPurpose::kError, uint32_t(section)) & 0xFFF;
            const int32_t chance = std::min<int32_t>(0x200, persona.error * (gapBehind < v * .5 ? 2 : 1));
            if (int32_t(roll) < chance) {
                pace += .03;
                if (s.side == 0) want -= corner.side * 1.2;
            }
        }
        // ---- beside another car: leave it its room, whatever was planned
        double low = std::min(road.right, 0.0), high = std::max(road.left, 0.0);
        bool squeezed = false;
        double beside = kFar;
        for (size_t k = 0; k < cars.size(); k++) {
            if (k == i || !near[k].racing) continue;
            const RaceCraftCar& other = near[k];
            const double d = along(k), room = apart(k) - .2;
            const double nose = me.front + other.rear + 2.0, tail = me.rear + other.front + 2.0;
            const double drift = std::clamp(other.speed - v, 0.0, 8.0); // somebody faster arrives alongside
            if (d > nose || d < -tail - drift * .8) continue;
            if (std::abs(other.lateral - me.lateral) < .8 && std::abs(d) > (me.front + other.rear) * .8) continue; // in line, not beside
            const double push = .7 * std::max(0.0, room - std::abs(other.lateral - me.lateral));
            if (me.lateral >= other.lateral) low = std::max(low, other.lateral + room + push);
            else high = std::min(high, other.lateral - room - push);
            if (d > 2.0 && std::abs(other.lateral - me.lateral) < room - manner.room + .5) squeezed = true, beside = std::min(beside, other.speed - .5);
        }
        constexpr double edge = .2;
        if (low > high) low = high = (low + high) / 2;
        const double right = std::min(road.right - edge, 0.0), left = std::max(road.left + edge, 0.0); // the road wins over the neighbour
        want = std::clamp(want, std::clamp(low, right, left), std::clamp(high, right, left));
        if (squeezed) cap = std::min(cap, std::max(8.0, beside));

        const double rate = std::clamp(v / 14.0, .6, 3.2) * (straight ? 1 : .7) * dt;
        s.target += std::clamp(want - s.target, -rate, rate);
        const bool turning = body.aiPreviousType != 0 || corner.away < 80;
        if (turning) pace -= std::min(.06, .008 * std::abs(s.target));
        order.active = true;
        order.lateral = int32_t(std::lround(s.target / kUnit));
        order.speedCap = cap < 500 ? int32_t(std::lround(std::max(cap, 3.0) / kUnit)) : 0x7FFFFFFF;
        order.pace = int16_t(std::lround(0x1000 * pace));
    }
}

} // namespace gt2::sim

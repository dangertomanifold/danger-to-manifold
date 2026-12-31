#include "game/sim/pit_lane.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "game/sim/ai_driver.h"
#include "game/sim/race_sim.h"

namespace gt2::sim {
namespace {
constexpr int kStep = 4, kReach = 900; // m
constexpr double kMetre = 4096;
struct Point { double x = 0, y = 0; };
double Apart(Point a, Point b) { return std::hypot(a.x - b.x, a.y - b.y); }
// The nearest point of a line from its points around one of them. The two lines count their metres on their own, so the points
// of one distance are not always side by side.
template <typename At> Point Nearest(At&& at, int count, int around, Point p) {
    Point best = at(std::clamp(around, 0, count - 1));
    double least = Apart(best, p);
    for (int i = std::max(around - 8, 0); i < std::min(around + 8, count - 1); i++) {
        const Point a = at(i), b = at(i + 1);
        const double dx = b.x - a.x, dy = b.y - a.y, square = dx * dx + dy * dy;
        const double t = square > 0 ? std::clamp(((p.x - a.x) * dx + (p.y - a.y) * dy) / square, 0.0, 1.0) : 0;
        const Point q{a.x + dx * t, a.y + dy * t};
        if (Apart(q, p) < least) least = Apart(q, p), best = q;
    }
    return best;
}
int64_t PastLine(int32_t distance, int32_t length) { return distance < length / 2 ? int64_t(distance) + length : distance; }
} // namespace

PitLane FindPitLane(const RaceCourseData& data, int32_t courseLength) {
    PitLane result;
    AiCourseData course;
    course.courseLength = courseLength;
    for (int line : {3, 6}) {
        const auto& list = data.sections[size_t(line)];
        if (list.empty()) return result;
        course.lines[line] = {int32_t(list.size()), list.data()};
    }
    const double length = courseLength / 65536.0;
    const int reach = std::min(kReach, int(length * .45)) / kStep;
    const auto at = [&](int line, int step) {
        const int32_t d = int32_t(std::lround(std::remainder(double(step * kStep), length) * 65536));
        int32_t x = 0, y = 0;
        LinePoint(course, line, 0, d < 0 ? d + courseLength : d, x, y);
        return Point{x / kMetre, y / kMetre};
    };
    std::vector<Point> lane(size_t(2 * reach + 1)), road(lane.size());
    std::vector<double> gap(lane.size());
    for (int i = -reach; i <= reach; i++) {
        const size_t k = size_t(i + reach);
        lane[k] = at(3, i), road[k] = at(6, i);
    }
    for (size_t k = 0; k < gap.size(); k++)
        gap[k] = Apart(lane[k], Nearest([&](int i) { return road[size_t(i)]; }, int(road.size()), int(k), lane[k]));
    const auto gapAt = [&](int step) { return gap[size_t(std::clamp(step, -reach, reach) + reach)]; };

    // The lane runs beside the start straight: the widest place near the line, then both ways while it stays apart.
    int widest = 0;
    for (int i = -200 / kStep; i <= 200 / kStep; i++) if (gapAt(i) > gapAt(widest)) widest = i;
    const double wide = gapAt(widest);
    if (wide < 12) return result;
    int from = widest, to = widest;
    for (int i = from; i > -reach && i > from - 60 / kStep; i--) // over a short dip, where the racing line crosses over
        if (gapAt(i) > 9) from = i;
    while (to < reach && gapAt(to + 1) > 6) to++;
    to = std::min(to, 640 / kStep);
    if ((to - from) * kStep < 210) return result;
    int turnOff = from, back = to;
    while (turnOff > -reach && gapAt(turnOff) > 2.5) turnOff--;
    // Early enough to brake for the lane's own bends, the AI looks no further than the line it follows.
    turnOff = std::max(-reach + 1, std::min(turnOff - 160 / kStep, from - 240 / kStep));
    while (turnOff > -reach && gapAt(turnOff) > 2.5) turnOff--;
    while (back < reach && gapAt(back) > 3) back++;
    back = std::max(back, to + 40 / kStep);
    if (turnOff <= -reach || back >= reach) return result;

    // The six boxes at the start line, as far as the lane's length lets them.
    const int entry = from * kStep, exit = to * kStep;
    const double slow = entry + 40, spacing = std::clamp((exit - slow - 40 - 40 - 45) / 5.0, 12.0, 16.0);
    const double first = std::clamp(-2.5 * spacing, slow + 40, std::max(slow + 40, exit - 45 - 5 * spacing));
    std::vector<double> places = {double(turnOff * kStep), double(entry), slow};
    for (int box = 0; box < 6; box++) places.push_back(first + box * spacing);
    places.insert(places.end(), {places.back() + 30, double(exit), double(back * kStep)});
    const auto between = [&](double metres) {
        const double t = metres / kStep;
        const int step = int(std::floor(t));
        const Point a = lane[size_t(step + reach)], b = lane[size_t(step + 1 + reach)];
        return Point{a.x + (b.x - a.x) * (t - step), a.y + (b.y - a.y) * (t - step)};
    };
    for (size_t i = 0; i < places.size(); i++) {
        const Point p = between(places[i]);
        const Point n = between(std::min(places[i] + 4, double((reach - 1) * kStep)));
        TrackRaceRecord record{};
        record.x = int32_t(std::lround(p.x * kMetre)), record.y = int32_t(std::lround(p.y * kMetre));
        // Forward = (-sin, cos) of the heading, as LinePoint's arcs have it.
        record.heading = int32_t(std::lround(std::atan2(p.x - n.x, n.y - p.y) * 4096 / (2 * std::numbers::pi))) & 0xFFF;
        result.records.push_back(record);
    }
    result.entry = int32_t(std::lround((entry + length) * 65536));
    result.limits.push_back({result.entry - 25 * 65536, result.entry + 50 * 65536, int32_t(15 * kMetre)});
    const auto& line = data.sections[3];
    for (size_t i = 0; i < line.size(); i++) {
        const double radius = std::abs(line[i].curvature) / kMetre;
        const int64_t begin = PastLine(line[i].distance, courseLength), end = PastLine(line[(i + 1) % line.size()].distance, courseLength);
        if (line[i].type == 0 || radius > 38 || radius < 1 || begin < result.entry - 100 * 65536 || begin > (exit + length) * 65536 || end < begin) continue;
        result.limits.push_back({int32_t(begin - 5 * 65536), int32_t(end), int32_t(std::max(std::sqrt(5.5 * radius), 7.0) * kMetre)});
    }
    for (int i = from - 40 / kStep; i <= to; i++) {
        const size_t k = size_t(i + reach);
        result.samples.push_back({int32_t(std::lround((i * kStep + length) * 65536)), int32_t(std::lround(lane[k].x * kMetre)), int32_t(std::lround(lane[k].y * kMetre)),
                                  int32_t(std::lround(road[k].x * kMetre)), int32_t(std::lround(road[k].y * kMetre))});
    }
    return result;
}

int32_t PitEntrySpeed(const std::vector<PitLimit>& limits, int32_t courseLength, int32_t distance) {
    const int64_t d = PastLine(distance, courseLength);
    double least = 1e9;
    for (const PitLimit& limit : limits) {
        if (d > limit.to) continue;
        const double left = std::max(double(limit.from - d) / 65536, 0.0), speed = limit.speed / kMetre;
        least = std::min(least, std::sqrt(speed * speed + 2 * 5.5 * left));
    }
    return least > 1e4 ? INT32_MAX : int32_t(least * kMetre);
}

bool NearPitLane(const std::vector<PitSample>& samples, int32_t courseLength, int32_t distance) {
    const int64_t d = PastLine(distance, courseLength);
    return !samples.empty() && d >= samples.front().distance && d <= samples.back().distance;
}

namespace {
struct Across { double car, gap; }; // m from the racing line, on the way to the lane
Across Place(const std::vector<PitSample>& samples, int32_t courseLength, int32_t distance, int32_t x, int32_t y) {
    const int count = int(samples.size()), around = int((PastLine(distance, courseLength) - samples.front().distance) / (kStep * 65536));
    const Point car{x / kMetre, y / kMetre};
    const Point lane = Nearest([&](int i) { return Point{samples[size_t(i)].laneX / kMetre, samples[size_t(i)].laneY / kMetre}; }, count, around, car);
    const Point road = Nearest([&](int i) { return Point{samples[size_t(i)].x / kMetre, samples[size_t(i)].y / kMetre}; }, count, around, lane);
    const double dx = lane.x - road.x, dy = lane.y - road.y, gap = std::max(std::hypot(dx, dy), .01);
    return {((car.x - road.x) * dx + (car.y - road.y) * dy) / gap, gap};
}
} // namespace

bool InPitLane(const std::vector<PitSample>& samples, int32_t courseLength, int32_t distance, int32_t x, int32_t y) {
    if (!NearPitLane(samples, courseLength, distance)) return false;
    const Across a = Place(samples, courseLength, distance, x, y);
    return a.car > a.gap * .625 && a.car > a.gap - 4.5;
}

bool MissedPitLane(const std::vector<PitSample>& samples, int32_t entry, int32_t courseLength, int32_t distance, int32_t x, int32_t y) {
    const int64_t d = PastLine(distance, courseLength);
    if (!NearPitLane(samples, courseLength, distance) || d < entry + 110 * 65536 || d > entry + 150 * 65536) return false;
    const Across a = Place(samples, courseLength, distance, x, y);
    return a.car < a.gap - 4.6;
}

} // namespace gt2::sim

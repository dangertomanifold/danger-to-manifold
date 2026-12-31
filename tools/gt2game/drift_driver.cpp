#include "drift_driver.h"

#include <algorithm>
#include <cmath>

#include "game/sim/street_physics.h"

using namespace gt2;

namespace gt2game::drift {
namespace {
constexpr double kDegrees = 57.29577951308232, kStep = Driver::kEvery / 30.;
double Turn(double degrees) { return degrees - 360 * std::floor((degrees + 180) / 360); } // -180..180
} // namespace

uint8_t LooseRear(const sim::CarBody& body) { return body.driveType == 0 ? 120 : 84; }

const Driver::Point& Driver::At(double metres) const {
    const double n = double(line_.size());
    double at = metres / length_ * n;
    at -= std::floor(at / n) * n;
    return line_[std::min(line_.size() - 1, size_t(at))];
}

void Driver::Start(const sim::RaceSim& race, size_t car) {
    car_ = car, stick_ = want_ = 0, handbrake_ = stuck_ = back_ = 0, since_ = 1000, step_ = 0, pad_ = {}, pad_.steerAxis = 0x80;
    const auto& course = race.Ai().course;
    length_ = course.courseLength / 65536.;
    line_.clear();
    if (length_ < 50) return;
    line_.resize(size_t(length_));
    const size_t n = line_.size();
    for (size_t i = 0; i < n; i++) {
        int32_t x = 0, y = 0;
        sim::LinePoint(course, 6, 0, int32_t(double(i) / double(n) * course.courseLength), x, y);
        line_[i].x = x / 4096., line_[i].y = y / 4096.;
    }
    std::vector<double> raw(n);
    for (size_t i = 0; i < n; i++) {
        const Point &a = line_[(i + n - 12) % n], &b = line_[i], &c = line_[(i + 12) % n];
        const double ux = b.x - a.x, uy = b.y - a.y, vx = c.x - b.x, vy = c.y - b.y;
        const double sides = std::hypot(ux, uy) * std::hypot(vx, vy) * std::hypot(c.x - a.x, c.y - a.y);
        raw[i] = sides > 1e-6 ? 2 * (ux * vy - uy * vx) / sides : 0;
    }
    for (size_t i = 0; i < n; i++) { // over 20 m
        double sum = 0;
        for (size_t k = 0; k <= 20; k++) sum += raw[(i + n + k - 10) % n];
        line_[i].bend = sum / 21;
        line_[i].pace = std::min(80., std::sqrt(style_.grip * 9.81 / std::max(std::abs(line_[i].bend), 1e-4)));
    }
    for (size_t round = 0; round < 2 * n; round++) { // the pace before a corner: what is left of the brakes in a slide
        const size_t i = (2 * n - 1 - round) % n;
        const double next = line_[(i + 1) % n].pace;
        line_[i].pace = std::min(line_[i].pace, std::sqrt(next * next + 2 * 6. * length_ / double(n)));
    }
}

LogicalPad Driver::Pad(const sim::RaceSim& race, std::span<const uint16_t, 16> pedals) {
    if (step_++ % kEvery != 0) return pad_;
    const Hands hands = Drive(race);
    const auto pedal = [&](double want, uint16_t before) { // of the sixteen places a pedal has, the nearest
        size_t best = 0;
        for (size_t i = 1; i < pedals.size(); i++)
            if (std::abs(pedals[i] / 4096. - want) < std::abs(pedals[best] / 4096. - want)) best = i;
        const size_t held = before >> 4;
        return uint16_t((want > .02 && want < .98 && std::abs(pedals[held] / 4096. - want) < .06 ? held : best) << 4);
    };
    pad_.analog = 1 | 4 | 8;
    pad_.steerAxis = uint16_t(std::clamp(128 - int(std::lround(hands.stick * 32)) * 4, 0, 255));
    pad_.throttle = pedal(hands.gas, pad_.throttle), pad_.brake = pedal(hands.brake, pad_.brake);
    pad_.buttons = (hands.handbrake ? kPadHandbrake : 0) | (hands.back ? kPadReverse : 0);
    return pad_;
}

Driver::Hands Driver::Drive(const sim::RaceSim& race) {
    const sim::CarBody& body = race.CarAt(car_).body;
    if (!Ready()) return {};
    const double u = body.forwardSpeed / 4096., v = body.lateralSpeed / 4096., speed = std::hypot(u, v);
    const double yaw = body.yawRate / 128. * 360 / 4096; // degrees a second, left positive
    const double angle = -sim::street::DriftAngle(body);
    // The nearest point of the line: the distance the game counts can be some metres off, more than a slow car looks ahead.
    double at = body.courseDistance / 65536., nearest = 1e18;
    for (int m = -40; m <= 40; m += 2) {
        const Point& p = At(body.courseDistance / 65536. + m);
        const double dx = p.x - body.position[0] / 4096., dy = p.y - body.position[1] / 4096.;
        if (dx * dx + dy * dy < nearest) nearest = dx * dx + dy * dy, at = body.courseDistance / 65536. + m;
    }
    since_ += kEvery;

    const double reach = 7 + speed * .3;
    const Point& to = At(at + reach);
    const double dx = to.x - body.position[0] / 4096., dy = to.y - body.position[1] / 4096.;
    const double fx = body.basis[0][0] / 4096., fy = body.basis[0][1] / 4096.;
    const double pointed = std::atan2(fx * dy - fy * dx, fx * dx + fy * dy) * kDegrees; // the point from the nose, left positive

    // Stuck against something, or turned round: back off with the wheels the other way.
    stuck_ = speed < 1.5 && race.HoldFrames() == 0 && body.raceState == 0 ? stuck_ + kEvery : 0;
    if (stuck_ > 45) back_ = 50, stuck_ = 0;
    if (back_ > 0) {
        back_ = std::abs(pointed) < 25 ? 0 : back_ - kEvery, want_ = 0, stick_ = pointed > 0 ? -1 : 1;
        return {.stick = stick_, .back = true};
    }

    if (race.HoldFrames() == 0 && speed < 9 && std::abs(pointed) > 45) { // turned away: round on full lock, at a walk
        want_ = 0, stick_ = pointed > 0 ? 1 : -1;
        return {.stick = stick_, .gas = u < 4 ? .5 : 0, .brake = u < -1 || u > 7 ? .5 : 0};
    }

    // The angle: into the corner that comes within a second, or that the car is in; on a straight none.
    double strongest = 0;
    for (double m = 0; m <= 6 + speed * .9; m += 3) {
        const double bend = At(at + m).bend * (1 - .5 * m / (6 + speed * .9));
        if (std::abs(bend) > std::abs(strongest)) strongest = bend;
    }
    const double hard = std::clamp((std::abs(strongest) - 1 / 260.) / (1 / 90. - 1 / 260.), 0., 1.);
    double want = (strongest > 0 ? 1 : -1) * style_.angle * std::sqrt(hard);
    if (speed < 7) want = 0;
    want_ += std::clamp(want - want_, -90 * kStep, 90 * kStep);

    // Where to: the way the car moves, not the way it points, is led to a point of the line ahead.
    const double off = Turn(pointed + angle);                                         // from the way it moves
    const double bendRate = 2 * speed * std::sin(std::clamp(off, -80., 80.) / kDegrees) / reach * kDegrees;
    const double yawWant = std::clamp(bendRate + (want_ - angle) * 1.5, -110., 110.);

    // The front wheels: the way they move, and slip angle for the yaw that is missing.
    double wheel = 0;
    if (speed > 3) wheel = -angle + std::atan2(1.3 * yaw / kDegrees, std::max(u, 3.)) * kDegrees + std::clamp((yawWant - yaw) * .4, -13., 13.);
    else wheel = pointed;
    const double slide = sim::street::Slide(body);
    const double units = wheel * 4096 / 360, front = (body.wheels[0].slipAngle + body.wheels[1].slipAngle) / 2.;
    const double centre = u < 3 ? 0 : front * sim::street::kCaster * slide;
    const double side = units > centre ? std::max(20., body.steerLimitPos - centre) : std::max(20., centre - body.steerLimitNeg);
    double stick = std::clamp((units - centre) / side, -1., 1.);
    const double against = stick * front > 0 ? slide : 0, x = std::abs(stick); // the stick is finer in the middle (street::Steer)
    const double inverse = against > .999 ? x : (-against + std::sqrt(against * against + 4 * (1 - against) * x)) / (2 * (1 - against));
    stick = std::copysign(inverse, stick);
    stick_ += std::clamp(stick - stick_, -.55, .55);

    // The pedals: the pace of the corner, and the gas that keeps the rear wheels loose.
    const double pace = At(at + speed * .2).pace, more = pace - speed;
    const double inside = want_ < 0 ? -angle : angle, aim = std::abs(want_);
    double gas = std::clamp(.45 + more * .15, 0., 1.);
    if (aim > 8) gas = std::clamp(.55 + (aim - inside) * .025 + more * .1, .1, 1.);
    if (inside > aim + 15) gas = std::min(gas, .25);
    double brake = more < -1.5 ? std::clamp((-more - 1.5) * .12, 0., .9) : 0;
    if (brake > 0 && inside < 12) gas = 0;
    // The handbrake opens the slide.
    if (handbrake_ > 0) handbrake_ -= kEvery;
    else if (aim > 15 && inside < 9 && speed > 9 && since_ > 40 && off * want_ > -4 * aim) handbrake_ = 12, since_ = 0;
    if (inside > aim * .7) handbrake_ = 0;
    if (handbrake_ > 0) gas = 0;
    seen = {want_, angle, off, pace * 3.6, speed * 3.6};
    return {std::clamp(stick_, -1., 1.), gas, brake, handbrake_ > 0};
}
} // namespace gt2game::drift

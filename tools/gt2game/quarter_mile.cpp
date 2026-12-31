#include "quarter_mile.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>

#include "game/sim/race_sim.h"
#include "race_common.h"

namespace gt2game::quarter {
using namespace gt2;
namespace {
constexpr double kStepMs = 100 / 3.0; // the race clock: +100 a step, 1/3000 s
constexpr double kMaxSeconds = 90;    // after the green light
// The perfect run waits as long as this at every try and under the lights (Duel): the revs swing a little round the plan's,
// and with the same wait they are the same at the start.
constexpr int kPerfectWait = Duel::kSteps * 3 / 2, kPerfectHold = Duel::kSteps / 2 + kPerfectWait + 3 * Duel::kSteps; // steps

RaceOptions StandingStart(const RaceOptions& options, const RaceData& data) {
    RaceOptions o = options;
    o.aiPlayer = false, o.laps = 1, o.countdown = true;
    o.manual = data.transmissions.empty() ? options.manual : data.transmissions[0] != 0;
    return o;
}

// The wheelspin of the driven axle that spins more, in slips of the most grip (1 = the grip's peak).
double Spin(const sim::CarBody& b) {
    double most = 0;
    for (size_t w = 0; w < 4; w++) {
        const size_t axle = w >> 1;
        if ((b.driveType == 1 && axle != 0) || ((b.driveType == 0 || b.driveType == 5) && axle != 1)) continue;
        const sim::Wheel& wheel = b.wheels[w];
        const int peak = -b.tyres[axle].peakSlipRatioNeg;
        if (wheel.load != 0 && peak > 0) most = std::max(most, -wheel.slipRatio / double(peak));
    }
    return most;
}
} // namespace

namespace {
double Place(const sim::RaceSim& race, size_t car = 0) { // metres along the course; the grid lies before the line
    const int32_t at = race.CarAt(car).body.courseDistance, length = race.Course().Extras().courseLength;
    return (at > length / 2 ? at - length : at) / 65536.0;
}
} // namespace

int32_t FinishMark(const RaceData& data, const RaceOptions& options) {
    sim::RaceSim race;
    SetupRace(race, data, 1, StandingStart(options, data));
    sim::PadRecord pad{};
    race.Step(&pad);
    return int32_t(std::lround((Place(race) + kMetres) * 65536));
}

const char* NameOf(Who who) { return who == Who::kYou ? "You" : who == Who::kDriver ? "B-Spec" : "Perfect"; }
std::string NoteOf(Who who) { return who == Who::kPerfect ? "" : NameOf(who); }
Who WhoOf(const std::string& note) { return note == NameOf(Who::kYou) ? Who::kYou : note == NameOf(Who::kDriver) ? Who::kDriver : Who::kPerfect; }

Driven DriveLike(const Plan& perfect, double skill, uint32_t seed) {
    const double miss = 1 - std::clamp(skill, 0., 1.);
    const auto random = [&] { // 0..1
        seed = seed * 1664525u + 1013904223u;
        return (seed >> 16) / 65535.;
    };
    random();
    Driven d{perfect, 5 + int(std::lround(8 * miss + 3 * random()))};
    const double revs = random() < .5 ? -1 : 1; // too few, or too many
    d.plan.launchRpm = int(perfect.launchRpm * (1 + revs * miss * (.1 + .3 * random())));
    d.plan.spin = perfect.spin * (1 + miss * 2 * random());
    for (double& shift : d.plan.shift) shift *= 1 - miss * (.03 + .15 * random());
    return d;
}

void Pilot::Watch(const sim::RaceSim& race) {
    held_ = race.HoldFrames() > 0 || wait_, clock_ = race.RaceClock(), watched_ = true;
    gear_ = race.CarAt(car_).body.gear, rpm_ = race.CarAt(car_).body.engineRpm;
    if (held_) run_.plan.launchRpm = rpm_;
}

LogicalPad Pilot::Pad(const sim::RaceSim& race) {
    const sim::CarBody& b = race.CarAt(car_).body;
    LogicalPad pad;
    pad.analog = 4 | 1; // the pedal and the wheel by degrees
    pad.steerAxis = 0x80;
    held_ = race.HoldFrames() > 0 || wait_, clock_ = race.RaceClock(), watched_ = false;
    if (run_.finished) return pad; // over the line: off the throttle, it rolls on
    int pedal;
    if (held_) {
        pedal = std::clamp(int(std::lround(8 + (run_.plan.launchRpm - b.engineRpm) / 150.0)), 0, 15);
        sinceShift_ = 0; // high revs at the start are no reason to change gear at once
    } else {
        // Full throttle, less of it while the wheels spin more than allowed.
        const double over = Spin(b) - run_.plan.spin;
        pedal = std::clamp(int(std::lround(15 - 12 * std::max(0.0, over) / std::max(.5, run_.plan.spin))), 0, 15);
        sinceShift_++;
        if (b.gear >= 1 && b.gear < b.forwardGears && sinceShift_ > 6 && b.engineRpm >= run_.plan.shift[std::min<size_t>(size_t(b.gear), run_.plan.shift.size()) - 1] * b.revLimitRpm && b.transmissionMode == 1) {
            pad.buttons |= kPadShiftUp, sinceShift_ = 0;
            run_.shifts.push_back({int32_t(clock_ / 3), b.gear, b.engineRpm});
        }
    }
    pad.throttle = uint16_t(pedal << 4);
    return pad;
}

void Pilot::After(const sim::RaceSim& race) {
    if (run_.finished) return;
    const sim::CarBody& b = race.CarAt(car_).body;
    const double at = Place(race, car_), kmh = b.forwardSpeed / 4096.0 * 3.6, clock = clock_ / 3.0;
    const auto pose = race.Pose(car_);
    const double x = pose.worldPosition[0] / 65536.0, z = pose.worldPosition[2] / 65536.0;
    if (held_) {
        start_ = at_ = at, startX_ = x, startZ_ = z, heading_ = b.heading, kmh_ = kmh;
        return;
    }
    if (watched_ && gear_ >= 1 && b.gear > gear_) run_.shifts.push_back({int32_t(clock_ / 3), gear_, rpm_});
    const double angle = heading_ * 6.283185307 / 4096;
    run_.drift = std::max(run_.drift, std::abs((x - startX_) * std::cos(angle) - (z - startZ_) * std::sin(angle)));
    if (run_.to100 < 0 && kmh >= 100) run_.to100 = int32_t(std::lround(clock + kStepMs * (100 - kmh_) / std::max(1e-6, kmh - kmh_)));
    for (; mark_ < kMarks.size() && at - start_ >= kMarks[mark_]; mark_++) {
        const double part = (start_ + kMarks[mark_] - at_) / std::max(1e-9, at - at_);
        run_.ms[mark_] = int32_t(clock + kStepMs * part), run_.kmh[mark_] = kmh_ + (kmh - kmh_) * part;
    }
    at_ = at, kmh_ = kmh, run_.gear = b.gear;
    run_.finished = mark_ == kMarks.size();
}

Run Drive(const RaceData& data, const RaceOptions& options, const std::array<uint16_t, 16>& pedals, const Plan& plan) {
    sim::RaceSim race;
    SetupRace(race, data, 1, StandingStart(options, data));
    ReplayDriver driver; // the pads take the same way as those of a race
    driver.pedalTable = pedals;
    driver.StartRecording(data.constants.gameMode);
    driver.Attach(race);
    race.Shell().State().hold = kPerfectHold * 2; // fields
    Pilot pilot(plan);
    while (!pilot.Result().finished && race.RaceClock() / 3 < kMaxSeconds * 1000) {
        driver.pad = pilot.Pad(race);
        sim::PadRecord unused{};
        race.Step(&unused);
        pilot.After(race);
    }
    race.SetPadSource(nullptr, nullptr);
    return pilot.Result();
}

Run Quick(const RaceData& data, const RaceOptions& options, const std::array<uint16_t, 16>& pedals) {
    Run best;
    int limit = 6000;
    {
        sim::RaceSim race;
        SetupRace(race, data, 1, StandingStart(options, data));
        limit = race.CarAt(0).body.revLimitRpm;
    }
    for (double revs : {.45, .65, .9})
        for (double spin : {1., 2.}) {
            Plan plan;
            plan.launchRpm = int(limit * revs), plan.spin = spin;
            Run r = Drive(data, options, pedals, plan);
            if (r.finished && (!best.finished || r.Time() < best.Time())) best = std::move(r);
        }
    return best;
}

Duel::Duel(const Plan& rival, int reactionSteps, uint32_t seed, const std::array<uint16_t, 16>& pedals)
    : cars_{Pilot(Plan{}), Pilot(rival, 1)}, plan_(rival), reaction_(reactionSteps), seed_(seed), pedals_(pedals) { Reset(); }

Duel::Duel(const std::array<uint16_t, 16>& pedals, uint32_t seed) : Duel(Plan{}, 0, seed, pedals) { alone_ = true, Reset(); }

void Duel::Drive(Who who, const Driven& driven) { who_ = who, driven_ = driven; }

void Duel::Reset() {
    seed_ = seed_ * 1664525u + 1013904223u;
    wait_ = kSteps + int((seed_ >> 16) % kSteps);              // nobody can count it off
    if (alone_ && who_ != Who::kYou) wait_ = kPerfectWait;   // the same plan makes the same time
    cars_ = {Pilot(who_ == Who::kYou ? Plan{} : driven_.plan), Pilot(plan_, 1)};
    light_ = Light::kStage, red_ = open_ = false, away_ = {}, at_ = {}, clock_ = {};
    step_ = tree_ = green_ = still_ = 0;
}

sim::PadRecord Duel::Before(sim::RaceSim& race, LogicalPad& player) {
    constexpr int kAmber = kSteps;         // a second between two lights, a calm count
    constexpr uint16_t kHeld = 100;        // fields of the shell's hold: it does not run out while we wait
    auto& shell = race.Shell().State();
    const bool itself = who_ != Who::kYou;
    bool brake = itself || (player.wheel ? player.brake >= 256 : player.analog & 8 ? player.brake >= 64 : (player.buttons & kPadBrake) != 0); // a quarter of the way
    if (light_ < Light::kAmber1) {
        still_ = brake ? still_ + 1 : 0;   // not at the line yet, or gone from it again
        light_ = still_ >= kSteps / 2 ? Light::kReady : Light::kStage;
        if (light_ == Light::kReady && still_ >= kSteps / 2 + wait_) light_ = Light::kAmber1, tree_ = step_, shell.startTimer = 420;
        else shell.startTimer = 480;
    } else if (light_ < Light::kGreen) {
        const int lamp = (step_ - tree_) / kAmber;
        const bool changes = (step_ - tree_) % kAmber == 0;
        if (lamp >= 3) light_ = Light::kGreen, green_ = step_, shell.startTimer = 240; // the shell sounds the lights and starts the music
        else if (changes) light_ = Light(int(Light::kAmber1) + lamp), shell.startTimer = lamp == 1 ? 360 : 300;
        else shell.startTimer = 290;
    }
    if (itself) brake = light_ != Light::kGreen || step_ < green_ + driven_.reaction;
    const auto go = [&](int car) { away_[car] = true, at_[car] = step_, clock_[car] = open_ && !alone_ ? int32_t(race.RaceClock() / 3) : 0, open_ = true; };
    if (!away_[0] && !brake && light_ >= Light::kAmber1) red_ = light_ != Light::kGreen, go(0);
    if (!alone_ && !away_[1] && light_ == Light::kGreen && step_ >= green_ + reaction_) go(1);
    if (light_ == Light::kGreen) open_ = true; // the clock runs from the green light, or from the first car
    if (alone_) { // the race's own hold keeps the car, and its clock starts with it: the times are those of Drive
        open_ = away_[0];
        shell.hold = open_ ? uint16_t(std::min<int>(shell.hold, 2)) : kHeld;
    } else shell.hold = open_ ? uint16_t(std::min<int>(shell.hold, 2)) : kHeld;
    race.HoldCars(alone_ ? 0u : (away_[0] ? 0u : 1u) | (away_[1] ? 0u : 2u));
    for (int car = 0; car < 2; car++) cars_[car].Hold(!away_[car]);
    if (!away_[0] || !brake) player.brake = 0, player.buttons &= ~kPadBrake; // the line holds the car; a pedal on its way up would drag
    if (itself || cars_[0].Result().finished) player = cars_[0].Pad(race); // behind the line it rolls out
    else cars_[0].Watch(race);
    if (alone_) return {};
    return PadOfFrame(FrameOfPad(cars_[1].Pad(race)), pedals_);
}

void Duel::After(sim::RaceSim& race) {
    cars_[0].After(race);
    if (!alone_) cars_[1].After(race);
    step_++;
}

Run Duel::Result(int car) const {
    Run r = cars_[car].Result();
    for (int32_t& ms : r.ms) if (ms > 0) ms -= clock_[car];
    if (r.to100 > 0) r.to100 -= clock_[car];
    for (auto& s : r.shifts) s.ms -= clock_[car];
    return r;
}

Run Best(const RaceData& data, const RaceOptions& options, const std::array<uint16_t, 16>& pedals) {
    const auto time = [](const Run& r) { return r.Time() > 0 ? r.Time() : std::numeric_limits<int32_t>::max(); };
    Run best = Drive(data, options, pedals, {});
    const auto attempt = [&](const Plan& plan) {
        Run r = Drive(data, options, pedals, plan);
        if (time(r) >= time(best)) return false;
        best = std::move(r);
        return true;
    };
    sim::RaceSim race;
    SetupRace(race, data, 1, StandingStart(options, data));
    const sim::CarBody& b = race.CarAt(0).body;
    const int idle = b.idleRpm, limit = b.revLimitRpm, gears = std::min<int>(b.forwardGears, int(best.plan.shift.size()));

    // The launch: revs and wheelspin together, roughly, then closer round the best.
    constexpr int kRevs = 14;
    for (int i = 0; i <= kRevs; i++)
        for (double spin : {.6, .8, 1., 1.2, 1.5, 2., 3., 5., 100.}) {
            Plan plan = best.plan;
            plan.launchRpm = idle + (limit - idle) * i / kRevs, plan.spin = spin;
            attempt(plan);
        }
    const auto shifts = [&](double step) { // the gear changes one after the other
        for (int g = 0; g + 1 < gears && best.gear > g + 1; g++)
            for (int sign : {-1, 1})
                for (int k = 0; k < 6; k++) {
                    Plan plan = best.plan;
                    plan.shift[size_t(g)] = std::clamp(plan.shift[size_t(g)] + sign * step, .4, 1.);
                    if (plan.shift == best.plan.shift || !attempt(plan)) break;
                }
    };
    const auto launch = [&](int rpm, double spin) {
        for (int k = 0; k < 4; k++) {
            bool better = false;
            for (int sign : {-1, 1}) {
                Plan plan = best.plan;
                plan.launchRpm = std::clamp(plan.launchRpm + sign * rpm, idle, limit);
                better |= attempt(plan);
                plan = best.plan;
                plan.spin *= sign > 0 ? spin : 1 / spin;
                better |= attempt(plan);
            }
            if (!better) break;
        }
    };
    shifts(.05), launch(300, 1.15), shifts(.02), launch(100, 1.05);
    for (int32_t was = 0; was != best.Time();) was = best.Time(), shifts(.01), launch(40, 1.03);
    return best;
}

std::string Seconds(int32_t ms) {
    char text[32];
    std::snprintf(text, sizeof text, "%.3f s", ms / 1000.0);
    return text;
}
} // namespace gt2game::quarter

#include "grip_test.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "game/pc_features.h"
#include "game/sim/race_sim.h"
#include "race_common.h"
#include "race_options.h"
#include "gt2formats/dyno_tune.h"

namespace gt2game {
using namespace gt2;
namespace {
constexpr int kSecond = 30; // steps

// One car on the pad. It drives, but its place on the course is put back after every step: a pad without an end.
class Drive {
public:
    explicit Drive(const RaceData& data) {
        RaceOptions options;
        options.countdown = false;
        SetupRace(race_, data, 1, options);
        race_.SetStreetPhysics(pc::streetPhysics);
        for (int i = 0; i < 20; i++) Step(0, 0, 0); // it settles on its springs
    }
    const sim::CarBody& Body() const { return race_.CarAt(0).body; }
    double Kmh() const { return std::hypot(Body().forwardSpeed / 4096., Body().lateralSpeed / 4096.) * 3.6; }
    double Sideways() const { return std::abs(Body().yawRate / 128. * 6.283185307 / 4096 * Kmh() / 3.6 / 9.81); } // g
    void Step(double stick, double throttle, double brake) {
        auto& body = race_.CarAt(0).body;
        const auto part = [](double v) { return int(std::lround(std::clamp(v, 0., 1.) * 4096)); };
        sim::PadRecord pad{};
        pad.flags = 7; // the wheel and both pedals by degrees
        pad.steer = int16_t(part(stick)), pad.throttle = uint16_t(part(throttle)), pad.brake = uint16_t(part(brake));
        const int32_t x = body.position[0], y = body.position[1];
        race_.Step(&pad);
        body.position[0] = x, body.position[1] = y;
    }
    // The wheelspin of the driven wheel that spins most, in slips of the most grip.
    double Spin() const {
        const sim::CarBody& b = Body();
        double most = 0;
        for (size_t w = 0; w < 4; w++) {
            const size_t axle = w >> 1;
            if ((b.driveType == 1 && axle != 0) || ((b.driveType == 0 || b.driveType == 5) && axle != 1)) continue;
            const int peak = -b.tyres[axle].peakSlipRatioNeg;
            if (b.wheels[w].load != 0 && peak > 0) most = std::max(most, -b.wheels[w].slipRatio / double(peak));
        }
        return most;
    }
    bool Reach(double kmh, double seconds) {
        for (int i = 0; i < seconds * kSecond && Kmh() < kmh; i++) Step(0, Pedal(), 0);
        return Kmh() >= kmh;
    }
    double Pedal() const { return std::clamp(1 - .8 * (Spin() - 1), 0., 1.); } // full, less of it while the wheels spin past their best

private:
    sim::RaceSim race_;
};

double Corner(const RaceData& data, double kmh) {
    Drive car(data);
    if (!car.Reach(kmh, 60)) return -1;
    // The stick goes in slowly while the throttle keeps the speed; what the car holds for two whole seconds counts.
    constexpr size_t kHeld = 2 * kSecond;
    std::vector<double> g;
    double best = 0, sum = 0;
    for (int i = 0; i < 24 * kSecond; i++) {
        car.Step(std::min(1., i / (20. * kSecond)), std::clamp((kmh - car.Kmh()) * .25 + .3, 0., 1.), 0);
        g.push_back(car.Sideways()), sum += g.back();
        if (g.size() > kHeld) sum -= g[g.size() - 1 - kHeld];
        if (g.size() >= kHeld && std::abs(car.Kmh() - kmh) < kmh * .1) best = std::max(best, sum / kHeld);
    }
    return best > 0 ? best : -1;
}

// The pedal pressed hard at 100 km/h: the metres to a stop, from what the car holds down to 30 km/h.
double Braking(Drive& car) {
    const double from = car.Kmh();
    int steps = 0;
    while (car.Kmh() > 30 && steps < 20 * kSecond) car.Step(0, 0, 1), steps++;
    const double hold = (from - car.Kmh()) / 3.6 / (double(steps) / kSecond);
    return hold > 0 ? (100 / 3.6) * (100 / 3.6) / 2 / hold : -1;
}

// First gear from a standstill, the foot looking for the most the tyres take: how far the pedal goes down, %.
double Throttle(const RaceData& data) {
    Drive car(data);
    double pedal = .3, sum = 0;
    int steps = 0;
    for (int i = 0; i < 12 * kSecond && car.Body().gear <= 1 && car.Kmh() < 45; i++) {
        pedal = std::clamp(pedal + .06 * (1 - car.Spin()), 0., 1.);
        car.Step(0, pedal, 0);
        if (car.Kmh() > 15) sum += pedal, steps++;
    }
    return steps ? sum / steps * 100 : -1;
}
} // namespace

GripPad::GripPad(const DiscImage& disc, const GtfsVolume& vol, const CarParamTables& tables) : vol_(vol), tables_(tables), data_(std::make_unique<RaceData>()) {
    sim::ShellState shell;
    shell.gameMode = 2;
    DataOptions options;
    options.shell = &shell;
    LoadRaceTrack(disc, vol, "test_in2", options, *data_);
    data_->track.facetedBanks = false; // the pad is one flat spot of the course
    data_->constants.wear = {}; // fresh tyres
    data_->constants.tyreHeat = false; // at their best
    data_->constants.lockUps = false; // the best stop, not the longest
}
GripPad::~GripPad() = default;

std::string GripPad::Key(const CarConfig& config, bool tuned) {
    std::string key(sizeof config + 1, 0);
    std::memcpy(key.data(), &config, sizeof config), key.back() = char(int(pc::streetPhysics) | int(tuned) << 1);
    return key;
}

void GripPad::PutOnPad(const CarConfig& wanted, bool tuned) {
    CarConfig config = wanted; // the builder writes back into it
    if (!bodies_.contains(config.racingModify)) bodies_.emplace(config.racingModify, CarBodyOf(vol_, tables_, config));
    const auto& body = bodies_.at(config.racingModify);
    if (tuned) {
        const auto saved = dyno::Find(config.pad82);
        const dyno::Preview perfect(&dyno::BestMap(DynoPartsOf(tables_, config), saved ? saved->seed : 0), 1);
        data_->params.assign(1, BuildCarParams(tables_, config, body));
    } else data_->params.assign(1, BuildCarParams(tables_, config, body));
    data_->bodies.assign(1, body), data_->configs.assign(1, config), data_->gridSlots.assign(1, 0);
}

double GripPad::TopSpeed(const CarConfig& config) {
    const auto [found, fresh] = tops_.try_emplace(Key(config, false), -1);
    if (!fresh) return found->second;
    PutOnPad(config, false);
    Drive car(*data_);
    // Flat out until three seconds bring nothing more.
    double best = 0;
    for (int i = 0, still = 0; i < 240 * kSecond && still < 3 * kSecond; i++) {
        car.Step(0, car.Pedal(), 0);
        if (car.Kmh() > best + .1) best = car.Kmh(), still = 0;
        else still++;
    }
    return found->second = best;
}

const GripFigures& GripPad::Of(const CarConfig& wanted, bool tuned) {
    const auto [found, fresh] = known_.try_emplace(Key(wanted, tuned));
    GripFigures& out = found->second;
    if (!fresh) return out;
    PutOnPad(wanted, tuned);

    for (int i = 0; i < 2; i++) out.corner[i] = Corner(*data_, GripFigures::kSpeeds[i]);
    {
        Drive car(*data_);
        double before = 0;
        for (int i = 0; i < 60 * kSecond && out.to100 < 0; i++) {
            before = car.Kmh();
            car.Step(0, car.Pedal(), 0);
            if (car.Kmh() >= 100) out.to100 = (i + (100 - before) / std::max(1e-6, car.Kmh() - before)) / kSecond;
        }
        if (out.to100 >= 0) out.braking = Braking(car);
    }
    out.throttle = Throttle(*data_);
    out.measured = true;
    return out;
}
} // namespace gt2game

// The Street physics (game/sim/street_physics.h) on a wide open place: <disc.raw2352>. A car is driven like with a pad and
// put back on its spot after every step, so only the car counts, not the course.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>
#include <memory>
#include <string>
#include <vector>

#include "game/sim/simulation_mode.h"
#include "game/sim/street_physics.h"
#include "gt2formats/replay_card.h"
#include "gt2formats/car_info.h"
#include "gt2formats/car_params.h"
#include "gt2formats/drift_parts.h"
#include "gt2formats/gtmode_tables.h"
#include "gt2vfs/disc_image.h"
#include "gt2vfs/gtfs.h"
#include "race_common.h"

using namespace gt2;
using namespace gt2game;
namespace {
int failed = 0;
void Check(bool ok, const std::string& what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    failed += !ok;
}
double Kmh(const sim::CarBody& b) { return std::hypot(b.forwardSpeed / 4096., b.lateralSpeed / 4096.) * 3.6; }
double Yaw(const sim::CarBody& b) { return b.yawRate / 128. * 360 / 4096; }

struct Place {
    RaceData data;
    std::unique_ptr<sim::RaceSim> race;
    sim::CarBody& Body() { return race->CarAt(0).body; }
    void Start(bool street) {
        race = std::make_unique<sim::RaceSim>();
        RaceOptions options;
        options.countdown = false;
        SetupRace(*race, data, 1, options);
        race->SetStreetPhysics(street);
    }
    void Step(double steer, double throttle, double brake, bool handbrake = false) {
        sim::PadRecord pad{};
        pad.handbrake = handbrake;
        pad.flags = 7;
        pad.steer = int16_t(std::clamp(steer, -1., 1.) * 4096), pad.throttle = uint16_t(std::clamp(throttle, 0., 1.) * 4096), pad.brake = uint16_t(std::clamp(brake, 0., 1.) * 4096);
        const int32_t x = Body().position[0], y = Body().position[1];
        race->Step(&pad);
        Body().position[0] = x, Body().position[1] = y;
    }
    void RunUp(double kmh) { for (int k = 0; k < 1500 && Kmh(Body()) < kmh; k++) Step(0, 1, 0); }
};
struct Drive { double to100, brake, grip, drift, angle; int spins; std::vector<int32_t> trace; };

Drive Test(Place& p, bool street) {
    Drive r{};
    p.Start(street);
    int k = 0;
    for (; k < 1500 && Kmh(p.Body()) < 100; k++) p.Step(0, 1, 0);
    r.to100 = k / 30.;
    for (k = 0; k < 400 && Kmh(p.Body()) > 1; k++) r.brake += Kmh(p.Body()) / 3.6 / 30, p.Step(0, 0, 1);
    p.Start(street), p.RunUp(130);
    for (k = 0; k < 180; k++) {
        p.Step(std::min(.8, k / 200.), Kmh(p.Body()) < 130 ? .5 : .1, 0);
        r.grip = std::max(r.grip, std::abs(Yaw(p.Body()) * 3.14159265 / 180 * Kmh(p.Body()) / 3.6 / 9.81) * (k > 20));
    }
    // A driver who sees the car 0.17 s late holds a slide of 30 degrees.
    for (const double from : {55., 75., 95.}) {
        p.Start(street), p.RunUp(from);
        std::deque<std::array<double, 3>> seen;
        double steer = 0, sum = 0;
        bool sliding = false;
        for (k = 0; k < 450; k++) {
            seen.push_back({-sim::street::DriftAngle(p.Body()), Yaw(p.Body()), Kmh(p.Body())});
            if (seen.size() > 5) seen.pop_front();
            const auto [angle, yaw, kmh] = seen.front();
            sliding |= angle > 10;
            double want = 1, throttle = 1;
            if (sliding) {
                sum = std::clamp(sum + (30 - angle) * .0015, -.5, .5); // the stick is against the slide most of the time
                want = std::clamp(-.25 + sum + (30 - angle) * .04 - (yaw - 35) * .012, -1., 1.);
                throttle = std::clamp(.8 + (30 - angle) * .02 + (from - kmh) * .02, .2, 1.);
            }
            steer += std::clamp(want - steer, -.25, .25);
            p.Step(steer, throttle, 0);
            const double now = -sim::street::DriftAngle(p.Body());
            if (now > 10 && now < 60 && Kmh(p.Body()) > 20) r.drift += 1 / 30., r.angle += now / 30;
            r.trace.insert(r.trace.end(), {p.Body().forwardSpeed, p.Body().lateralSpeed, p.Body().yawRate, p.Body().steerAngle});
            if (std::abs(now) > 90) { r.spins++; break; }
        }
    }
    if (r.drift > 0) r.angle /= r.drift;
    return r;
}
// A slide of 20 degrees at 60 km/h, then the driver holds the stick (+ into the corner) and the throttle still for a second.
struct Hold { double angle, wheels; };
Hold HoldStill(Place& p, double steer, double throttle) {
    p.Start(true), p.RunUp(60);
    for (int k = 0; k < 150 && -sim::street::DriftAngle(p.Body()) < 20; k++) p.Step(1, 1, 0);
    double wheels = 0;
    for (int k = 0; k < 30; k++) p.Step(steer, throttle, 0), wheels = k == 5 ? p.Body().steerAngle * 360. / 4096 : wheels;
    return {-sim::street::DriftAngle(p.Body()), wheels};
}
} // namespace

int main(int argc, char** argv) try {
    if (argc < 2) return std::printf("usage: gt2streetphysicschecks <disc>\n"), 2;
    using sim::SimulationMode;
    SimulationMode mode = SimulationMode::Gt2;
    Check(sim::StepSimulationMode(mode, 1) == SimulationMode::Street && sim::StepSimulationMode(SimulationMode::Street, -1) == mode, "Street is next to GT2 in the menu");
    for (int i = 0; i < 4; i++) mode = sim::StepSimulationMode(mode, 1);
    Check(mode == SimulationMode::Gt2 && sim::ParseSimulationMode(3) == SimulationMode::Street, "the menu goes round");
    for (const auto origin : {sim::VehicleOrigin::Gt2, sim::VehicleOrigin::Gt4}) Check(sim::BackendFor(SimulationMode::Street, origin) == sim::SimulationBackend::Gt2, "Street runs on the GT2 solver");

    {
        ReplayPayload p;
        p.race[0xA] = 2;
        p.players.push_back({std::vector<uint8_t>(0x1C0), std::vector<uint8_t>(0xFC), std::vector<uint8_t>(0x19)});
        const auto old = UnpackReplayPayload(PackReplayPayload(p));
        p.street = true;
        const auto now = UnpackReplayPayload(PackReplayPayload(p));
        Check(!old.street && now.street && now.cpuLevel == p.cpuLevel && now.tyreHeat == p.tyreHeat, "a saved replay remembers the Street physics, older ones play on GT2");
    }
    DiscImage disc(argv[1]);
    GtfsVolume vol(disc);
    const auto tables = CarParamTables::Load(vol);
    sim::ShellState shell;
    shell.gameMode = 2;
    DataOptions options;
    options.shell = &shell;
    const auto car = [&](const char* id, uint8_t parts) {
        Place p;
        LoadRaceTrack(disc, vol, "test_in2", options, p.data); p.data.track.facetedBanks = false; // one flat spot of the course
        CarConfig config = CatalogueCarConfig(tables, PackCarId(id)).value();
        config.byte7B = parts;
        AddCarRecord(vol, tables, PackCarId(id), config, 0, p.data);
        return p;
    };
    const uint8_t weld = drift::With(0, drift::kWelded, true), kit = drift::With(0, drift::kAngleKit, true);
    for (const auto& [id, name, rear] : {std::tuple{"gbc8n", "BMW 328Ci, rear drive", true}, std::tuple{"iipun", "Fiat Punto, front drive", false}, std::tuple{"k2z2n", "four-wheel drive", false}}) {
        Place p = car(id, 0);
        const Drive old = Test(p, false), now = Test(p, true), again = Test(p, true);
        std::printf("%s: 0-100 %.1f / %.1f s, braking %.0f / %.0f m, cornering %.2f / %.2f g, slide %.1f / %.1f s of 45 at %.0f degrees, %d spins\n", name, old.to100, now.to100, old.brake, now.brake, old.grip, now.grip, old.drift, now.drift, now.angle, now.spins);
        Check(std::abs(now.to100 / old.to100 - 1) < .06 && std::abs(now.brake / old.brake - 1) < .08, "  pulls and stops as before");
        Check(now.trace == again.trace, "  the same input drives the same again");
        Check(rear ? now.drift > 20 && now.drift > old.drift * 3 : now.spins == 0 && (id[0] == 'k' || now.drift < 10), rear ? "  holds a slide" : id[0] == 'k' ? "  four driven wheels stay catchable" : "  a front-driven car does not drift on power");
        if (!rear) continue;
        const Hold gas = HoldStill(p, 0, 1), lift = HoldStill(p, 0, 0), half = HoldStill(p, -.5, 1), full = HoldStill(p, -1, 1), into = HoldStill(p, 1, 1);
        std::printf("  a second after a slide of 20 degrees: gas %.0f, lift %.0f, gas and half countersteer %.0f, full %.0f, into the corner %.0f\n", gas.angle, lift.angle, half.angle, full.angle, into.angle);
        Check(gas.angle > 28 && gas.angle > lift.angle + 8 && half.angle < gas.angle - 8 && full.angle < half.angle - 10, "  the throttle and the stick set the angle");
        Check(std::abs(gas.wheels) < 10 && full.wheels * gas.wheels > 0 && into.wheels * gas.wheels < 0, "  the wheels go where the stick says");
        Place built = car(id, uint8_t(weld | kit));
        Check(built.data.params[0].diffTypeCode[1] == 1 && built.data.params[0].steerLockDeg == 60 && built.data.params[0].steerRateDeg == 60, "  the drift parts are on the car");
        built.Start(true);
        built.RunUp(60);
        for (int k = 0; k < 60; k++) built.Step(.6, .5, 0);
        Check(std::abs(built.Body().wheels[2].rimSpeed - built.Body().wheels[3].rimSpeed) < 100, "  a welded differential turns both wheels together");
        const Drive kitted = Test(built, true);
        std::printf("  with both parts: slide %.1f s at %.0f degrees, %d spins\n", kitted.drift, kitted.angle, kitted.spins);
        Check(kitted.drift > 20 && kitted.spins == 0, "  holds it with the parts");
    }
    // The parts leave the rest of the byte alone, and a car without them is the car it was.
    Check(drift::With(0x30, drift::kWelded, true) == 0x33 && drift::With(0x33, drift::kWelded, false) == 0x31 && drift::Owned(0x31, drift::kWelded) && !drift::Fitted(0x31, drift::kWelded) && !drift::Owned(0x33, drift::kAngleKit), "the bits");
    {
        Place plain = car("gbc8n", 0), taken = car("gbc8n", drift::With(weld, drift::kWelded, false));
        Check(std::memcmp(&plain.data.params[0], &taken.data.params[0], sizeof(sim::CarParams)) == 0, "a part in the garage changes nothing");
        plain.Start(true);
        Check(plain.race->StreetPhysics(), "on");
        SetupRace(*plain.race, plain.data, 1, RaceOptions{});
        Check(!plain.race->StreetPhysics(), "a new race starts on the GT2 physics");
    }
    {   // The weight: most of it is on the front wheels under braking, the nose dives, and it opens a corner.
        const auto front = [](const sim::CarBody& b) { const double f = b.wheels[0].load + b.wheels[1].load; return f / (f + b.wheels[2].load + b.wheels[3].load); };
        struct Moved { double brakes, gas, nose, entry; };
        const auto moved = [&](Place& p, bool street) {
            Moved m{};
            p.Start(street), p.RunUp(25), m.gas = 1;
            for (int k = 0; k < 40; k++) p.Step(0, 1, 0), m.gas = std::min(m.gas, front(p.Body()));
            p.RunUp(100);
            for (int k = 0; k < 15; k++) p.Step(0, 0, 1);
            m.brakes = front(p.Body()), m.nose = -p.Body().pitch * 360. / 4096;
            p.Start(street), p.RunUp(110);
            for (int k = 0; k < 30; k++) p.Step(.7, .45, 0);
            for (int k = 0; k < 12; k++) p.Step(1, 0, .7);
            for (int k = 0; k < 30; k++) p.Step(1, 1, 0), m.entry = std::max(m.entry, -sim::street::DriftAngle(p.Body()));
            return m;
        };
        Place p = car("gbc8n", 0);
        const Moved old = moved(p, false), now = moved(p, true);
        std::printf("weight on the front wheels: brakes %.0f / %.0f %%, gas %.0f / %.0f %%, nose %.1f / %.1f degrees down, brakes and gas in a corner at 110 km/h: %.0f degrees\n", 100 * old.brakes, 100 * now.brakes, 100 * old.gas, 100 * now.gas, old.nose, now.nose, now.entry);
        Check(now.brakes > .7 && now.brakes < .82 && old.brakes < .68 && now.gas < old.gas - .02 && now.nose > old.nose + .2 && now.nose < 3, "  the weight moves on the brakes and the gas");
        Check(now.entry > 12 && now.entry < 40, "  it starts a slide");
    }
    {   // Gas and a light brake: the rear wheels go on spinning, from a standstill in first and rolling in second. A full pedal stops them.
        const auto spin = [&](Place& p, int gear, double from, double pedal) {
            p.Start(true), p.RunUp(from);
            auto& b = p.Body();
            int spinning = 0;
            for (int k = 0; k < 90; k++) {
                b.gear = uint8_t(gear);
                if (from > 0 && k < 3) {
                    for (int w : {2, 3}) b.wheels[w].rimSpeed = std::max(b.wheels[w].rimSpeed, int32_t((from + 25) / 3.6 * 4096));
                    b.axleSpeed[1] = int32_t(b.wheels[2].rimSpeed * 4096. / b.wheelRadius[1]);
                }
                p.Step(0, 1, pedal);
                spinning += b.wheels[2].rimSpeed / 4096. * 3.6 - Kmh(b) > 8;
            }
            return std::pair{spinning / 30., Kmh(b)};
        };
        Place p = car("gbc8n", 0), strong = car("gbc8n", 0);
        for (auto& t : strong.data.params[0].torque) t = uint16_t(t * 1.4);
        const auto still = spin(p, 1, 0, .2), second = spin(p, 2, 20, .2), tuned = spin(strong, 2, 20, .2), full = spin(p, 1, 0, 1);
        std::printf("gas and a light brake for 3 s: first gear %.1f s of spinning at %.0f km/h, second %.1f s, tuned %.1f s, full pedal %.1f s\n", still.first, still.second, second.first, tuned.first, full.first);
        Check(still.first > 2 && still.second < 5 && second.first > 2 && tuned.first > 2.9 && full.first < .2, "  the brake holds the car, not the rear wheels");
    }
    for (const auto& [id, name] : {std::pair{"iipun", "Fiat Punto"}}) { // Front drive: pulled round, wide on the gas.
        Place p = car(id, 0);
        const auto corner = [&](double throttle, double brake) {
            p.Start(true), p.RunUp(110);
            for (int k = 0; k < 36; k++) p.Step(1, .35, 0);
            double angle = 0, grip = 0;
            for (int k = 0; k < 45; k++) {
                p.Step(1, throttle, brake), angle = std::max(angle, std::abs(sim::street::DriftAngle(p.Body())));
                if (k >= 15) grip += std::abs(Yaw(p.Body())) * 3.14159265 / 180 * Kmh(p.Body()) / 3.6 / 9.81 / 30;
            }
            return std::pair{angle, grip};
        };
        const auto gas = corner(1, 0), lift = corner(0, 0), brakes = corner(0, 1);
        std::printf("%s in a corner from 110 km/h: gas %.0f degrees %.2f g, off the gas %.0f degrees %.2f g, brakes %.0f degrees\n", name, gas.first, gas.second, lift.first, lift.second, brakes.first);
        Check(gas.first < 8 && lift.first < 9 && brakes.first < 15, "  the rear stays behind");
        Check(gas.second < lift.second * .95, "  the gas runs wide");
    }
    {   // The faces of High Speed Ring's banks do not throw a car with hard springs off its wheels, on either physics.
        const uint32_t id = PackCarId("gbc8n");
        CarConfig config = CatalogueCarConfig(tables, id).value();
        for (const int32_t i : tables.CarRows(kTableSuspension, id))
            if (tables.RowAs<SuspensionRow>(kTableSuspension, size_t(i)).stage == 3) config.suspension = uint16_t(i);
        config.springCode[0] = config.springCode[1] = 200;
        for (auto& level : config.damperLevel) level = 10;
        const auto lap = [&](const char* course, bool even) {
            RaceData data;
            LoadRaceTrack(disc, vol, course, options, data);
            Check(data.track.facetedBanks == (std::string(course) != "autumn"), "  only the four courses with faceted banks");
            data.track.facetedBanks = even;
            AddCarRecord(vol, tables, id, config, 0, data);
            RaceOptions race;
            race.countdown = false, race.aiPlayer = true;
            sim::RaceSim sim;
            SetupRace(sim, data, 1, race);
            int light = 0, steps = 30 * 80;
            for (int k = 0; k < steps; k++) {
                const sim::PadRecord pad{};
                sim.Step(&pad);
                for (const auto& w : sim.CarAt(0).body.wheels) if (w.load == 0) { light++; break; }
            }
            return 100. * light / steps;
        };
        for (const char* course : {"testline", "rev_testline", "sprint2", "rev_sprint2", "test_in2", "rev_test_in2", "s_speed"}) {
            const double was = lap(course, false), now = lap(course, true);
            std::printf("%s, hard springs: a wheel in the air %.1f %% of the time, was %.1f %%\n", course, now, was);
            Check(now < was * .4 && now < 5, "  the car stays on the road");
        }
        lap("autumn", false);
    }
    {   // The hydraulic handbrake: a short pull throws the tail out, on both physics, and the car without a pull is the car it was.
        const auto hydro = [&](const char* id, bool fitted, uint8_t flags = 0) {
            Place p;
            LoadRaceTrack(disc, vol, "test_in2", options, p.data); p.data.track.facetedBanks = false;
            CarConfig config = CatalogueCarConfig(tables, PackCarId(id)).value();
            config.flags |= flags;
            const CarConfig before = config;
            drift::FitHydro(config, true);
            if (!fitted) drift::FitHydro(config, false);
            Check(flags & 1 ? !std::memcmp(&before, &config, sizeof config) : drift::HydroOwned(config) && drift::HydroFitted(config) == fitted, "  bought and fitted");
            AddCarRecord(vol, tables, PackCarId(id), config, 0, p.data);
            return p;
        };
        Check(hydro("gbc8n", true, 1).data.params[0].handbrake < 100, "a rival has no hydraulic handbrake");
        const auto pull = [](Place& p, bool street, int steps) { // the angle after the pull at 80 km/h, halfway into a corner
            p.Start(street);
            p.RunUp(80);
            for (int k = 0; k < 15; k++) p.Step(.7, .2, 0);
            for (int k = 0; k < steps; k++) p.Step(1, 0, 0, true);
            return std::abs(sim::street::DriftAngle(p.Body()));
        };
        for (const auto& [id, name] : {std::pair{"gbc8n", "BMW 328Ci"}, std::pair{"iipun", "Fiat Punto"}}) {
            Place stock = hydro(id, false), fitted = hydro(id, true);
            Check(stock.data.params[0].handbrake <= 60 && fitted.data.params[0].handbrake == drift::kHydroTorque, "  on the car");
            for (const bool street : {false, true}) {
                const double was = pull(stock, street, 15), now = pull(fitted, street, 15);
                std::printf("%s, %s, half a second of handbrake at 80 km/h: %.0f degrees, hydraulic %.0f\n", name, street ? "Street" : "GT2", was, now);
                Check(now > was * 1.15 && now > was + 2 && now > 14 && now < 45, "  the tail comes out further");
                Check(Test(stock, street).trace == Test(fitted, street).trace, "  without a pull nothing changes");
            }
        }
    }
    std::printf(failed ? "%d FAILED\n" : "street physics checks passed\n", failed);
    return failed != 0;
} catch (const std::exception& e) {
    std::printf("FAIL  %s\n", e.what());
    return 1;
}

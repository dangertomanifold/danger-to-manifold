// The gold laps of the Racing Licence: looks for a clean lap at the pad of every test's own car, as the player drives it, and writes its pads.
// gt2goldlap <disc> <test, "B-1"> <out file> <seconds to look> [target ms] [seed]
// The line starts as the game's own driver's; then every stretch of it is moved, and braked earlier or later, and what makes the lap quicker stays.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <memory>
#include <random>

#include "game/sim/race_sim.h"
#include "game/sim/street_physics.h"
#include "gt2formats/car_info.h"
#include "gt2formats/gtmode_tables.h"
#include "race_common.h"
#include "racing_licence.h"

using namespace gt2;
using namespace gt2game;
namespace rl = career::racing_licence;
namespace {
constexpr double kKnot = 12, kTurn = 57.29577951308232; // m between two places of the plan; degrees
struct Point { double x = 0, y = 0, nx = 0, ny = 0, pace = 0; };
struct Plan {
    std::vector<double> off, pace; // m to the left of the line; m/s
    double start = 1, reach = .22, gain = .45, rolling = 1, up = 1, down = .62; // gas at the lights; s ahead; ...; gas of the first metres; revs to change up at
};
struct Hands { int shift = 0; double stick = 0; double at = 0; size_t index = 0; };
struct Saved { sim::RaceSim::Checkpoint sim; licence::Lap lap; Hands hands; size_t frames; double at; int step; };
struct Result { bool done = false; double time = 1e9; double at = 0; rl::Judge::Why why{}; std::vector<double> clock; };

class Search {
public:
    Search(const char* disc_, const std::string& name) : disc(disc_), vol(disc), tables(CarParamTables::Load(vol)), pedals(PedalTable(disc)) {
        for (const auto& t : rl::Tests()) if (std::string(rl::GradeOf(t.grade).mark) + "-" + std::to_string(t.number + 1) == name) test = &t;
        if (!test) throw std::runtime_error("no such test");
        licence::LoadLap(disc, vol, tables, *test, rd);
        manual = (test->rules & (rl::kManual | rl::kThird)) != 0;
        Trace();
    }
    std::unique_ptr<sim::RaceSim> Race(bool ai) {
        RaceOptions race;
        race.laps = 99, race.aiPlayer = ai, race.manual = manual && !ai;
        RaceData data = rd;
        data.constants.tyreHeat = false;
        data.transmissions.assign(1, uint8_t(race.manual));
        kept.push_back(std::make_unique<RaceData>(std::move(data)));
        auto sim = std::make_unique<sim::RaceSim>();
        SetupRace(*sim, *kept.back(), licence::CarsOf(*test), race);
        if (test->Points()) sim->SetStreetPhysics(true);
        return sim;
    }
    void Trace() { // the way of the game's driver, a point every metre
        auto sim = Race(true);
        std::vector<sim::PadRecord> pads(sim->CarCount());
        const auto& b = sim->CarAt(0).body;
        double x = b.position[0] / 4096., y = b.position[1] / 4096., v = 0, rest = 0;
        line.push_back({x, y, 0, 0, 0});
        int after = 0;
        for (int i = 0; i < 30 * 600 && after < 90; i++) {
            sim->Step(pads.data());
            if (b.lap > test->Laps()) after++;
            const double u = b.position[0] / 4096., w = b.position[1] / 4096., s = std::hypot(double(b.forwardSpeed), double(b.lateralSpeed)) / 4096, d = std::hypot(u - x, w - y);
            if (d < 1e-4) continue;
            for (; rest + d >= double(line.size()); ) {
                const double f = (double(line.size()) - rest) / d;
                line.push_back({x + (u - x) * f, y + (w - y) * f, 0, 0, v + (s - v) * f});
            }
            rest += d, x = u, y = w, v = s;
        }
        for (size_t i = 0; i < line.size(); i++) {
            const auto &a = line[i < 3 ? 0 : i - 3], &c = line[std::min(line.size() - 1, i + 3)];
            const double l = std::max(1e-6, std::hypot(c.x - a.x, c.y - a.y));
            line[i].nx = -(c.y - a.y) / l, line[i].ny = (c.x - a.x) / l;
        }
        plan.off.assign(size_t(double(line.size()) / kKnot) + 3, 0), plan.pace = plan.off;
        for (size_t k = 0; k < plan.pace.size(); k++) { // where it does not brake, flat out
            const size_t i = std::min(line.size() - 1, size_t(double(k) * kKnot)), j = std::min(line.size() - 1, i + 15);
            plan.pace[k] = line[j].pace + .3 < line[i].pace || (i > 15 && line[i].pace + .3 < line[i - 15].pace) ? line[i].pace : line[i].pace + 6;
        }
        std::printf("line %zu m, %zu places\n", line.size(), plan.off.size());
    }
    static double Of(const std::vector<double>& v, double at) {
        const double p = std::clamp(at / kKnot, 0., double(v.size()) - 1.001);
        const size_t i = size_t(p);
        const double f = p - double(i);
        return v[i] * (1 - f) + v[i + 1] * f;
    }
    Point To(const Plan& p, double at) const {
        const double a = std::clamp(at, 0., double(line.size()) - 1.01);
        const size_t i = size_t(a);
        const double f = a - double(i), o = Of(p.off, at);
        const auto &m = line[i], &n = line[i + 1];
        return {m.x * (1 - f) + n.x * f + o * (m.nx * (1 - f) + n.nx * f), m.y * (1 - f) + n.y * f + o * (m.ny * (1 - f) + n.ny * f)};
    }
    uint16_t Pedal(double want) const {
        size_t best = 0;
        for (size_t i = 1; i < pedals.size(); i++) if (std::abs(pedals[i] / 4096. - want) < std::abs(pedals[best] / 4096. - want)) best = i;
        return uint16_t(best << 4);
    }
    LogicalPad Drive(const sim::RaceSim& race, const Plan& p, Hands& h, int step) const {
        const auto& b = race.CarAt(0).body;
        LogicalPad pad;
        pad.analog = 1 | 4 | 8, pad.steerAxis = 0x80;
        if (race.HoldFrames() > 0) { pad.throttle = Pedal(p.start); return pad; }
        const double px = b.position[0] / 4096., py = b.position[1] / 4096., u = b.forwardSpeed / 4096., speed = std::hypot(u, b.lateralSpeed / 4096.);
        double nearest = 1e18, at = h.at;
        for (double m = h.at - 3; m <= h.at + 6; m += .5) {
            const size_t i = size_t(std::clamp(m, 0., double(line.size()) - 1));
            const double f = std::clamp(m, 0., double(line.size()) - 1) - double(i);
            const auto &q = line[i], &r = line[std::min(i + 1, line.size() - 1)];
            const double dx = q.x + (r.x - q.x) * f - px, dy = q.y + (r.y - q.y) * f - py, d = dx * dx + dy * dy;
            if (d < nearest) nearest = d, at = m;
        }
        h.at = std::max(h.at, at);
        const double reach = 4 + speed * p.reach;
        const Point to = To(p, h.at + reach);
        const double dx = to.x - px, dy = to.y - py, fx = b.basis[0][0] / 4096., fy = b.basis[0][1] / 4096.;
        const double pointed = std::atan2(fx * dy - fy * dx, fx * dx + fy * dy) * kTurn, yaw = b.yawRate / 128. * 360 / 4096;
        const double angle = -sim::street::DriftAngle(b);
        double off = pointed + angle;
        off -= 360 * std::floor((off + 180) / 360);
        const double want = 2 * speed * std::sin(std::clamp(off, -80., 80.) / kTurn) / std::max(3., std::hypot(dx, dy)) * kTurn;
        double wheel = speed > 3 ? -angle + std::atan2(1.3 * yaw / kTurn, std::max(u, 3.)) * kTurn + std::clamp((want - yaw) * p.gain, -12., 12.) : pointed;
        const double units = wheel * 4096 / 360, limit = units > 0 ? std::max<double>(20, b.steerLimitPos) : std::max<double>(20, -b.steerLimitNeg);
        const double stick = std::copysign(std::sqrt(std::min(1., std::abs(units) / limit)), units);
        h.stick += std::clamp(stick - h.stick, -.35, .35);
        pad.steerAxis = uint16_t(std::clamp(128 - int(std::lround(h.stick * 64)) * 2, 0, 255));
        const double more = Of(p.pace, h.at + speed / 30) - speed;
        double gas = more > 0 ? std::clamp(.3 + more * .9, 0., 1.) : more > -.7 ? .3 + more * .4 : 0, brake = more < -.8 ? std::clamp((-more - .5) * .45, 0., 1.) : 0;
        if (step < 75) gas = std::min(gas, p.rolling);
        pad.throttle = Pedal(gas), pad.brake = Pedal(brake);
        if (manual && !(test->rules & rl::kThird)) {
            if (h.shift > 0) h.shift--;
            else if (b.gear > 0) {
                const int top = b.revLimitRpm, rpm = b.engineRpm;
                if (rpm > top * p.up && gas > .5) pad.buttons |= kPadShiftUp, h.shift = 14;
                else if (b.gear > 1 && rpm < top * p.down) pad.buttons |= kPadShiftDown, h.shift = 12;
            }
        }
        return pad;
    }
    // A lap of the plan from a saved place on. `best`: given up once it is so much slower than that lap.
    Result Run(const Plan& p, const Saved* from, std::vector<Saved>* keep, const Result* best, std::vector<ReplayFrame>* frames) {
        sim::RaceSim& race = *own;
        licence::Lap lap = from ? from->lap : licence::Lap(*test, rd.extras.courseLength, rd.course.dirtCourse);
        Hands h = from ? from->hands : Hands{};
        race.RestoreCheckpoint(from ? from->sim : zero);
        int step = from ? from->step : 0;
        std::vector<sim::PadRecord> pads(race.CarCount());
        Result r;
        if (best && from) r.clock.assign(best->clock.begin(), best->clock.begin() + long(std::min(best->clock.size(), size_t(from->at / 10))));
        const double since = from ? from->at : 0;
        if (frames) frames->clear();
        double nextKeep = 0, before = h.at;
        size_t n = 0;
        for (int i = 0; i < 30 * 400; i++, n++) {
            if (keep && h.at >= nextKeep) keep->push_back({race.CaptureCheckpoint(), lap, h, n, h.at, step}), nextKeep += 40;
            const ReplayFrame f = FrameOfPad(Drive(race, p, h, step));
            if (frames) frames->push_back(f);
            pads[0] = PadOfFrame(f, pedals);
            lap.Before(race, pads[0]);
            race.Step(pads.data());
            if (race.HoldFrames() == 0) step++;
            lap.After(race);
            for (; double(r.clock.size()) * 10 <= h.at; ) {
                const double a = double(r.clock.size()) * 10;
                r.clock.push_back((step - (h.at > before ? (h.at - a) / (h.at - before) : 0)) / 30.);
                const size_t c = r.clock.size() - 1;
                if (best && c < best->clock.size() && r.clock[c] > best->clock[c] + (a > since + 260 ? .004 + slack : .25)) { r.at = h.at; return r; }
            }
            before = h.at;
            // A lap to learn from: never more than two wheels beside the road.
            if (!rd.course.dirtCourse && std::count_if(std::begin(race.CarAt(0).body.wheels), std::end(race.CarAt(0).body.wheels), [](const auto& w) { return w.surface >= 2; }) > 2) lap.judge.Fail(rl::Judge::Why::kOff);
            if (lap.judge.Now() != rl::Judge::State::kRunning) break;
        }
        r.at = h.at, r.why = lap.judge.Reason();
        r.done = lap.judge.Now() == rl::Judge::State::kDone && lap.judge.Clean(), r.time = r.done ? (test->Points() ? -lap.judge.Time() : lap.judge.Time()) : 1e9;
        splits = lap.Splits(), share = lap.judge.Spin();
        return r;
    }
    void Begin() { own = Race(false), hold = own->HoldFrames(), zero = own->CaptureCheckpoint(); }
    void Look(double seconds, double target, uint32_t seed) {
        std::mt19937 dice(seed);
        const auto uniform = [&](double a, double b) { return std::uniform_real_distribution<>(a, b)(dice); };
        const auto t0 = std::chrono::steady_clock::now();
        const auto spent = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); };
        Begin();
        Result best = Run(plan, nullptr, nullptr, nullptr, nullptr);
        Plan now = plan;
        // First a lap that comes round at all: slower where it is lost.
        for (int tries = 0; !best.done && tries < 3000 && spent() < seconds; tries++) {
            Plan p = now;
            const int kind = int(uniform(0, 10));
            const double where = best.at - uniform(0, 160), width = uniform(20, 90);
            const double slow = uniform(-.5, 4), side = uniform(-2.5, 2.5);
            if (kind == 0) p.reach = uniform(.12, .45), p.gain = uniform(.2, .9);
            for (size_t k = 0; k < p.off.size(); k++) {
                const double d = (double(k) * kKnot - where) / width, w = std::exp(-d * d);
                p.pace[k] -= slow * w;
                if (kind > 4) p.off[k] += side * w;
            }
            const Result r = Run(p, nullptr, nullptr, nullptr, nullptr);
            if (r.done || r.at > best.at + 1) now = p, best = r, std::printf("  reaches %.0f m, %s\n", r.at, r.done ? "done" : rl::Verdict(r.why)), std::fflush(stdout);
        }
        if (!best.done) { std::printf("no lap\n"); plan = now; return; }
        std::printf("first lap %.0f ms\n", best.time);
        std::vector<Saved> saved;
        const auto fresh = [&] { saved.clear(); best = Run(now, nullptr, &saved, nullptr, nullptr); };
        fresh();
        Plan top = now;
        double record = best.time;
        long runs = 0, won = 0;
        double said = 0, size = 1;
        while (spent() < seconds && record > target) {
            slack = test->Points() ? 0 : std::max(0., 1 - spent() / seconds / .8) * -.006 * std::log(uniform(1e-6, 1));
            Plan p = now;
            const double where = uniform(0, double(line.size())), width = std::exp(uniform(std::log(12), std::log(110)));
            const double scale = size * std::exp(uniform(-2.5, 0)), side = uniform(-2.5, 2.5) * scale, pace = uniform(-4, 5.5) * scale;
            const int kind = int(uniform(0, 12));
            const Saved* from = nullptr;
            if (kind == 0) {
                const int w = int(uniform(0, 6));
                if (w == 5) p.down = uniform(.45, .8);
                if (w == 0) p.start = uniform(0, 1); else if (w == 1) p.rolling = uniform(.3, 1); else if (w == 2) p.up = uniform(.85, 1.); else if (w == 3) p.reach *= uniform(.85, 1.15); else if (w == 4) p.gain *= uniform(.8, 1.25);
            } else {
                const double shift = kind == 1 ? uniform(-10, 10) : 0;
                for (size_t k = 0; k < p.off.size(); k++) {
                    const double d = (double(k) * kKnot - where) / width, w = std::exp(-d * d);
                    if (w < .02) continue;
                    if (shift) p.pace[k] = Of(now.pace, double(k) * kKnot + shift * w);
                    else {
                        if (kind < 5 || kind > 8) p.off[k] = std::clamp(p.off[k] + side * w, -9., 9.);
                        if (kind >= 5) p.pace[k] = std::clamp(p.pace[k] + pace * w, 5., 110.);
                    }
                }
                const double first = where - 2 * width - 50;
                for (const Saved& s : saved) if (s.at < first) from = &s;
            }
            const Result r = Run(p, from, nullptr, &best, nullptr);
            runs++;
            if (r.done && r.time < best.time + slack * 1000) won++, now = p, fresh();
            if (best.time < record) record = best.time, top = now;
            else if (best.time > record + 60) now = top, fresh();
            if (spent() > said + 30) said = spent(), std::printf("%5.0f s  %.0f ms, %ld laps, %ld better\n", said, record, runs, won), std::fflush(stdout);
        }
        plan = top;
        std::printf("best %.0f ms, gold %d; %ld tries; start %.2f rolling %.2f up %.2f reach %.2f gain %.2f\n", record, test->times[0], runs, plan.start, plan.rolling, plan.up, plan.reach, plan.gain);
    }
    void Write(const std::string& path) {
        std::vector<ReplayFrame> frames;
        const Result r = Run(plan, nullptr, nullptr, nullptr, &frames);
        ReplayStream s;
        for (const auto& f : frames) s.Record(f);
        LogicalPad rest; // two seconds over the line
        rest.analog = 1 | 4 | 8, rest.steerAxis = 0x80;
        for (int i = 0; i < 75; i++) s.Record(FrameOfPad(rest));
        s.End(false);
        std::ofstream row(path + ".inc"); // for scripts/gold_laps.py
        row << test->grade << ' ' << test->number << ' ' << long(r.time) << ' ' << hold << '\n';
        for (size_t i = 0; i < ReplayStream::kHeaderSize + s.Used(); i++) row << int(s.Bytes()[i]) << ',';
        std::ofstream o(path, std::ios::binary);
        o.write(reinterpret_cast<const char*>(s.Bytes().data()), std::streamsize(ReplayStream::kHeaderSize + s.Used()));
        std::printf("%s: %.0f ms, %d frames, %u bytes, splits", path.c_str(), r.time, s.Frames(), unsigned(s.Used()));
        for (int v : splits) std::printf(" %d", v);
        std::printf(", tyres %.2f\n", share);
        std::ofstream q(path + ".plan");
        q << plan.start << ' ' << plan.rolling << ' ' << plan.up << ' ' << plan.reach << ' ' << plan.gain << ' ' << plan.off.size() << '\n';
        for (size_t k = 0; k < plan.off.size(); k++) q << plan.off[k] << ' ' << plan.pace[k] << '\n';
        q << plan.down << '\n';
    }
    void ReadPlan(const std::string& path) {
        std::ifstream q(path + ".plan");
        size_t n = 0;
        Plan p;
        if (q >> p.start >> p.rolling >> p.up >> p.reach >> p.gain >> n && n == plan.off.size()) {
            p.off.resize(n), p.pace.resize(n);
            for (size_t k = 0; k < n; k++) q >> p.off[k] >> p.pace[k];
            q >> p.down;
            plan = p, std::printf("on from %s.plan\n", path.c_str());
        }
    }
    DiscImage disc; GtfsVolume vol; CarParamTables tables; std::array<uint16_t, 16> pedals;
    const rl::Test* test = nullptr;
    bool manual = false;
    RaceData rd;
    std::vector<std::unique_ptr<RaceData>> kept;
    std::vector<Point> line;
    Plan plan;
    std::unique_ptr<sim::RaceSim> own;
    sim::RaceSim::Checkpoint zero;
    std::vector<int> splits;
    int hold = 0;
    double share = 0, slack = 0; // s a lap may be worse and still be gone on from
};
} // namespace
int main(int argc, char** argv) try {
    if (argc < 5) return std::printf("gt2goldlap <disc> <test> <out> <seconds> [target ms] [seed]\n"), 2;
    auto s = std::make_unique<Search>(argv[1], argv[2]);
    s->ReadPlan(argv[3]);
    s->Look(std::atof(argv[4]), argc > 5 ? std::atof(argv[5]) : 0, argc > 6 ? uint32_t(std::atoi(argv[6])) : 1);
    s->Write(argv[3]);
    return 0;
} catch (const std::exception& e) {
    std::printf("FAIL  %s\n", e.what());
    return 1;
}

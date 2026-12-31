// The computed engines (game/audio/computed_engine.h): every car of the pack plays, stays in bounds, fires at the right note and is
// about as loud as the others. argv[1] = the assets folder of the pack; argv[2] = a folder for one file of sound per layout.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <mutex>
#include <set>
#include <stdexcept>
#include <thread>

#include "game/audio/computed_engines.h"
#include "game/audio/two_valve_engines.h"
#include "gt2formats/car_info.h"
#include "gt2formats/car_params.h"
#include "gt2formats/gtmode_tables.h"
#include "turbo_fit.h"
using namespace gt2;
using namespace gt2::audio;
static void Check(bool ok, const std::string& w) { if (!ok) throw std::runtime_error(w); }
static std::vector<uint8_t> File(const std::string& path) { std::ifstream f(path, std::ios::binary); return {std::istreambuf_iterator<char>(f), {}}; }
static std::vector<float> Play(ComputedEngines& e, double rpm, double throttle, double seconds, bool fuel = true) {
    ComputedEngineState s; s.rpm = rpm, s.throttle = throttle, s.fuel = fuel, s.left = s.right = 1; e.Set(0, s);
    std::vector<float> out(size_t(seconds * kSampleRate) * 2, 0.f), mono; e.MixStream(out.data(), out.size() / 2);
    for (size_t i = 0; i < out.size(); i += 2) { Check(std::isfinite(out[i]), "not a number"); mono.push_back(out[i]); }
    return mono;
}
static double Loud(const std::vector<float>& x) { // as Engine::Level weighs it
    double sum = 0, low = 0;
    for (float v : x) { low += .055 * (v - low); const double h = v - low; sum += h * h + .06 * low * low; }
    return std::sqrt(sum / double(x.size()));
}
int main(int argc, char** argv) { try {
    { // a far car costs nothing and the pipes' echoes never blow up, whatever the simulation says
        ComputedEngines e; computed::Car car; car.layout = "V8", car.cc = 5000, car.boost = 1.5, car.turbo = computed::Car::kFlutter; e.Add(1, DescriptionOf(car));
        Check(e.Has(1) && !e.Has(0) && !e.Has(2), "which car has one");
        std::vector<float> quiet(2000, 0.f); e.MixStream(quiet.data(), 1000); Check(std::all_of(quiet.begin(), quiet.end(), [](float v) { return v == 0; }), "heard before it is set");
        uint32_t dice = 7; auto roll = [&](uint32_t n) { dice = dice * 1103515245 + 12345; return dice / 65536 % n; };
        for (int i = 0; i < 900; i++) {
            ComputedEngineState s; s.rpm = roll(5) ? roll(12000) : 0, s.throttle = roll(3) / 2., s.fuel = roll(4) != 0, s.pitch = .7 + roll(8) / 10., s.left = s.right = float(roll(3)) / 2, s.cockpit = roll(2) != 0; e.Set(1, s);
            std::vector<float> out(1470 * 2, 0.f); e.MixStream(out.data(), 1470); for (float v : out) Check(std::isfinite(v) && std::abs(v) <= 1.21f, "out of bounds");
        }
    }
    { // the exhaust's valve: closed it is quieter and duller, never silent, and open again it is the very same engine
        const auto drive = [](bool shut, float then) {
            ComputedEngines e; computed::Car car; car.layout = "V6", car.cc = 3000; e.Add(0, DescriptionOf(car)); std::vector<float> all;
            for (int i = 0; i < 90; i++) { ComputedEngineState s; s.rpm = 5000, s.throttle = 1, s.fuel = true, s.left = s.right = 1, s.valve = i < 45 ? !shut : then; e.Set(0, s); std::vector<float> out(1470 * 2, 0.f); e.MixStream(out.data(), 1470); for (size_t k = 0; k < out.size(); k += 2) all.push_back(out[k]); }
            return all;
        };
        const auto open = drive(false, 1), shut = drive(true, 0), again = drive(true, 1); const size_t late = 1470 * 75;
        const auto sharp = [&](const std::vector<float>& x) { double sum = 0; for (size_t i = late; i < x.size(); i++) sum += (x[i] - x[i - 1]) * (x[i] - x[i - 1]); return std::sqrt(sum / double(x.size() - late)); };
        const auto loud = [&](const std::vector<float>& x) { return Loud({x.begin() + long(late), x.end()}); };
        std::printf("valve closed: %.2f as loud, %.2f as sharp\n", loud(shut) / loud(open), sharp(shut) / sharp(open));
        Check(loud(shut) < .7 * loud(open) && loud(shut) > .15 * loud(open), "the closed valve's loudness"); Check(sharp(shut) < .45 * sharp(open), "the closed valve is as sharp");
        Check(std::equal(open.begin() + long(late), open.end(), again.begin() + long(late)), "open again, another engine");
    }
    { // the valve opens with the foot, at full throttle still, and the rev limiter does not open it
        auto air = [](bool lifted, bool fuel) {
            ComputedEngines e; computed::Car car; car.layout = "I6", car.cc = 3000, car.boost = 1, car.turbo = computed::Car::kSport; e.Add(0, DescriptionOf(car)); Play(e, 5000, 1, 2);
            ComputedEngineState s; s.rpm = 5000, s.throttle = 1, s.fuel = fuel, s.left = s.right = 1, s.lifted = lifted; e.Set(0, s);
            std::vector<float> out(1470 * 2, 0.f); e.MixStream(out.data(), 1470); double sum = 0, last = 0, before = 0;
            for (size_t i = 0; i < out.size(); i += 2) { const double d = out[i] - 2 * last + before; before = last, last = out[i]; if (i > 200) sum += d * d; }
            return sum;
        };
        const double shut = air(false, true); Check(air(true, true) > 2 * shut, "the valve waits for the throttle"); Check(air(false, false) < 1.5 * shut, "the limiter opens the valve");
    }
    { // a surge is slow enough for each gulp to be heard by itself, everywhere but in the rally cars; the 330Ci breathes out first
        const auto valve = [](computed::Car::Turbo turbo, bool breath, bool rally = false) { computed::Car car; car.layout = rally ? "I4" : "I6", car.cc = 2000, car.boost = 1, car.turbo = turbo, car.breathThenSurge = breath, car.racing = rally; return DescriptionOf(car).valve; };
        for (const auto turbo : {computed::Car::kRace, computed::Car::kFlutter, computed::Car::kRacingCar}) { const auto v = valve(turbo, false); Check(v.gulps > 5 && v.gulps < 15 && v.bounce == 0, "a surge too fast"); }
        Check(valve(computed::Car::kFlutter, true).after > .3f && valve(computed::Car::kFlutter, false).after == 0 && valve(computed::Car::kRacingCar, false, true).gulps == 17, "whose surge");
    }
    { // two valves a cylinder: the notes between the firings are heard, in every size and layout; some cars stay out
        for (const char* id : {"a2ran", "n270n", "efesr", "zbj5n", "zbc3n", "zsu3n"}) Check(!OldTwoValve(id), std::string(id) + " rumbles");
        Check(OldTwoValve("zvg1n") && OldTwoValve("cc69n") && OldTwoValve("n24zn"), "who rumbles");
        const auto between = [](const char* layout, int cc, bool old) {
            computed::Car car; car.layout = layout, car.cc = cc, car.limit = 7000, car.twoValve = old, car.seed = 77;
            ComputedEngines e; e.Add(0, DescriptionOf(car)); Play(e, 3000, 1, .4); const auto x = Play(e, 3000, 1, 1.6); // 25 Hz = half an order
            const int n = layout[1] - '0'; double all = 0, side = 0; for (float v : x) all += v * v / double(x.size());
            for (int k = 1; k < 4 * n; k++) { if (k % n == 0) continue; double a = 0, b = 0; for (size_t i = 0; i < x.size(); i++) { const double w = 2 * 3.14159265358979 * 25 * k * double(i) / kSampleRate; a += x[i] * std::cos(w), b += x[i] * std::sin(w); } side += 2 * (a * a + b * b) / double(x.size()) / double(x.size()); }
            return side / all;
        };
        for (const auto& [layout, cc] : {std::pair{"L4", 1600}, {"L6", 2400}, {"V6", 2400}}) { const double now = between(layout, cc, true), was = between(layout, cc, false); std::printf("%s: %.3f of the sound between the firings, %.3f with four valves\n", layout, now, was); Check(now > 1.5 * was, std::string(layout) + " does not rumble"); }
    }
    if (argc > 1) {
        const std::string d = argv[1];
        const CarParamTables t(File(d + "/carparam/usa_gtmode_data.dat.gz")); const auto names = ParseUniStrDb(File(d + "/carparam/usa_unistrdb.dat.gz"));
        std::map<std::string, int> layouts; std::set<uint32_t> seen; int cars = 0; double softest = 9, loudest = 0, slowest = 0, spent = 0, build = 0; std::string soft, loud, slow;
        std::vector<uint32_t> ids; for (uint32_t i = 0; i < t.RowCount(kTableEngine); i++) if (const uint32_t id = t.RowAs<EngineRow>(kTableEngine, i).carId; seen.insert(id).second) ids.push_back(id);
        std::mutex mutex; std::string failed; std::vector<std::thread> threads;
        for (size_t part = 0; part < 4; part++) threads.emplace_back([&, part] { try { for (size_t i = part; i < ids.size(); i += 4) {
            const uint32_t id = ids[i];
            auto c = CatalogueCarConfig(t, id); if (!c) continue;
            for (int turbo = 0; turbo < 2; turbo++) {
                if (turbo) { bool any = false; for (uint32_t k = 0; k < t.RowCount(kTableTurboKit); k++) if (const auto& r = t.RowAs<TurboKitRow>(kTableTurboKit, k); r.carId == id && r.stage) c->turboKit = uint16_t(k), any = true; if (!any || i / 4 % 9) continue; }
                const auto car = gt2game::ComputedCarOf(t, names, *c, true); const std::string id5 = UnpackCarId(id);
                ComputedEngines e; const auto t0 = std::chrono::steady_clock::now(); e.Add(0, DescriptionOf(car)); const double built = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
                const auto t1 = std::chrono::steady_clock::now();
                Play(e, car.idle, 0, .15); const auto pull = Play(e, car.limit * .8, 1, .5); Play(e, car.limit * .7, 0, .1); Play(e, car.limit, 1, .05, false);
                const double cost = std::chrono::duration<double>(std::chrono::steady_clock::now() - t1).count() / .8, l = Loud({pull.begin() + 8820, pull.end()}); const std::scoped_lock lock(mutex); build = std::max(build, built); spent += cost; if (cost > slowest) slowest = cost, slow = id5;
                if (l < softest) softest = l, soft = id5; if (l > loudest) loudest = l, loud = id5;
                Check(l > .07 && l < .38, id5 + " " + car.layout + " loudness " + std::to_string(l));
                if (!turbo) layouts[car.layout + (car.diesel ? " diesel" : "")]++; cars++;
            }
        } } catch (const std::exception& e) { const std::scoped_lock lock(mutex); failed = e.what(); } });
        for (std::thread& thread : threads) thread.join();
        Check(failed.empty(), failed);
        std::printf("%d engines, loudness %.3f (%s) to %.3f (%s), cost %.2f%% of a core each, the worst %.2f%% (%s), built in %.0f ms at most\n", cars, softest, soft.c_str(), loudest, loud.c_str(), spent / cars * 100, slowest * 100, slow.c_str(), build * 1000);
        for (const auto& [name, n] : layouts) std::printf("%s: %d  ", name.c_str(), n);
        std::puts("");
        auto named = [&](const char* id) { return gt2game::ComputedCarOf(t, names, *CatalogueCarConfig(t, PackCarId(id)), true); };
        Check(named("zbc3n").layout == "I6" && named("zbc3n").ownM54 && named("zbc3n").boost == 0 && named("zsu3n").layout == "Boxer4" && named("zsu3n").boost > .3 && named("zse1n").diesel && named("zse1n").boost > .3 && named("zft6n").layout == "L2" && named("zft6n").cc == 652, "what the tables say");
        for (const auto& [id, order] : std::map<std::string, double>{{"zbc3n", 3}, {"z0800", 2}, {"zsu3n", 2}, {"zse1n", 2}, {"zft6n", 1}}) { // the note of its firing
            const auto car = named(id.c_str()); ComputedEngines e; e.Add(0, DescriptionOf(car)); const double rpm = car.limit * .55; Play(e, rpm, 1, .5); const auto x = Play(e, rpm, 1, 1);
            auto power = [&](double hz) { double a = 0, b = 0; for (size_t i = 0; i < x.size(); i++) { const double p = 6.283185307 * hz * double(i) / kSampleRate; a += x[i] * std::cos(p), b += x[i] * std::sin(p); } return a * a + b * b; };
            const double base = rpm / 60 * order; double on = 0, off = 0; for (int k = 1; k <= 4; k++) on += power(base * k), off += power(base * (k - .37));
            Check(on > 20 * off, id + " does not fire at its note");
        }
        { // who pops on carburettors, as sold and with the biggest kit and exhaust
            std::map<std::string, std::array<int, 2>> pops; int others = 0;
            for (const uint32_t id : ids) for (int kit = 0; kit < 2; kit++) {
                auto c = CatalogueCarConfig(t, id); if (!c) continue;
                if (kit) for (uint32_t k = 0; k < t.RowCount(kTableNaTune); k++) if (const auto& r = t.RowAs<EngineTuneRow>(kTableNaTune, k); r.carId == id && r.stage >= t.RowAs<EngineTuneRow>(kTableNaTune, c->naTune).stage) c->naTune = uint16_t(k);
                if (kit) c->exhaustByte = 3;
                audio::CarSoundSetup setup; gt2game::FitCarburettors(setup, t, *c); const int n = setup.carburettorPops.strength;
                if (dyno::Carburettor(id)) pops[UnpackCarId(id)][size_t(kit)] = n; else others += n != 0;
            }
            Check(!others, "a car without carburettors pops by itself");
            for (const auto& [id, n] : pops) std::printf("%s %d/%d  ", id.c_str(), n[0], n[1]);
            std::puts("");
            for (const auto& [id, n] : pops) if (const uint32_t p = PackCarId(id); dyno::Injected(p)) Check(!n[0] && (n[1] > 0) == dyno::Tunable(p), id + " is injected"); else Check(n[0] > 0 && n[1] > n[0], id + ": its carburettors");
        }
        if (argc > 2) for (const char* id : {"zbc3n", "zsu3n", "zse1n", "zbcdn", "zft6n", "a28bn", "t2ssn", "z0800", "vcs6n", "h2ign"}) if (const auto c = CatalogueCarConfig(t, PackCarId(id))) {
            const auto car = gt2game::ComputedCarOf(t, names, *c, true); ComputedEngines e; e.Add(0, DescriptionOf(car)); std::ofstream out(std::string(argv[2]) + "/" + id + ".f32", std::ios::binary);
            auto add = [&](double r, double th, double s, bool f = true) { const auto x = Play(e, r, th, s, f); out.write(reinterpret_cast<const char*>(x.data()), std::streamsize(x.size() * 4)); };
            add(car.idle, 0, 1.5); for (int i = 0; i < 120; i++) add(car.limit * (.3 + .7 * i / 120), 1, 1 / 30.); for (int i = 0; i < 90; i++) add(car.limit * (1 - .7 * i / 90), 0, 1 / 30.);
        }
    }
    std::puts("computed engine checks passed");
} catch (const std::exception& e) { std::cerr << "FAILED: " << e.what() << "\n"; return 1; } }

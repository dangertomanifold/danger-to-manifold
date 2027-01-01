#include "gt2formats/backyard_mods.h"
#include "gt2formats/dyno_tune.h"
#include "gt2formats/fuel_parts.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <map>
#include <mutex>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>

#include "gt2formats/car_info.h"
#include "gt2formats/car_params.h"
#include "game/sim/car_body.h"
#include "game/sim/car_setup.h"

namespace gt2::dyno {
namespace {

using Row = std::array<double, kZones>;
constexpr Row kFactoryIgnition = {22, 21, 22, 24, 26};
constexpr Row kBestIgnition = {28, 28, 29, 31, 33};  // degrees of best torque without boost
constexpr Row kKnockLimit = {23, 21, 22, 24, 26};
constexpr Row kBoostReach = {.30, .75, 1, 1, .95};   // share of the kit's boost the turbo can make
constexpr Row kDieselReach = {.70, 1, 1, 1, .92};     // small variable vanes: the boost comes early
const Row& Reach(const Parts& p) { return p.diesel ? kDieselReach : kBoostReach; }
constexpr Row kPortAir = {1, 1.01, 1.02, 1.03, 1.03}, kExhaustAir = {1, 1.01, 1.02, 1.04, 1.06}, kCamAir = {.94, .98, 1.01, 1.05, 1.1};
// The share of the kit's boost without a map and with the base map, by turbo stage: about 40 % and 60 % of the gain.
constexpr std::array<double, 5> kFactoryBoost = {0, .18, .40, .42, .40}, kBaseBoost = {0, .42, .78, .70, .66};
constexpr int kFactoryTurboBoost10 = 7, kFactoryDieselBoost10 = 12;
int FactoryBoost10(const Parts& p) { return p.diesel ? kFactoryDieselBoost10 : kFactoryTurboBoost10; }
constexpr double kStoich = 12.6; // the mixture the factory map gives a stock engine at full load

double At(const Row& row, double x) {
    const int j = std::clamp(int(std::floor(x)), 0, kZones - 2);
    const double u = std::clamp(x - j, 0.0, 1.0);
    return row[size_t(j)] + (row[size_t(j) + 1] - row[size_t(j)]) * u;
}
Row Values(const std::array<int, kZones>& v, double scale = 1) {
    Row r{};
    for (size_t i = 0; i < r.size(); i++) r[i] = v[i] * scale;
    return r;
}

struct Engine {
    Row knock{}, mixture{}, air{1, 1, 1, 1, 1};
    double jet = 0, slope = 0; // what this engine draws through the same jets: overall, and more at the top
};
Engine EngineOf(uint32_t seed) {
    Engine e;
    if (!seed) return e;
    uint64_t s = seed % 2147483646u + 1;
    auto next = [&] { s = s * 16807 % 2147483647; return double(s) / 2147483647 * 2 - 1; };
    for (int i = 0; i < 5; i++) next();
    for (double& v : e.knock) v = next() * 2.5;
    for (double& v : e.mixture) v = next() * .35;
    for (double& v : e.air) v = 1 + next() * .05;
    e.jet = next() * .06, e.slope = next() * .05;
    return e;
}

double IgnitionLoss(double best, double timing) {
    const double d = timing - best;
    return d > 0 ? 1 - .002 * d * d : 1 - .0011 * d * d;
}

double AirOf(const Engine& e, const Parts& p, double x, double boost) { // against stock, without the boost the MAP sensor sees
    double air = At(e.air, x);
    if (p.ports) air *= At(kPortAir, x);
    if (p.exhaust) air *= At(kExhaustAir, x);
    if (p.cams) air *= At(kCamAir, x);
    return air * (1 + .1 * boost);
}

// Charge cooling of the expansion's turbo kits: without an intercooler hot, thin air reaches the engine.
struct Cooling { double knock, density, heat; }; // per bar: degrees of knock limit, share of the air, exhaust temperature
constexpr std::array<Cooling, 4> kCooling{Cooling{-3.5, -.045, 35}, Cooling{0, 0, 0}, Cooling{1, .012, -12}, Cooling{-1.2, -.018, 14}};
Cooling CoolingOf(const Parts& p) {
    if (p.original || !p.Turbo()) return kCooling[1];
    if (!p.turboStage) return kCooling[p.intercooler == kStockCooler ? 1 : 2]; // the factory turbo as sold is the measure
    return kCooling[size_t(p.intercooler)];
}

// The most fuel the pump and the injectors deliver, as rpm of a stock engine without boost.
double FuelFlow(const Parts& p) {
    const double sold = p.turboStage >= 2 && p.fuel ? 25000 : p.factoryTurbo ? p.ShortOfFuel() ? 12500 : 14500 : p.carburettor && !p.Turbo() ? 12500 : 9500;
    return std::max(sold, p.fuel >= 2 ? 36000.0 : p.fuel ? p.factoryTurbo ? 22000.0 : 16000.0 : 0.0);
}
constexpr double kColdPlugs = 1; // degrees of knock limit
int SpringBoost10(const Parts& p, size_t zone);
int LeastBoost10(const Parts& p, size_t zone) { return p.springOnly ? SpringBoost10(p, zone) : 0; } // for who looks for a better map
int MostBoost10(const Parts& p, size_t zone) { return p.springOnly ? SpringBoost10(p, zone) : BoostLimit10(p); }
double Spark(const Parts& p, double boost) { return p.WeakSpark() ? 1 - kSparkLoss * std::max(0.0, boost - kSparkBoost10 / 10.0) : 1; } // the share of the sparks that jump

struct Cell { double torque, afr, knock, exhaustTemp, boost, duty, misfire; };
// `forcedAfr` > 0 sets the mixture instead of the fuel correction.
Cell CellOf(const Engine& e, const Parts& p, double x, double boostAsked, double timing, double fuelPercent, double heatShare, double forcedAfr = 0, double room = 0 /* degrees more before it knocks: a part of the charge */) {
    const double boost = p.Turbo() ? std::min(boostAsked, p.boostCap10 / 10.0 * At(Reach(p), x)) : 0;
    const Cooling cooling = CoolingOf(p);
    const double density = 1 + cooling.density * boost, rpm = 2500 + x * 1000, air = AirOf(e, p, x, boost) * density;
    const double cap = FuelFlow(p), unit = (1 + boost) * rpm;
    const double wanted = forcedAfr > 0 ? kStoich * air / forcedAfr : 1 + fuelPercent / 100;
    const double duty = unit * wanted / cap, fuel = std::min(wanted, cap / unit), afr = std::clamp(kStoich * air / fuel, 8.0, 22.0);
    const double best = At(kBestIgnition, x) - 3 * boost, late = std::max(0.0, best - timing);
    // heatShare: 0 a cold pull, 1 a race, above it antilag burning fuel in the manifold.
    const double egt = p.diesel ? 690 + (60 + cooling.heat) * boost + 8 * late + 55 * std::max(0.0, 12.6 - afr) + 30 * std::max(0.0, heatShare - 1) : 760 + (60 + cooling.heat) * boost + 8 * late + 45 * (afr - 12) + 30 * std::max(0.0, heatShare - 1), hot = std::max(0.0, egt - 940) / 50;
    const double limit = p.diesel ? 99 : At(kKnockLimit, x) + (p.Turbo() ? 0 : 4) + (p.forged ? 1.5 : 0) + (p.plugs == 1 || p.plugs == 2 ? kColdPlugs : 0) + At(e.knock, x) - (6.5 - cooling.knock) * boost +
                         (afr > 12 ? 1.8 * (12 - afr) : 1.8 * (1 - std::exp(-1.1 * (12 - afr)))) - heatShare * (.8 + 2.5 * hot) + room;
    const double knock = std::max(0.0, timing - limit), bestAfr = 12.6 + At(e.mixture, x);
    // A diesel burns whatever little fuel it gets: short of it, the torque follows the fuel.
    const double mixture = std::max(p.diesel && duty > 1 && afr > bestAfr ? bestAfr / afr : .3, 1 - .035 * (afr - bestAfr) * (afr - bestAfr));
    const double spark = Spark(p, boost), torque = spark * density * (1 + 1.06 * boost - .9 * std::pow(std::max(0.0, boost - 1.25), 2)) * IgnitionLoss(best, timing) * mixture * std::max(.35, 1 - .045 * knock - .06 * hot * heatShare);
    return {torque, afr, knock, egt, boost, duty, 1 - spark};
}

// The air corrector works against the main jet as the air speed rises.
constexpr Row kAirJetReach = {0, .1, .35, .7, 1};
constexpr double kAirJetFuel = .012;        // one step at the top
constexpr Row kStandoff = {.06, .03, 0, 0, 0}; // sharp cams blow back through the venturi at low revs: fuelled twice
constexpr double kSharpSlope = .04; // and pull harder on it at the top
struct JetRange { int main[2], air[2], distributor[2]; };
constexpr JetRange kJetRange{{-8, 10}, {-10, 10}, {-15, 14}};

// A carburettor meters by the air itself, so the mixture follows most of what the engine breathes.
int JetFuel(const Engine& e, const Parts& p, size_t zone, double boost, int mainJet, int airJet) {
    const double x = double(zone), air = AirOf({}, p, x, boost) * (1 + CoolingOf(p).density * boost) * (1 + .7 * (e.air[zone] - 1));
    const double strength = (1 + kMainJetFuel * mainJet + e.jet) * (1 + (e.slope + (p.cams ? kSharpSlope : 0) - kAirJetFuel * airJet) * kAirJetReach[zone]) * (1 + (p.cams ? kStandoff[zone] : 0));
    return int(std::lround((air * strength - 1) * 100));
}
int DistributorTiming(const Parts& p, size_t zone, double boost, int distributor) {
    return int(std::lround(kFactoryIgnition[zone] - (7.5 - CoolingOf(p).knock) * boost)) + distributor;
}
double BoostAt(const Parts& p, size_t zone, int boost10) { return p.Turbo() ? std::min(boost10 / 10.0, p.boostCap10 / 10.0 * Reach(p)[zone]) : 0; }

struct Best { Map map; Row torque{}; };
// The three settings of a carburettor car serve the whole range: the most power over all zones, not the best of each.
// `clean`: only what does not knock on the hot engine of a race.
Best BestJets(const Parts& p, uint32_t seed, bool clean = false) {
    Best best;
    double most = 0;
    const Engine e = EngineOf(seed);
    const int air = StockFuelling(p) ? 0 : 8;
    for (int main = -6; main <= 6; main++)
        for (int corrector = -air; corrector <= air; corrector++)
            for (int turn = -8; turn <= 14; turn++) {
                std::array<int, kZones> boost10{};
                Row torque{};
                double sum = 0;
                for (size_t i = 0; i < size_t(kZones); i++) {
                    for (int b = LeastBoost10(p, i); b <= MostBoost10(p, i); b++) {
                        const double boost = BoostAt(p, i, b);
                        const Cell c = CellOf(e, p, double(i), b / 10.0, DistributorTiming(p, i, boost, turn), JetFuel(e, p, i, boost, main, corrector), 1);
                        if (c.duty <= 1 && c.torque > torque[i] + 1e-9 && (!clean || c.knock <= kKnockShown)) torque[i] = c.torque, boost10[i] = b;
                    }
                    sum += torque[i] * (2500 + 1000 * double(i));
                }
                if (sum <= most + 1e-9) continue;
                if (clean) { // between the zones too
                    Map m;
                    m.seed = seed, m.boost10 = boost10, m.mainJet = main, m.airJet = corrector, m.distributor = turn;
                    SetJets(m, p);
                    double knock = 0;
                    for (int i = 0; i < kZones; i++) knock = std::max(knock, RaceKnock(p, m, i));
                    if (knock > kKnockShown) continue;
                }
                most = sum, best.torque = torque;
                best.map.boost10 = boost10, best.map.mainJet = main, best.map.airJet = corrector, best.map.distributor = turn;
            }
    best.map.seed = seed;
    SetJets(best.map, p);
    return best;
}
const Best& BestOf(const Parts& p, uint32_t seed) {
    static std::map<std::pair<uint64_t, uint32_t>, Best> cache;
    static std::mutex mutex;
    const std::lock_guard lock(mutex);
    const auto key = std::pair(uint64_t(p.Key()) | uint64_t(p.springOnly) << 32 | uint64_t(p.springRoom10) << 33, seed);
    if (const auto found = cache.find(key); found != cache.end()) return found->second;
    if (p.carburettor) return cache.emplace(key, BestJets(p, seed)).first->second;
    Best best;
    best.map.seed = seed;
    const Engine e = EngineOf(seed);
    for (size_t i = 0; i < size_t(kZones); i++) {
        const double x = double(i);
        for (int b = LeastBoost10(p, i); b <= MostBoost10(p, i); b++)
            for (int t = 5; t <= 40; t++)
                for (int f = -20; f <= 80; f++) {
                    const Cell c = CellOf(e, p, x, b / 10.0, t, f, 1);
                    if (c.duty <= 1 && c.torque > best.torque[i] + 1e-9) {
                        best.torque[i] = c.torque;
                        best.map.boost10[i] = b, best.map.ignition[i] = t, best.map.fuel[i] = f;
                    }
                }
    }
    return cache.emplace(key, best).first->second;
}

// A stock engine on its factory map gives the power of the tables; a perfect map a little more.
double StockShare(double x, const Parts& of) {
    const auto make = [](bool withTurbo, bool diesel, bool carburettor = false) {
        Row r{};
        Parts stock;
        stock.diesel = diesel, stock.carburettor = carburettor;
        if (withTurbo) stock.original = stock.factoryTurbo = true, stock.boostCap10 = FactoryBoost10(stock);
        const Best& best = BestOf(stock, 0);
        const Map map = FactoryMap(stock);
        for (size_t i = 0; i < r.size(); i++)
            r[i] = CellOf({}, stock, double(i), map.boost10[i] / 10.0, withTurbo || diesel ? map.ignition[i] : kFactoryIgnition[i], map.fuel[i], 1).torque / best.torque[i];
        return r;
    };
    static const Row plain = make(false, false), boosted = make(true, false), diesel = make(true, true), plainDiesel = make(false, true);
    static const Row jets = make(false, false, true), boostedJets = make(true, false, true);
    if (of.carburettor && !of.diesel) return At(of.factoryTurbo ? boostedJets : jets, x);
    return At(!of.factoryTurbo ? of.diesel ? plainDiesel : plain : of.diesel ? diesel : boosted, x);
}

// What the ECU asks for with the throttle wide open: the five zones, and what the tables have between them. `raw` is the engine speed in zones, not clamped.
struct Asked { double boost, ignition, fuel; };
Asked AskedAt(const Parts& p, const Map& m, double raw) {
    const double x = std::clamp(raw, 0.0, double(kZones - 1));
    Asked a{At(Values(m.boost10, .1), x), At(Values(m.ignition), x), At(Values(m.fuel), x)};
    if (!m.tables || !m.tables->ready) return a;
    const double at = std::clamp((raw + 1.5) * 10, 0.0, double(kFinePoints - 1));
    const size_t i = std::min(size_t(at), size_t(kFinePoints - 2));
    const auto more = [&](size_t k) { const auto& d = m.tables->detail[k]; return double(d[i]) + double(d[i + 1] - d[i]) * (at - double(i)); };
    if (a.boost > 0) a.boost = std::clamp(a.boost + more(0), 0.0, std::max(a.boost, BoostLimit10(p) / 10.0));
    a.ignition = std::clamp(a.ignition + more(1), -10.0, 55.0), a.fuel = std::clamp(a.fuel + more(2), -60.0, 120.0);
    return a;
}

// Original cars: whatever their part tables give, the factory map leaves about 40 % of the gain and, with the Computer
// part, the base map about 60 %. The model's loss against the best map is bent to that.
double OriginalMultiplier(const Parts& p, const Map& m, double rpm, double heat) {
    if (p.ShortOfFuel()) { // what the same map makes with enough fuel, less what is missing
        Parts fed = p;
        fed.fuel = 1;
        return OriginalMultiplier(fed, m, rpm, heat) * Read(p, m, rpm, heat).multiplier / std::max(.01, Read(fed, m, rpm, heat).multiplier);
    }
    const double x = std::clamp((rpm * 100 / p.revScale100 - 2500) / 1000, 0.0, double(kZones - 1)), best = 1 / StockShare(x, p);
    // Better fuelling and ignition raise what a perfect map gives by `more`, weak coils lower it; the factory or base map keeps the power it had.
    const double more = p.fuel || p.plugs || p.WeakSpark() ? At(BestOf(p, m.seed).torque, x) / At(BestOf(p.StockFuel(), m.seed).torque, x) : 1, top = best * more;
    const double start = Read(p, p.BoughtEcu() ? BaseMap(p, m.seed) : FactoryMap(p, m.seed), rpm, 1).multiplier / top;
    const double wanted = (1 + (p.BoughtEcu() ? .6 : .4) * (p.partsGain - 1)) / p.partsGain / top;
    const double soot = p.diesel ? kSmokePower[size_t(std::clamp(m.smoke, 0, 2))] : 1; // not bent with the rest
    // Where the base map is nearly perfect already no bend can meet both: with a steep one, or none from one speed to the next, the curve had a hole there.
    const double most = p.BoughtEcu() ? 2.0 : 4.0;
    const double bend = wanted < .995 && !p.Stock() && (p.BoughtEcu() || start < .995) ? std::clamp(std::log(wanted) / std::min(std::log(start), -.001), .1, most) : 1;
    return soot * top * std::pow(std::max(.01, Read(p, WithoutSmoke(m), rpm, heat).multiplier / top), bend);
}

std::map<uint16_t, Map> maps;
std::map<std::pair<uint16_t, uint32_t>, Map> worked; // CurrentMap()'s, of the maps that need work: by the parts
std::filesystem::path storePath;
std::recursive_mutex storeMutex;

thread_local bool previewing = false;
thread_local const Map* previewMap = nullptr;
thread_local double previewHeat = 1;

} // namespace

uint32_t Parts::Key() const {
    // The keys are saved with the maps: 0 has always been a big turbo with the fuel it needs.
    const int fuel = ShortOfFuel() ? 3 : turboStage >= 2 && this->fuel == 1 ? 0 : this->fuel;
    return uint32_t(turboStage & 7) | uint32_t(boostCap10 & 63) << 3 | uint32_t(exhaust) << 9 | uint32_t(cams) << 10 | uint32_t(ports) << 11 |
           uint32_t(forged) << 12 | uint32_t(computer) << 13 | uint32_t(original) << 14 | uint32_t(factoryTurbo) << 15 | uint32_t(carburettor) << 16 |
           uint32_t(intercooler & 3) << 17 | uint32_t(diesel) << 19 |
           uint32_t(fuel & 3) << 20 | uint32_t(plugs & 3) << 22;
}

bool SameParts(uint32_t savedKey, const Parts& p) {
    constexpr uint32_t kFuelBits = 3u << 20;
    if ((savedKey & 7) >= 2 && (savedKey & kFuelBits) == 1u << 20) savedKey &= ~kFuelBits; // the small set next to the kit's own changed nothing
    return savedKey == p.Key();
}

bool Tunable(uint32_t carId) { // "z" + a letter; the characters are packed as 1 + index in "0-9a-z"
    return (carId >> 24 & 0x3F) == 36 && (carId >> 18 & 0x3F) >= 11 && carId >> 30 == 0;
}

bool Active(uint32_t carId, const CarConfig& config) { return Tunable(carId) || config.pad82 != 0; }

bool Carburettor(uint32_t carId) {
    static const std::set<uint32_t> cars = [] {
        std::set<uint32_t> s;
        for (const char* id : {"t22gn", "t22hn", "ios2n", "ios4n", "ioeun", "usccr", "uscon", "uf40n", "uf4lr", "us35n", "us36n", "us50n", "us51n", "cc67n", "c427n",
                               "cc69n", "um67n", "ulgxn", "ulcun", "ulsbn", "ulrrn", "dcc1n", "dcchn", "s236n", "n24zn", "n271n", "iio5n", "ilstn", "ld6cn", "brm1r",
                               // GT4 cars, mechanical injection included
                               "z0021", "z0027", "z0028", "z0031", "z0036", "z0041", "z0043", "z0052", "z0069", "z0127", "z0131", "z0135", "z0136", "z0150", "z0156", "z0167",
                               "z0170", "z0173", "z0179", "z0279", "z0295", "z0315", "z0352", "z0354", "z0366", "z0380", "z0387", "z0533", "z0567", "z0573", "z0576", "z0582",
                               "z0594", "z0598", "z0604", "z0650", "z0651", "z0657", "z0662", "z0663", "z0665", "z0671", "z0679", "z0682", "z0691", "z0692", "z0693", "z0699",
                               "z0704", "z0706", "z0711", "z0712", "z0713", "z0714", "z0725", "z0731", "z0763", "z0786", "z0800", "z0817", "z0818", "z0836", "z0837", "z0851",
                               "z0875", "z0876", "z0924", "z0935", "z0936", "z0937", "z0948", "z0960", "z1044", "z0394", "z0652",
                               // ours
                               "zvg1n", "zhc3n", "zft6n", "zft2n", "zfs1n", "zfs2n", "zfs8n", "zfs9n", "zb02n", "zar1n", "zvk1n", "znb5n", "zcs7n"})
            s.insert(PackCarId(id));
        return s;
    }();
    return cars.contains(carId);
}

bool Injected(uint32_t carId) { // Golf I GTI twice (K-Jetronic; ours loses it to the Webers), Renault 5 Turbo, 300 SL, 2002 Turbo, Audi quattro (K-Jetronic)
    static const std::set<uint32_t> cars{PackCarId("zvg1n"), PackCarId("z0948"), PackCarId("z0173"), PackCarId("z0387"), PackCarId("z0960"), PackCarId("z0652")};
    return cars.contains(carId);
}

bool FuelComputer(uint32_t carId) { // the 106 1.5 D, the C15, the 306 with the XUD9, the C 250, the Xantia and the Chaser have a pump and nothing else
    static const std::set<uint32_t> pumps{PackCarId("zpa6n"), PackCarId("zct5n"), PackCarId("zpd3n"), PackCarId("zmc2n"), PackCarId("zcx2n"), PackCarId("ztc2n")};
    return !Carburettor(carId) && !pumps.contains(carId);
}

bool FactoryTunable(uint32_t carId) { // Alfa Romeo 147 and 156: Bosch Motronic, the EDC15 of the JTD
    static const std::set<uint32_t> cars{PackCarId("z0022"), PackCarId("z0087"), PackCarId("ia56n"), PackCarId("z0805"), PackCarId("ia54n"), PackCarId("zia6n"), PackCarId("zia4n")};
    return cars.contains(carId);
}

bool HighRevs(uint32_t carId) { return carId == PackCarId("zhc3n"); }

bool Diesel(uint32_t carId) {
    static const std::set<uint32_t> cars{PackCarId("zbdbn"), PackCarId("zbddn"), PackCarId("zbcdn"), PackCarId("zbcdr"), PackCarId("z0395"), PackCarId("zpa6n"), PackCarId("zse1n"), PackCarId("zvgdn"), PackCarId("zvgsn"), PackCarId("zct5n"), PackCarId("zbn3n"), PackCarId("zaa9n"), PackCarId("zia4n"), PackCarId("zpd3n"), PackCarId("zvl7n"), PackCarId("zmc2n"), PackCarId("zph2n"), PackCarId("zaj4n"), PackCarId("zcx2n"), PackCarId("ztc2n"), PackCarId("zhd2n"), PackCarId("zff8n"), PackCarId("zaa3n"), PackCarId("zov2n")};
    return cars.contains(carId);
}

bool TunerBuilt(uint32_t carId) {
    static const std::set<uint32_t> cars = [] {
        std::set<uint32_t> s;
        for (const char* id : {// GT2: Tommykaira, Mugen, Spoon
                               "k213n", "k231n", "k232n", "k233n", "k234n", "k2z3n", "k2zzn", "h2m2n", "h2man", "h2mbn", "h2mcn", "h2mdn", "h2mfn", "h2min", "h2mpn", "h2mwn",
                               "h2scn", "h2sin", "h2ssn",
                               // Nismo and the R390, RUF, TRD and Tom's, the Mazdaspeed roadsters, Motorsport Elise, RS200 rally car
                               "n-00n", "n24pn", "n260n", "n270n", "n2rnn", "nl33n", "n23nn", "n24nn", "bu41n", "bu42n", "bub2n", "buc1n", "buc9n", "bucrn", "buctn", "buthn",
                               "t-rdn", "t22dn", "t29nn", "t2t1n", "t2t2n", "t2t8n", "t2x3n", "a2abn", "a2rcn", "iomsn", "efe2n",
                               // GT4: Spoon Fit, RUF, Modellista, Nismo, Amuse, Mugen, Tom's, Tommy kaira, M3 GTR, Motorsport Elise, the 539 hp GT-R
                               "z0148", "z0189", "z0322", "z0581", "z0222", "z0351", "z0482", "z0491", "z0868", "z0372", "z1039", "z0480", "z0535", "z0551", "z0563", "z0764", "z0770"})
            s.insert(PackCarId(id));
        return s;
    }();
    return cars.contains(carId);
}

namespace {
int CamSeed(uint32_t seed, int which) { return seed ? int(uint64_t(seed + uint32_t(which) * 7919u) * 2654435761u % 0x100000000u >> 16) % 7 - 3 : 0; } // -3..3
CamSpan FactoryCamSpan(const Parts& p) {
    const auto share = [&](double of) { return int(std::lround(p.camLimit * of / 100)) * 100; };
    return {share(.3), p.camMode == kCamSwitch ? p.vtecFactory : share(.75)};
}
// Most advance around the torque peak, less of it at idle's end and at the red line. An estimate: the makers do not publish theirs.
double FactoryCam(const Parts& p, double rpm) {
    const auto smooth = [](double x) { return x = std::clamp(x, 0., 1.), x * x * (3 - 2 * x); };
    const double peak = std::max(1000., p.camPeak * .9), top = std::max(peak + 1000., double(p.camLimit));
    return rpm < peak ? 18 + 14 * smooth((rpm - peak * .4) / (peak * .6)) : 32 - 24 * smooth((rpm - peak) / (top - peak));
}
double AlongZones(const Parts& p, double rpm, const std::array<double, kZones>& v) { return At(v, (rpm * 100 / p.revScale100 - 2500) / 1000); }
} // namespace

CamSpan CamSpanOf(const Parts& p, const Map& m) {
    CamSpan s = FactoryCamSpan(p);
    if (m.camOn100) s.on = m.camOn100 * 100;
    if (p.camMode == kCamSwitch) s.off = m.camOff ? s.off : Changeover(p, m);
    else if (m.camOff100) s.off = m.camOff100 * 100;
    return s;
}
CamSpan IdealCamSpan(const Parts& p, uint32_t seed) { // sharper cams start to breathe later and want their overlap for longer
    const CamSpan made = FactoryCamSpan(p);
    return {made.on - 300 + 150 * p.camStage + 50 * CamSeed(seed, 1), p.camMode == kCamSwitch ? IdealChangeover(p, seed) : made.off + 200 + 200 * p.camStage + 50 * CamSeed(seed, 2)};
}
int FactoryCamAngle(const Parts& p, int zone) { return int(std::lround(FactoryCam(p, p.ZoneRpm(zone)))); }
int CamAngle(const Parts& p, const Map& m, int zone) { return m.camSet ? m.camAngle[size_t(zone)] : FactoryCamAngle(p, zone); }
int IdealCamAngle(const Parts& p, uint32_t seed, int zone) { // sharp cams overlap by themselves: less at the bottom, a little more at the top
    static constexpr std::array<double, kZones> kSharp{-4, -3, -1, 2, 3};
    return std::clamp(FactoryCamAngle(p, zone) + int(std::lround(kSharp[size_t(zone)] * p.camStage)) + (p.exhaust ? 2 : 0) + CamSeed(seed, 3 + zone), 0, kMostCamAngle);
}
void CopyCams(Map& to, const Map& from) {
    to.vtec100 = from.vtec100, to.camOff = from.camOff, to.camOn100 = from.camOn100, to.camOff100 = from.camOff100, to.camSet = from.camSet, to.camAngle = from.camAngle;
}
void SetIdealCams(Map& m, const Parts& p) {
    CopyCams(m, {});
    m.vtec100 = IdealChangeover(p, m.seed) / 100;
    if (p.camMode == kCamSwitch || p.camMode == kCamWindow) m.camOn100 = IdealCamSpan(p, m.seed).on / 100;
    if (p.camMode == kCamWindow) m.camOff100 = IdealCamSpan(p, m.seed).off / 100;
    if (p.camMode == kCamAngle) {
        m.camSet = true;
        for (int z = 0; z < kZones; z++) m.camAngle[size_t(z)] = IdealCamAngle(p, m.seed, z);
    }
}

double CamGain(const Parts& p, const Map& m, double rpm) {
    if (m.camOff) return 1;
    if (p.camMode == kCamAngle && m.camSet) {
        std::array<double, kZones> made, set, best;
        for (int z = 0; z < kZones; z++) made[size_t(z)] = FactoryCamAngle(p, z), set[size_t(z)] = CamAngle(p, m, z), best[size_t(z)] = IdealCamAngle(p, m.seed, z);
        const double ideal = AlongZones(p, rpm, best), off = AlongZones(p, rpm, set) - ideal, was = AlongZones(p, rpm, made) - ideal;
        return std::clamp(1 + 2e-4 * (was * was - off * off), .86, 1.06);
    }
    if ((p.camMode != kCamSwitch && p.camMode != kCamWindow) || !(m.camOn100 || m.camOff100)) return 1;
    const CamSpan made = FactoryCamSpan(p), set = CamSpanOf(p, m), best = IdealCamSpan(p, m.seed);
    const bool both = p.camMode == kCamWindow; // the other one's way back is sim/vtec.h
    const auto turned = [&](const CamSpan& s, double at) { return at >= s.on && (!both || at < s.off) ? 1. : 0.; };
    double sum = 0;
    constexpr int kSide = 8; // the points of the torque curve lie several hundred rpm apart: what they lie between counts
    for (int i = -kSide; i <= kSide; i++) {
        const double at = rpm + i * 35, inside = both ? std::min(at - best.on, best.off - at) : at - best.on;
        sum += (turned(set, at) - turned(made, at)) * std::clamp(inside * 5e-5, -.06, .05);
    }
    return 1 + sum / (2 * kSide + 1);
}

int Changeover(const Parts& p, const Map& m) { return !p.vtecFactory ? 0 : m.camOff && p.camMode == kCamLift ? kNoChangeover : m.vtec100 ? m.vtec100 * 100 : p.vtecFactory; }
int IdealChangeover(const Parts& p, uint32_t seed) { // no two engines are quite alike: up to 150 rpm either way
    return !p.vtecFactory ? 0 : p.vtecIdeal + (seed ? int(uint64_t(seed) * 2654435761u % 0x100000000u >> 16) % 7 * 50 - 150 : 0);
}

bool AntilagFits(const Parts& p) { return p.computer && !p.carburettor && !p.diesel && p.Turbo() && p.turboStage >= p.antilagStage; }
bool SmokeFits(const Parts& p) { return p.computer && p.diesel && !p.carburettor; }
Map WithoutSmoke(Map m) { return m.smoke = 0, m; }
Map WithPops(Map m, int pops, int overrun) {
    if (pops < 0) return m;
    if (overrun || PopsOf(m.overrun) != pops) m.overrun = overrun;
    return m.pops = pops, m;
}
uint8_t EcuFlags(const Map& m) {
    return uint8_t((m.hardCut ? sim::kEcuHardCut : 0) | m.pops << sim::kEcuPopsShift | m.antilag << sim::kEcuAntilagShift | m.smoke << sim::kEcuSmokeShift);
}
double RaceHeat(const Map& m) { return 1 + .4 * m.antilag; }
int BoostLimit10(const Parts& p) { return p.Turbo() ? p.boostCap10 : 0; }

void Clamp(Map& m, const Parts& p) {
    for (size_t i = 0; i < size_t(kZones); i++) {
        m.boost10[i] = std::clamp(m.boost10[i], 0, BoostLimit10(p));
        m.ignition[i] = std::clamp(m.ignition[i], 0, 40);
        m.fuel[i] = std::clamp(m.fuel[i], p.carburettor ? -40 : -20, 80);
    }
    if (m.jets) {
        m.mainJet = std::clamp(m.mainJet, kJetRange.main[0], kJetRange.main[1]);
        m.airJet = StockFuelling(p) ? 0 : std::clamp(m.airJet, kJetRange.air[0], kJetRange.air[1]);
        m.distributor = std::clamp(m.distributor, kJetRange.distributor[0], kJetRange.distributor[1]);
    }
    m.revLimit100 = std::clamp(m.revLimit100, -kRevRoom100, p.revRoom100);
    const bool ecu = p.computer && !p.carburettor;
    m.hardCut = ecu ? std::clamp(m.hardCut, 0, 1) : 0;
    m.pops = ecu && !p.pump ? std::clamp(m.pops, 0, 2) : 0;
    if (!m.pops) m.overrun = 0;
    if (m.overrun) m.overrun = std::clamp((m.overrun + kOverrunStep / 2) / kOverrunStep, 1, kMostOverrun / kOverrunStep) * kOverrunStep, m.pops = PopsOf(m.overrun);
    if (p.diesel && m.overrun) m.overrun = kPostInjection[size_t(PostLevel(m.overrun))];
    m.antilag = AntilagFits(p) ? std::clamp(m.antilag, 0, 2) : 0;
    m.smoke = SmokeFits(p) ? std::clamp(m.smoke, 0, 2) : 0;
    const bool starts = ecu && TablesFit(p);
    m.launch = m.launch && starts && m.launch100 > 0, m.flatShift = m.flatShift && starts;
    if (m.launch100) m.launch100 = std::clamp(m.launch100, kLeastLaunch100, kMostLaunch100);
    for (int& cut : m.gearCut) cut = starts && p.Turbo() ? std::clamp((cut + kGearStep / 2) / kGearStep * kGearStep, 0, kMostGearCut) : 0;
    m.vtec100 = ecu && p.vtecFactory && m.vtec100 ? std::clamp(m.vtec100, kLeastVtec100, kMostVtec100) : 0;
    m.camOff = m.camOff && ecu && p.camMode;
    if (!ecu || (p.camMode != kCamSwitch && p.camMode != kCamWindow)) m.camOn100 = 0;
    if (!ecu || p.camMode != kCamWindow) m.camOff100 = 0;
    if (!ecu || p.camMode != kCamAngle) m.camSet = false;
    if (m.camOff100) m.camOff100 = std::clamp(m.camOff100, kLeastCam100 + kCamRoom100, kMostVtec100);
    if (m.camOn100) m.camOn100 = std::clamp(m.camOn100, kLeastCam100, CamSpanOf(p, m).off / 100 - kCamRoom100);
    if (m.camOff100) m.camOff100 = std::max(m.camOff100, CamSpanOf(p, m).on / 100 + kCamRoom100);
    for (int& a : m.camAngle) a = m.camSet ? std::clamp(a, 0, kMostCamAngle) : 0;
}

void SetJets(Map& m, const Parts& p) {
    m.jets = true;
    Clamp(m, p);
    const Engine e = EngineOf(m.seed);
    for (size_t i = 0; i < size_t(kZones); i++) {
        const double boost = BoostAt(p, i, m.boost10[i]);
        m.ignition[i] = DistributorTiming(p, i, boost, m.distributor), m.fuel[i] = JetFuel(e, p, i, boost, m.mainJet, m.airJet);
    }
    Clamp(m, p);
}

void FitJets(Map& m, const Parts& p) {
    const Engine e = EngineOf(m.seed);
    const auto fuel = m.fuel, ignition = m.ignition;
    double least = 1e18, turn = 0;
    for (size_t i = 0; i < size_t(kZones); i++) turn += ignition[i] - DistributorTiming(p, i, BoostAt(p, i, m.boost10[i]), 0);
    for (int main = kJetRange.main[0]; main <= kJetRange.main[1]; main++)
        for (int air = kJetRange.air[0]; air <= kJetRange.air[1]; air++) {
            if (air && StockFuelling(p)) continue;
            double sum = 0;
            for (size_t i = 0; i < size_t(kZones); i++) sum += std::pow(JetFuel(e, p, i, BoostAt(p, i, m.boost10[i]), main, air) - fuel[i], 2);
            if (sum < least) least = sum, m.mainJet = main, m.airJet = air;
        }
    m.distributor = int(std::floor(turn / kZones)); // rather late than knocking
    SetJets(m, p);
}

Map FactoryMap(const Parts& p, uint32_t seed) { // the wastegate's spring holds the boost, the rest is as delivered
    Map m;
    m.seed = seed;
    for (size_t i = 0; i < size_t(kZones); i++) {
        m.boost10[i] = int(std::lround((BoostLimit10(p) - p.springRoom10) * (p.turboStage ? kFactoryBoost[size_t(p.turboStage)] : 1)));
        if (p.factoryTurbo && p.turboStage && !p.original) m.boost10[i] = std::max(m.boost10[i], FactoryBoost10(p)); // the car's own boost control stays
        // The knock sensor pulls the timing back, the lambda control makes up half of the extra air (at most 20 %).
        const double boost = std::min(m.boost10[i] / 10.0, p.boostCap10 / 10.0 * Reach(p)[i]);
        const double air = AirOf({}, p, double(i), p.Turbo() ? boost : 0) * (1 + CoolingOf(p).density * boost);
        m.fuel[i] = int(std::lround(std::clamp((air - 1) * (p.Turbo() ? 60 : 25), -12.0, 20.0)));
        m.ignition[i] = p.diesel ? int(std::lround(kFactoryIgnition[i] - 4 * boost - 2)) : int(std::lround(kFactoryIgnition[i] - (p.Turbo() ? (7.5 - CoolingOf(p).knock) * boost + (p.turboStage ? 1 : 4) : p.cams ? 1.5 : 0)));
    }
    if (p.carburettor && !p.diesel) SetJets(m, p); // the jets and the timing it was sold with
    return m;
}

namespace {
double BaseFuel(const Parts& p, size_t i, double boost) { return AirOf(Engine{}, p, double(i), boost) * (1 + CoolingOf(p).density * boost) * kStoich / (p.Turbo() ? 11.7 : p.cams ? 12.0 : 12.4); }
double BaseBoost(const Parts& p, size_t i) {
    const double least = p.factoryTurbo && p.turboStage && !p.original ? std::min(1.0, (FactoryBoost10(p) + 1.0) / p.boostCap10) : 0;
    const double asked = p.Turbo() ? (p.boostCap10 - p.springRoom10) / 10.0 * std::min(Reach(p)[i], p.turboStage ? std::max(least, kBaseBoost[size_t(p.turboStage)]) : 1) : 0;
    double boost = p.WeakSpark() ? std::min(asked, kSparkBoost10 / 10.0) : asked;
    if (p.ShortOfFuel()) // no more boost than the stock injectors can feed
        while (boost > 0 && (1 + boost) * (2500 + 1000 * double(i)) * (BaseFuel(p, i, boost) + .01) > FuelFlow(p)) boost = std::max(0.0, std::ceil(boost * 10 - 1.001) / 10);
    return boost;
}
int SpringBoost10(const Parts& p, size_t zone) { return p.Turbo() ? int(std::lround(BaseBoost(p, zone) * 10)) : 0; }
} // namespace

Map BaseMap(const Parts& p, uint32_t seed) {
    Map m;
    m.seed = seed;
    for (size_t i = 0; i < size_t(kZones); i++) {
        const double boost = BaseBoost(p, i);
        m.boost10[i] = int(std::lround(boost * 10));
        m.ignition[i] = p.diesel ? int(std::lround(kFactoryIgnition[i] - 4 * boost - 2)) : int(std::lround(kFactoryIgnition[i] - (p.Turbo() || p.cams ? 2 : 0) - (7.5 - CoolingOf(p).knock) * boost));
        m.fuel[i] = int(std::lround((BaseFuel(p, i, boost) - 1) * 100));
    }
    if (p.carburettor && !p.diesel) { // rich jets and a late distributor, richer still at the top
        const bool sharp = p.cams || p.Turbo();
        m.mainJet = sharp ? 2 : 1, m.airJet = 0, m.distributor = sharp ? -2 : 0;
        SetJets(m, p);
    }
    Clamp(m, p);
    return m;
}

const Map& BestMap(const Parts& p, uint32_t seed) { return BestOf(p, seed).map; }

Map BestCleanMap(const Parts& p, uint32_t seed) {
    if (!p.carburettor || p.diesel) return BestMap(p, seed);
    const Best best = BestJets(p, seed, true);
    return best.torque[0] > 0 ? best.map : BestMap(p, seed);
}

Map Between(const Parts& p, const Map& from, const Map& to, const std::array<double, kZones>& amount) {
    Map m = from;
    auto mix = [](int a, int b, double u) { return int(std::lround(a + (b - a) * u)); };
    for (size_t i = 0; i < size_t(kZones); i++) {
        m.boost10[i] = mix(from.boost10[i], to.boost10[i], amount[i]);
        m.ignition[i] = mix(from.ignition[i], to.ignition[i], amount[i]);
        m.fuel[i] = mix(from.fuel[i], to.fuel[i], amount[i]);
    }
    if (from.jets && to.jets) {
        m.mainJet = mix(from.mainJet, to.mainJet, amount[0]), m.airJet = mix(from.airJet, to.airJet, amount[kZones - 1]);
        m.distributor = mix(from.distributor, to.distributor, amount[kZones / 2]);
        SetJets(m, p);
    }
    Clamp(m, p);
    return m;
}

static void Backyard(const Parts& p, Reading& r) { // nobody corrected the map for it
    if (!p.backyard) return;
    const auto mix = backyard::MixtureOf(p);
    const double share = p.Turbo() && p.boostCap10 ? std::clamp(r.boost * 10 / p.boostCap10, 0.0, 1.0) : 1; // the turbo's tricks need the turbo to blow
    r.afr *= mix.afr, r.exhaustTemp += mix.heat, r.boost += mix.boost * share;
    if (!p.diesel) r.knock += mix.knock * share;
}

Reading Read(const Parts& p, const Map& m, double rpm, double heat) {
    const double raw = (rpm * 100 / p.revScale100 - 2500) / 1000, x = std::clamp(raw, 0.0, double(kZones - 1));
    const Asked asked = AskedAt(p, m, raw);
    const Cell c = CellOf(EngineOf(m.seed), p, x, asked.boost, asked.ignition, asked.fuel, heat);
    Parts usual = p.StockFuel(); // the tables give the power with a front mount intercooler
    if (!p.original && p.Turbo()) usual.intercooler = p.turboStage ? 1 : kStockCooler;
    usual.springOnly = false, usual.boostCap10 -= usual.springRoom10, usual.springRoom10 = 0; // what a boost controller adds comes on top
    Reading r{c.torque / At(BestOf(usual, m.seed).torque, x) / StockShare(x, p), c.afr * (p.diesel ? kDieselAfr : 1), c.knock, c.exhaustTemp, c.boost, c.duty, c.misfire};
    if (p.diesel && m.smoke) { // a longer injection: the last of the fuel burns late, half of it as soot, and heats the exhaust instead of pushing
        const size_t level = size_t(std::clamp(m.smoke, 0, 2));
        const double more = 1 + kSmokeFuel[level], rich = std::max(0.0, 12.6 - c.afr / more) - std::max(0.0, 12.6 - c.afr);
        r.multiplier *= kSmokePower[level], r.afr /= more, r.exhaustTemp += 55 * rich + 30 * double(level);
        r.injectorDuty = std::min(std::max(1.0, c.duty), c.duty * more);
    }
    Backyard(p, r);
    return r;
}

double RaceKnock(const Parts& p, const Map& m, int zone) {
    const Engine e = EngineOf(m.seed);
    double worst = 0;
    for (int step = zone ? -5 : 0; step <= (zone < kZones - 1 ? 5 : 0); step++) {
        const double x = zone + step / 10.0;
        const Asked asked = AskedAt(p, m, x);
        worst = std::max(worst, CellOf(e, p, x, asked.boost, asked.ignition, asked.fuel, RaceHeat(m)).knock);
    }
    return worst;
}

bool TakeOutKnock(Map& m, const Parts& p, bool cool) {
    constexpr double kLeft = .3; // below what the gauge shows
    if (p.diesel) return false;
    const auto excess = [&](const Map& t) {
        double sum = 0;
        for (int i = 0; i < kZones; i++) {
            sum += std::max(0.0, RaceKnock(p, t, i) - kLeft);
            if (!cool) continue;
            const Reading r = Read(p, t, p.ZoneRpm(i), RaceHeat(t));
            sum += std::max(0.0, r.exhaustTemp - kWarmExhaust + 3) / 20 + std::max(0.0, r.afr - kLeanAfr + .05) * 2;
        }
        return sum;
    };
    const auto power = [&](const Map& t) {
        double sum = 0;
        for (int step = 0; step <= 2 * (kZones - 1); step++) {
            const double rpm = (2500 + 500 * step) * p.revScale100 / 100.0;
            sum += Read(p, t, rpm, RaceHeat(t)).multiplier * rpm;
        }
        return sum;
    };
    // Less ignition, more fuel or less boost in one zone at a time (one step of a jet or the distributor): whatever costs the least power for the knock it takes
    // away. (A later spark heats the exhaust, so a hot engine is better off with fuel.)
    bool changed = false;
    for (double knock = excess(m); knock > 0;) {
        const double now = power(m);
        Map best = m;
        double least = 1e18, left = knock;
        for (int what = 0; what < (m.jets ? 3 : 3 * kZones); what++) {
            Map t = m;
            const size_t z = size_t(what / 3);
            if (m.jets) (what == 0 ? t.distributor : what == 1 ? t.mainJet : t.airJet) += what == 1 ? 1 : -1, SetJets(t, p);
            else if (what % 3 == 0) t.ignition[z]--;
            else if (what % 3 == 1) t.fuel[z]++;
            else t.boost10[z]--;
            Clamp(t, p);
            const double rest = excess(t);
            if (knock - rest < .01) continue;
            const double cost = now - power(t), rate = cost > 0 ? cost / (knock - rest) : cost * (knock - rest); // a gain: the bigger the better
            if (rate < least) least = rate, best = t, left = rest;
        }
        if (best == m) break;
        m = best, knock = left, changed = true;
    }
    return changed;
}

namespace {
double Over(const Parts& p, double afr, double knock, double egt, double duty, double misfire, double knockLimit, double margin) {
    const double shown = afr * (p.diesel ? kDieselAfr : 1), rich = p.diesel ? kRichDiesel : kRichAfr, lean = p.diesel ? kLeanDiesel : kLeanAfr;
    return std::max(0.0, rich + margin * .05 - shown) + std::max(0.0, shown - lean + margin * .05) + std::max(0.0, knock - knockLimit) +
           std::max(0.0, egt - kWarmExhaust + margin * 3) / 50 + std::max(0.0, duty - kBusyInjectors + margin * .005) * 10 + (misfire > 1e-6 ? .1 + misfire : 0);
}
Map SafeJets(const Parts& p, uint32_t seed, int antilag) {
    const Engine e = EngineOf(seed);
    const double heat = RaceHeat({.antilag = antilag});
    Map best;
    double most = -1e18;
    const int air = StockFuelling(p) ? 0 : kJetRange.air[1];
    for (int main = kJetRange.main[0]; main <= kJetRange.main[1]; main++)
        for (int corrector = -air; corrector <= air; corrector++)
            for (int turn = kJetRange.distributor[0]; turn <= kJetRange.distributor[1]; turn++) {
                Map m;
                double score = 0;
                for (size_t i = 0; i < size_t(kZones); i++) {
                    double top = -1e18;
                    for (int b = LeastBoost10(p, i); b <= MostBoost10(p, i); b++) {
                        const double boost = BoostAt(p, i, b);
                        const Cell c = CellOf(e, p, double(i), b / 10.0, DistributorTiming(p, i, boost, turn), JetFuel(e, p, i, boost, main, corrector), heat);
                        const double s = c.torque * (2500 + 1000 * double(i)) - 1e6 * Over(p, c.afr, c.knock, c.exhaustTemp, c.duty, c.misfire, kKnockShown, 0); // no margins: the steps are coarse
                        if (s > top) top = s, m.boost10[i] = b;
                    }
                    score += top;
                }
                if (score <= most) continue;
                m.seed = seed, m.antilag = antilag, m.mainJet = main, m.airJet = corrector, m.distributor = turn;
                SetJets(m, p);
                for (int i = 0; i < kZones; i++) score -= 1e6 * std::max(0.0, RaceKnock(p, m, i) - kKnockShown); // between the zones too
                if (score > most) most = score, best = m;
            }
    return best;
}
} // namespace

double Warnings(const Parts& p, const Map& map) {
    const Map m = WithoutSmoke(map);
    double sum = 0;
    for (int i = 0; i < kZones; i++) {
        const auto r = Read(p, m, p.ZoneRpm(i), RaceHeat(m));
        sum += Over(p, r.afr / (p.diesel ? kDieselAfr : 1), RaceKnock(p, m, i), r.exhaustTemp, r.injectorDuty, r.misfire, kKnockShown, 0);
    }
    return sum;
}

Map SafeMap(const Parts& p, uint32_t seed, int antilag, const std::array<double, kZones>& ease, const Map* most) {
    if (p.carburettor && !p.diesel) return SafeJets(p, seed, antilag);
    const Engine e = EngineOf(seed);
    Map m;
    m.seed = seed, m.antilag = antilag;
    std::array<double, kZones> room{}; // more distance from knock where it comes between two zones
    std::array<int, kZones> cap;
    cap.fill(BoostLimit10(p));
    const auto zone = [&](size_t i) {
        const int maxBoost = p.springOnly ? SpringBoost10(p, i) : std::min(cap[i], most ? int(std::lround(most->boost10[i] * (1 - ease[i]))) : BoostLimit10(p)), minBoost = p.springOnly ? maxBoost : most ? std::max(0, maxBoost - 2) : 0;
        const int maxTiming = most ? std::max(0, most->ignition[i] - int(std::lround(ease[i] * 10))) : 40, minTiming = most ? std::max(0, maxTiming - 8) : 0;
        double top = -1e18;
        for (int b = minBoost; b <= maxBoost; b++)
            for (int t = minTiming; t <= maxTiming; t++)
                for (int f = -20; f <= 80; f++) {
                    const Cell c = CellOf(e, p, double(i), b / 10.0, t, f, RaceHeat(m));
                    const double s = c.torque - 1e3 * Over(p, c.afr, c.knock + room[i], c.exhaustTemp, c.duty, c.misfire, .3, 1);
                    if (s > top) top = s, m.boost10[i] = b, m.ignition[i] = t, m.fuel[i] = f;
                }
    };
    for (size_t i = 0; i < size_t(kZones); i++) zone(i);
    for (int again = 0; again < 30; again++) {
        std::array<bool, kZones> knocks{};
        for (int i = 0; i < kZones; i++) knocks[size_t(i)] = RaceKnock(p, m, i) > .4;
        if (std::none_of(knocks.begin(), knocks.end(), [](bool k) { return k; })) break;
        for (size_t i = 0; i < size_t(kZones); i++)
            if (knocks[i]) (again < 4 ? room[i] += .4 : cap[i] = std::max(0, m.boost10[i] - 1)), zone(i); // a steep step between two zones: less boost
    }
    Clamp(m, p);
    return m;
}

// ---------------------------------------------------------------- store

namespace {
std::array<int, 3 * kZones> RowsOf(const Map& m);
void PutRows(Map& m, const std::array<int, 3 * kZones>& rows);
ModeSet SetFrom(const Map& m, int percent);
} // namespace

static bool ReadCells(std::istream& in, Tables& t) {
    bool whole = true;
    for (auto& cells : t.cells) {
        int n = -1;
        whole = whole && bool(in >> n) && n >= 0 && n <= 20 * kColumns && n % kColumns == 0;
        if (!whole) return false;
        cells.resize(size_t(n));
        for (int& v : cells) whole = whole && bool(in >> v);
    }
    return whole;
}

void SetStore(const std::filesystem::path& path) {
    const std::lock_guard lock(storeMutex);
    storePath = path;
    worked.clear();
    maps.clear();
    std::ifstream in(path);
    for (std::string line; std::getline(in, line);) {
        std::istringstream s(line);
        int id = 0;
        Map m;
        if (!(s >> id) || id < 1 || id > 0xFFFE) continue;
        for (auto* row : {&m.boost10, &m.ignition, &m.fuel})
            for (int& v : *row) s >> v;
        s >> m.revLimit100 >> m.seed >> m.tunerPercent >> m.tunerParts;
        if (!s) continue; // a line cut short by a crash is skipped
        if (!(s >> m.parts)) m.parts = 0; // maps of the first versions end before it
        if (!(s >> m.hardCut >> m.pops >> m.antilag)) m.hardCut = m.pops = m.antilag = 0; // later versions
        // Then the three jet settings of a carburettor car, or "smoke" and its level. Versions before the smoke map read no jets there and go on.
        // Last of all "modes", the map chosen and whether they are unlocked. Cars the tuner has been at before there were three have them for nothing.
        if (const size_t at = line.find(" modes "); at != std::string::npos) {
            std::istringstream tail(line.substr(at + 7));
            int unlocked = 0;
            if (tail >> m.mode >> unlocked && m.mode >= 0 && m.mode < kModes) m.modes = unlocked != 0;
            else m.mode = 0;
        } else m.modes = m.tunerPercent > 0;
        const auto extras = s.tellg();
        if (std::string word; extras != std::istringstream::pos_type(-1) && s >> word && word == "smoke") {
            if (!(s >> m.smoke)) m.smoke = 0;
        } else if (extras != std::istringstream::pos_type(-1) && word != "modes") {
            s.clear(), s.seekg(extras);
            m.jets = bool(s >> m.mainJet >> m.airJet >> m.distributor);
            if (!m.jets) m.mainJet = m.airJet = m.distributor = 0;
        }
        if (const auto cam = line.find(" cam "); cam != std::string::npos) m.vtec100 = std::atoi(line.c_str() + cam + 5); // from v153 on; older versions do not read it
        if (const auto over = line.find(" over "); over != std::string::npos) m.overrun = std::atoi(line.c_str() + over + 6);
        if (const auto start = line.find(" launch "); start != std::string::npos) { // from v198 on, like the next two
            std::istringstream tail(line.substr(start + 8));
            if (!(tail >> m.launch >> m.launch100)) m.launch = false, m.launch100 = 0;
        }
        m.flatShift = line.find(" flat ") != std::string::npos;
        if (const auto gears = line.find(" gears "); gears != std::string::npos) {
            std::istringstream tail(line.substr(gears + 7));
            for (int& cut : m.gearCut) if (!(tail >> cut)) cut = 0;
        }
        if (const auto cams = line.find(" cams "); cams != std::string::npos) { // switched off, on, off, and the angles where they are set
            std::istringstream tail(line.substr(cams + 6));
            Map c;
            if (tail >> c.camOff >> c.camOn100 >> c.camOff100 >> c.camSet) {
                if (c.camSet) for (int& a : c.camAngle) if (!(tail >> a)) c.camSet = false;
                if (!c.camSet) c.camAngle = {};
                c.vtec100 = m.vtec100, CopyCams(m, c);
            }
        }
        if (const auto other = line.find(" other "); other != std::string::npos) m.other = std::atoi(line.c_str() + other + 7);
        if (const auto at = line.find(" tables "); at != std::string::npos) { // the size of each and its cells; a broken line keeps the five zones
            std::istringstream tail(line.substr(at + 8));
            auto t = std::make_shared<Tables>();
            const bool whole = ReadCells(tail, *t);
            std::string end;
            if (whole && tail >> end && end == "end") m.tables = t;
        }
        if (const auto at = line.find(" sets "); at != std::string::npos) {
            std::istringstream tail(line.substr(at + 6));
            auto sets = std::make_shared<ModeSets>();
            bool whole = true;
            for (int k = 0; k < kAggressive; k++) {
                ModeSet& set = sets->at[size_t(k)];
                int with = 0;
                whole = whole && bool(tail >> set.percent >> set.hold >> set.smoke);
                for (int& v : set.rows) whole = whole && bool(tail >> v);
                whole = whole && bool(tail >> with);
                if (!whole || !with) continue;
                auto t = std::make_shared<Tables>();
                whole = ReadCells(tail, *t), set.tables = t;
            }
            std::string end;
            if (whole && tail >> end && end == "done") {
                if (const auto hot = line.find(" hot "); hot != std::string::npos) { // from v204 on: without it CurrentMap works Aggressive out
                    std::istringstream rows(line.substr(hot + 5));
                    ModeSet set;
                    bool all = bool(rows >> set.percent);
                    for (int& v : set.rows) all = all && bool(rows >> v);
                    if (all) sets->at[kAggressive] = set;
                }
                m.sets = std::move(sets), m.hold = m.sets->at[size_t(m.mode)].hold;
            }
        }
        if (!m.sets && m.mode == kAggressive) m.mode = kNormal; // there is none without the others
        if (m.sets) m.modes = true; // up to v209 the D-pad had to be bought
        maps[uint16_t(id)] = m;
    }
}

std::optional<Map> Find(uint16_t id) {
    const std::lock_guard lock(storeMutex);
    const auto found = maps.find(id);
    return found == maps.end() ? std::nullopt : std::optional(found->second);
}

// A stock engine of an original car keeps its factory map, that is the original's power, until it is tuned; so does ours without an ECU
// or with one that came mapped for its engine.
Map Fresh(const Parts& p, uint32_t seed) { return p.BoughtEcu() && !((p.original || p.carburettor || p.openEcu) && p.Stock()) ? BaseMap(p, seed) : FactoryMap(p, seed); }

// From the file of a version before v204.
static bool NoAggressive(const Map& m) { return m.sets && m.sets->at[kAggressive].percent != 100; }

Map CurrentMap(uint16_t id, const Parts& p, uint32_t seed, bool* saved) {
    const auto found = Find(id);
    Map start = Fresh(p, found ? found->seed : seed);
    if (saved) *saved = false;
    if (!found) return start;
    if (p.pump) { // screws stay where they were turned, whatever is bolted on. Up to v230 these engines had the maps of an ECU: Normal is what is left
        Map one = SetMode(*found, kNormal);
        one.modes = false, one.mode = kWhole, one.other = 0, one.sets.reset(), one.tables = nullptr;
        if (p.Turbo() && !PeakBoost10(one)) one.boost10.fill((BoostLimit10(p) + 1) / 2);
        if (saved) *saved = true;
        return one;
    }
    // Maps of the first versions don't know their parts: they stay, unless a turbo would run without boost.
    const bool changed = found->parts ? !SameParts(found->parts, p)
                                      : p.turboStage && *std::max_element(found->boost10.begin(), found->boost10.end()) == 0;
    // From v197 on the ECU keeps what was flashed into it, whatever is bolted on. Up to then new parts meant a new base map: those cars stay as
    // they drive until the next flash. Jets come with the carburettors.
    if (changed && !(ModesFit(p) && found->sets)) {
        if (found->modes && !p.carburettor) start.modes = true, start.mode = found->mode; // the parts are new, the ECU's switch is not
        return start;
    }
    if (saved) *saved = true;
    const auto stale = [&](const std::shared_ptr<const Tables>& t) { return t && !(t->ready && t->made == p.Key()); };
    if (ModesFit(p) && (changed || stale(found->tables) || (found->sets && stale(found->sets->at[kAdvanced].tables)) || NoAggressive(*found))) { // worked out once
        const auto key = std::pair(id, p.Key());
        {
            const std::lock_guard lock(storeMutex);
            if (const auto done = worked.find(key); done != worked.end()) return done->second;
        }
        const Map one = AsFlashed(*found, p);
        const std::lock_guard lock(storeMutex);
        return worked[key] = one;
    }
    if (!p.carburettor) return *found;
    Map one = *found; // jets have one map, whatever was unlocked and chosen before: safe, with all of its power
    one.modes = false, one.mode = kWhole, one.sets.reset();
    return one;
}

uint16_t Save(const Map& m) {
    const std::lock_guard lock(storeMutex);
    const int id = maps.empty() ? 1 : maps.rbegin()->first + 1;
    if (id > 0xFFFE) return 0;
    if (!storePath.empty()) {
        std::error_code ignored;
        std::filesystem::create_directories(storePath.parent_path(), ignored);
        std::ofstream out(storePath, std::ios::app);
        out << '\n' << id;
        for (const auto* row : {&m.boost10, &m.ignition, &m.fuel})
            for (int v : *row) out << ' ' << v;
        out << ' ' << m.revLimit100 << ' ' << m.seed << ' ' << m.tunerPercent << ' ' << m.tunerParts << ' ' << m.parts << ' ' << m.hardCut << ' ' << m.pops << ' ' << m.antilag;
        if (m.jets) out << ' ' << m.mainJet << ' ' << m.airJet << ' ' << m.distributor;
        else if (m.smoke) out << " smoke " << m.smoke;
        if (m.vtec100) out << " cam " << m.vtec100;
        if (m.overrun) out << " over " << m.overrun;
        if (m.launch100) out << " launch " << m.launch << ' ' << m.launch100;
        if (m.flatShift) out << " flat 1";
        if (m.gearCut != std::array<int, 6>{}) {
            out << " gears";
            for (int cut : m.gearCut) out << ' ' << cut;
        }
        if (m.camOff || m.camOn100 || m.camOff100 || m.camSet) {
            out << " cams " << m.camOff << ' ' << m.camOn100 << ' ' << m.camOff100 << ' ' << m.camSet;
            if (m.camSet) for (int a : m.camAngle) out << ' ' << a;
        }
        if (m.modes || m.mode || m.tunerPercent) out << " modes " << m.mode << ' ' << int(m.modes);
        if (m.other) out << " other " << m.other;
        if (m.tables) {
            out << " tables";
            for (const auto& cells : m.tables->cells) {
                out << ' ' << cells.size();
                for (int v : cells) out << ' ' << v;
            }
            out << " end";
        }
        if (m.sets) { // of each map: how good it is, what is held back, the smoke map, its zones and its tables
            out << " sets";
            for (int k = 0; k < kAggressive; k++) {
                const ModeSet& set = m.sets->at[size_t(k)];
                out << ' ' << set.percent << ' ' << set.hold << ' ' << set.smoke;
                for (int v : set.rows) out << ' ' << v;
                out << ' ' << int(bool(set.tables));
                if (set.tables) for (const auto& cells : set.tables->cells) {
                    out << ' ' << cells.size();
                    for (int v : cells) out << ' ' << v;
                }
            }
            out << " done hot " << m.sets->at[kAggressive].percent; // a word of its own: the versions before it read three
            for (int v : m.sets->at[kAggressive].rows) out << ' ' << v;
        }
        out << '\n';
        if (!out.flush()) throw std::runtime_error("cannot write " + storePath.string());
    }
    maps[uint16_t(id)] = m;
    std::erase_if(worked, [&](const auto& w) { return w.first.first == id; });
    return uint16_t(id);
}

// ---------------------------------------------------------------- the tables

namespace {
constexpr double kStrokeFuel = 28.9; // mg of diesel in half a litre of air without boost, at the model's 12.6 (17.6)
constexpr std::array<int, 7> kPedals{100, 85, 70, 55, 40, 25, 10};
// Below the first zone the model stands still; an engine wants less timing there, and its turbo is not awake.
double SparkShape(const Parts& p, double zone) { return zone < 0 ? (p.diesel ? 3 : 6) * zone : 0; }
double Awake(double zone) { return std::clamp((1200 + 1000 * zone) / 1200, 0.0, 1.0); }
double InZones(double zone) { return std::clamp(zone, 0.0, double(kZones - 1)); }
double RealBoost(const Parts& p, double zone, double asked) { return p.Turbo() ? std::min(asked, p.boostCap10 / 10.0 * At(Reach(p), InZones(zone))) : 0; }
double AirMass(const Parts& p, const Engine& e, double zone, double boost) { return AirOf(e, p, InZones(zone), boost) * (1 + CoolingOf(p).density * boost); }
// % against the factory map, for a mixture or a diesel's fuel at this load
double FuelOf(const Parts& p, const Map& m, const Tables& t, const Engine& e, double zone, double boost, double load, bool held, double most = 1e9) {
    const double set = TableAt(p, t, kMixtureTable, zone, load) / 10;
    if (!p.diesel) return (kStoich * AirMass(p, e, zone, boost) / std::max(5.0, set) - 1) * 100;
    double mg = std::min(set, TableAt(p, t, kTorqueTable, zone, 0) / 10);
    if (!held) mg = std::min(mg, TableAt(p, t, kFuelTable, zone, 100) / 10);
    mg = std::min(mg, most);
    (void)m;
    return (mg / (kStrokeFuel * load / 100) - 1) * 100;
}
} // namespace

int ZoneSpeed(const Parts& p, double zone) { return int(std::lround((2500 + 1000 * zone) * p.revScale100 / 100 / 50)) * 50; }
bool TablesFit(const Parts& p) { return FuelTrims(p) && !p.pump; }

std::vector<int> TableRows(const Parts& p, Table t) {
    if ((t == kBoostTable && !p.Turbo()) || ((t == kFuelTable || t == kTorqueTable) && !p.diesel)) return {};
    if (t == kTorqueTable) return {100};
    if (t == kBoostTable || t == kFuelTable) return {kPedals.begin(), kPedals.end()};
    std::vector<int> rows;
    const int step = std::max(10, (BoostLimit10(p) * 10 + 39) / 40 * 5);
    if (p.Turbo()) for (int i = 8; i > 0; i--) rows.push_back(100 + i * step);
    else for (int v : {100, 95, 90, 85, 80, 75, 70}) rows.push_back(v);
    for (int v : {100, 80, 60, 40}) if (rows.empty() || v < rows.back()) rows.push_back(v);
    return rows;
}

int TableLimit(const Parts& p, Table t, bool most) {
    switch (t) {
    case kSparkTable: return most ? 50 : 0;
    case kMixtureTable: return p.diesel ? most ? 1500 : 20 : most ? 160 : 90;
    case kBoostTable: return most ? BoostLimit10(p) * 10 : 0;
    default: return most ? 1500 : 0;
    }
}

double TableAt(const Parts& p, const Tables& t, Table table, double zone, double row) {
    const auto& cells = t.cells[size_t(table)];
    if (cells.size() < size_t(kColumns)) return 0;
    const double at = std::clamp((zone + 1.5) * 2, 0.0, double(kColumns - 1));
    const size_t c = std::min(size_t(at), size_t(kColumns - 2));
    const double u = at - double(c);
    const auto along = [&](size_t r) { return cells[r * kColumns + c] * (1 - u) + cells[r * kColumns + c + 1] * u; };
    if (cells.size() == size_t(kColumns)) return along(0);
    const std::vector<int> rows = TableRows(p, table);
    size_t r = 0;
    while (r + 2 < rows.size() && row < rows[r + 1]) r++;
    const double w = std::clamp((rows[r] - row) / (rows[r] - rows[r + 1]), 0.0, 1.0);
    return along(r) * (1 - w) + along(r + 1) * w;
}

double MostLoad(const Parts& p, double zone) { return 100 + 100 * RealBoost(p, zone, 9) * Awake(zone); }
double FullLoad(const Parts& p, const Map& m, double zone) { return 100 + 100 * RealBoost(p, zone, AskedAt(p, m, zone).boost) * Awake(zone); }

namespace {
Tables Tabled(const Parts& p, const Map& given, double round) { // `round` is .5 for the nearest cell value, less to stay on the safe side
    Map m = given;
    m.tables = nullptr;
    Tables t;
    const Engine e = EngineOf(m.seed);
    for (int k = 0; k < kTables; k++) t.cells[size_t(k)].resize(TableRows(p, Table(k)).size() * size_t(kColumns));
    const auto fill = [&](Table table, int step, auto&& value) {
        const std::vector<int> rows = TableRows(p, table);
        for (size_t r = 0; r < rows.size(); r++)
            for (int c = 0; c < kColumns; c++)
                t.cells[size_t(table)][r * kColumns + size_t(c)] = std::clamp(int(std::floor(value(ColumnZone(c), double(rows[r])) / step + (table == kSparkTable || (table == kMixtureTable && !p.diesel) ? round : .02))) * step, TableLimit(p, table, false), TableLimit(p, table, true));
    };
    fill(kBoostTable, 5, [&](double zone, double pedal) { return 100 * AskedAt(p, m, InZones(zone)).boost * std::pow(pedal / 100, 1.2); });
    fill(kSparkTable, 1, [&](double zone, double load) {
        const double full = FullLoad(p, m, zone), above = p.diesel ? .04 : .065, below = p.diesel ? .03 : .14;
        return AskedAt(p, m, InZones(zone)).ignition + SparkShape(p, zone) + (full - std::max(load, 100.0)) * above + std::max(0.0, 100 - load) * below;
    });
    const auto fuel = [&](double zone) { return 1 + AskedAt(p, m, InZones(zone)).fuel / 100; };
    if (!p.diesel)
        fill(kMixtureTable, 1, [&](double zone, double load) {
            const double afr = kStoich * AirMass(p, e, zone, RealBoost(p, zone, AskedAt(p, m, InZones(zone)).boost)) / fuel(zone);
            const double here = std::min(std::max(afr, 14.0), afr + (FullLoad(p, m, zone) - std::max(load, 100.0)) * .006), cruise = std::clamp((100 - load) / 40, 0.0, 1.0);
            return 10 * (here * (1 - cruise) + 14.7 * cruise);
        });
    else {
        const auto mg = [&](double zone) { return 10 * kStrokeFuel * FullLoad(p, m, zone) / 100 * fuel(zone); };
        fill(kMixtureTable, 5, [&](double zone, double load) { return mg(zone) * load / FullLoad(p, m, zone); });
        fill(kFuelTable, 5, [&](double zone, double pedal) { return (mg(zone) * 1.10 + 5) * pedal / 100; }); // room above: the smoke limiter is what holds the power back
        fill(kTorqueTable, 5, [&](double zone, double) { return mg(zone) * 1.05 + 5; });
    }
    return t;
}
} // namespace

Tables TablesOf(const Parts& p, const Map& given) {
    Map zones = given;
    zones.tables = nullptr;
    for (const double round : {.5, .3, .15}) { // a part of a degree more must not bring a knock that was not there
        Tables t = Tabled(p, given, round);
        Map m = zones;
        SetTables(m, p, t);
        bool knocks = false;
        for (double rpm = 1500; rpm <= 9000 && !knocks; rpm += 100) {
            const double at = rpm * p.revScale100 / 100;
            knocks = Read(p, m, at, 1).knock > std::max(Read(p, zones, at, 1).knock, kKnockShown - .05);
        }
        if (!knocks) return t;
    }
    return Tabled(p, given, .02);
}

void SetTables(Map& m, const Parts& p, Tables t) {
    const Engine e = EngineOf(m.seed);
    std::array<std::array<double, kFinePoints>, 3> full{};
    for (size_t i = 0; i < size_t(kFinePoints); i++) {
        const double zone = -1.5 + double(i) / 10, asked = TableAt(p, t, kBoostTable, zone, 100) / 100, boost = RealBoost(p, zone, asked), load = 100 + 100 * boost * Awake(zone);
        full[0][i] = asked, full[1][i] = TableAt(p, t, kSparkTable, zone, load) - SparkShape(p, zone), full[2][i] = FuelOf(p, m, t, e, zone, boost, load, false);
    }
    for (size_t z = 0; z < size_t(kZones); z++) {
        const size_t i = 15 + 10 * z;
        m.boost10[z] = int(std::lround(full[0][i] * 10)), m.ignition[z] = int(std::lround(full[1][i])), m.fuel[z] = int(std::lround(full[2][i]));
    }
    Clamp(m, p);
    m.tables = nullptr;
    for (size_t i = 0; i < size_t(kFinePoints); i++) {
        const Asked zones = AskedAt(p, m, -1.5 + double(i) / 10);
        t.detail[0][i] = float(full[0][i] - zones.boost), t.detail[1][i] = float(full[1][i] - zones.ignition), t.detail[2][i] = float(full[2][i] - zones.fuel);
    }
    t.ready = true, t.made = p.Key();
    m.tables = std::make_shared<const Tables>(std::move(t));
}

Reading ReadHeld(const Parts& p, const Map& m, double zone, double load, double heat, const Map* running, double most) {
    if (!m.tables) return {};
    const Engine e = EngineOf(m.seed);
    const double boost = std::max(0.0, load - 100) / 100, closed = std::max(0.0, 100 - load); // kPa under the open air: less charge, room for more timing
    double timing = TableAt(p, *m.tables, kSparkTable, zone, load) - SparkShape(p, zone) - closed * (p.diesel ? .03 : .14), more = 0;
    if (running) { // Eco and Normal move the whole map
        const Asked own = AskedAt(p, m, InZones(zone)), now = AskedAt(p, *running, InZones(zone));
        timing += now.ignition - own.ignition, more = now.fuel - own.fuel;
    }
    // Little charge hardly knocks, however lean the cruise is.
    const double room = std::min(2.0, .03 * std::max(0.0, FullLoad(p, running ? *running : m, zone) - load)) + .18 * closed;
    const Cell c = CellOf(e, p, InZones(zone), boost, timing, FuelOf(p, m, *m.tables, e, zone, boost, load, true, most) + more, heat, 0, room);
    const double part = 1 - closed / 100;
    return {c.torque * part, c.afr * (p.diesel ? kDieselAfr : 1), c.knock, c.exhaustTemp - 2.2 * closed, c.boost, c.duty * part, c.misfire};
}

double ZoneAt(const Parts& p, double rpm) { return std::clamp((rpm * 100 / p.revScale100 - 2500) / 1000, ColumnZone(0), ColumnZone(kColumns - 1)); }

namespace {
// What the boost table does to the load at this pedal, against the pedal a boost controller without one has (Tabled).
double PedalLoad(const Parts& p, const Tables& t, double zone, double pedal) {
    if (!p.Turbo() || pedal >= 1) return 1;
    const double most = MostLoad(p, zone), closed = (1 - pedal) * 50;
    const auto load = [&](double asked) { return std::max(10.0, std::min(100 + asked, most) - closed); };
    return load(TableAt(p, t, kBoostTable, zone, pedal * 100)) / load(TableAt(p, t, kBoostTable, zone, 100) * std::pow(std::max(0.0, pedal), 1.2));
}
} // namespace

Reading ReadDriven(const Parts& p, const Map& m, const Map& running, double rpm, double charge, double pedal, double heat, double* load) {
    if (!m.tables) return {};
    const double zone = ZoneAt(p, rpm), kpa = std::clamp(charge * FullLoad(p, running, zone) * PedalLoad(p, *m.tables, zone, pedal), 40.0 /* the lowest row */, MostLoad(p, zone));
    if (load) *load = kpa;
    return ReadHeld(p, m, zone, kpa, heat, &running, p.diesel ? TableAt(p, *m.tables, kFuelTable, zone, pedal * 100) / 10 : 1e9);
}

sim::PartThrottle PartThrottleOf(const Parts& p, const Map& m, const Map& running) {
    sim::PartThrottle out;
    for (auto* grid : {&out.charge, &out.pedal}) for (auto& row : *grid) row.fill(0x1000);
    if (!m.tables) return out;
    Map plain = m, plainRunning = running;
    SetTables(plain, p, TablesOf(p, m)); // the same line flat out, and below it what would follow from that
    plainRunning.tables = plain.tables;
    constexpr int kTop = sim::PartThrottle::kRows - 1;
    for (int c = 0; c < sim::PartThrottle::kSpeeds; c++) {
        const double rpm = c * sim::PartThrottle::kStep, heat = RaceHeat(running);
        const auto ratio = [&](double charge, double pedal) {
            return std::max(.02, ReadDriven(p, m, running, rpm, charge, pedal, heat).multiplier) / std::max(.02, ReadDriven(p, plain, plainRunning, rpm, charge, pedal, heat).multiplier);
        };
        const double flat = ratio(1, 1);
        const auto q12 = [](double v) { return int32_t(std::lround(std::clamp(v, .05, 1.35) * 4096)); };
        for (int r = 0; r < kTop; r++) {
            const double share = std::max(.08, double(r) / kTop), charged = ratio(share, 1);
            out.charge[size_t(r)][size_t(c)] = q12(charged / flat);
            out.pedal[size_t(r)][size_t(c)] = q12(ratio(share, share) / charged);
        }
    }
    return out;
}

// ---------------------------------------------------------------- the car record

Preview::Preview(const Map* map, double heat) { previewing = true, previewMap = map, previewHeat = heat; }
Preview::~Preview() { previewing = false, previewMap = nullptr, previewHeat = 1; }

void ApplyClutch(sim::CarParams& params, const Parts& parts) {
    // The torque a closing clutch passes on during a shift. The original gives every clutch 0 (the engine only falls by its
    // own friction), which stays the stock clutch: 0.19 s on the 330Ci, down to about 0.07 s with the race clutch.
    static constexpr uint8_t kCloses[4] = {0, 5, 12, 25};
    params.clutchCode = kCloses[size_t(parts.clutchStage)];
    const int holds = std::clamp(int(std::lround(parts.clutchNm * sim::kTorquePerNm)), 0, 32767);
    params.reserved15E[2] = uint8_t(holds), params.reserved15E[3] = uint8_t(holds >> 8);
    params.reserved15E[4] = holds ? sim::kClutchMark : 0;
}

double BoostPower(const Parts& p, const Map& m, double rpm, double share) {
    if (!p.Turbo() || share >= 1) return 1;
    const double x = std::clamp((rpm * 100 / p.revScale100 - 2500) / 1000, 0.0, double(kZones - 1)), density = CoolingOf(p).density;
    const double full = std::min(AskedAt(p, m, x).boost, p.boostCap10 / 10.0 * At(Reach(p), x));
    const auto charge = [&](double boost) { return Spark(p, boost) * (1 + density * boost) * (1 + 1.06 * boost - .9 * std::pow(std::max(0.0, boost - 1.25), 2)); }; // CellOf's
    return std::min(1.0, charge(full * std::max(0.0, share)) / charge(full));
}

int PeakBoost10(const Map& m) { return *std::max_element(m.boost10.begin(), m.boost10.end()); }

namespace {
double MapPower(const Parts& p, const Map& m) { // over the revs a race uses, hot
    double sum = 0;
    for (int z = 1; z < kZones; z++) {
        const double rpm = p.ZoneRpm(z);
        sum += rpm * (p.original ? OriginalMultiplier(p, m, rpm, RaceHeat(m)) : Read(p, m, rpm, RaceHeat(m)).multiplier);
    }
    return sum;
}
Map Moved(Map m, const Parts& p, int boost, int ignition, int fuel) {
    for (int& b : m.boost10) b = std::max(std::min(b, 1), b + boost);
    for (int& i : m.ignition) i += ignition;
    for (int& f : m.fuel) f += fuel;
    Clamp(m, p);
    return m;
}
double Leanest(const Parts& p, const Map& m) {
    double afr = 0;
    for (int z = 1; z < kZones; z++) afr = std::max(afr, Read(p, m, p.ZoneRpm(z), RaceHeat(m)).afr);
    return afr;
}
// Every few degrees and tenths of a bar from the full map: the setting that comes closest to what the mode is for.
Map Worked(const Map& full, const Parts& p, int mode, double share0 = 0) {
    const double power = std::max(1e-6, MapPower(p, full)), warned = Warnings(p, full);
    const int top = p.Turbo() ? PeakBoost10(full) : 0, least = top - std::min(top, std::max(3, (top + 1) / 2));
    const double wanted = share0 > 0 ? share0 : mode == kEco ? .78 : 1 / 1.1;
    Map best = full;
    double miss = 1e9;
    const int leaner = mode == kEco ? 4 : 0;
    for (int boost = 0; boost <= least; boost++)
        for (int late = 0; late <= (p.diesel ? 0 : 12); late++)
            for (int step = 0; step <= leaner + (p.diesel ? 8 : 0); step++) {
                const Map m = Moved(full, p, -boost, -late, -2 * step);
                const double share = MapPower(p, m) / power;
                double off = std::abs(share - wanted) * 100;
                // Less boost is the kinder way to less power, so retarding comes at a price; Eco has to be lean and late.
                if (mode == kNormal) off += .12 * late + .15 * step;
                else off += (p.diesel ? 0 : .8 * std::abs(late - 4)) + (p.diesel ? 3 * std::max(0.0, 20.5 - Leanest(p, m)) : 6 * std::abs(Leanest(p, m) - 13.1));
                off += 20 * std::max(0.0, Warnings(p, m) - warned);
                for (int z = 1; z < kZones; z++) off += 10 * std::max(0.0, RaceKnock(p, m, z) - kKnockShown);
                if (off < miss) miss = off, best = m;
            }
    return best;
}
} // namespace

bool ModesFit(const Parts& p) { return FuelTrims(p) && !p.pump; }

namespace {
std::array<int, 3 * kZones> RowsOf(const Map& m) {
    std::array<int, 3 * kZones> out;
    std::copy(m.fuel.begin(), m.fuel.end(), std::copy(m.ignition.begin(), m.ignition.end(), std::copy(m.boost10.begin(), m.boost10.end(), out.begin())));
    return out;
}
void PutRows(Map& m, const std::array<int, 3 * kZones>& rows) {
    std::copy_n(rows.begin(), kZones, m.boost10.begin()), std::copy_n(rows.begin() + kZones, kZones, m.ignition.begin()), std::copy_n(rows.begin() + 2 * kZones, kZones, m.fuel.begin());
}
ModeSet SetFrom(const Map& m, int percent) { return {RowsOf(m), m.tables, percent, m.hold, m.smoke}; }
ModeSet EcoFrom(const Map& normal, const Parts& p) {
    Map base = normal;
    base.sets.reset(), base.tables = nullptr, base.raced = false, base.full = {}, base.antilag = base.smoke = 0;
    Map eco = Worked(base, p, kEco, .78 * 1.1 * (1000 - normal.hold) / 1000);
    eco.hold = 0;
    return SetFrom(eco, -1);
}
// Aggressive: the cleanest map with all of the power these parts have in this engine. What it costs is in Hardness, car_wear.cpp and Thirst.
ModeSet AggressiveFrom(const Map& normal, const Parts& p) {
    Map hot = normal;
    const Map& best = BestCleanMap(p, normal.seed);
    hot.boost10 = best.boost10, hot.ignition = best.ignition, hot.fuel = best.fuel;
    hot.sets.reset(), hot.tables = nullptr, hot.hold = hot.smoke = 0;
    return SetFrom(hot, 100);
}
void Follow(ModeSets& s, const Map& normal, const Parts& p) { s.at[kEco] = EcoFrom(normal, p), s.at[kAggressive] = AggressiveFrom(normal, p); }
} // namespace

Map SetMode(Map m, int mode) {
    if (!m.sets || mode < 0 || mode >= kModes) return m;
    if (const ModeSet& set = m.sets->at[size_t(mode)]; mode != m.mode) PutRows(m, set.rows), m.tables = set.tables, m.hold = set.hold, m.smoke = set.smoke;
    m.mode = mode;
    return m;
}

bool HasMode(const Map& m, int mode) { return !m.sets ? mode != kAggressive : mode != kAdvanced || m.mode == kAdvanced || m.sets->at[kAdvanced].tables; }
const char* ModeName(const Map& m) { return !m.sets && m.mode == kAdvanced ? "AGGRESSIVE" : kModeNames[size_t(m.mode)]; }

Map Together(Map m, const Parts& p, const Map& simple, const Map* advanced, int mode) {
    if (!ModesFit(p) || m.sets) return m;
    auto s = std::make_shared<ModeSets>();
    Map normal = simple;
    normal.tables = nullptr;
    s->at[kNormal] = SetFrom(normal, -1), Follow(*s, normal, p), s->at[kAdvanced] = SetFrom(advanced ? *advanced : normal, -1);
    if (advanced) s->at[kAdvanced].hold = s->at[kAdvanced].smoke = 0;
    m.sets = std::move(s), m.modes = true, m.other = 0, m.raced = false, m.full = {}; // all of them come with the ECU
    m.mode = -1;
    return SetMode(std::move(m), mode == kAdvanced && !advanced ? int(kNormal) : mode);
}

Map Stowed(Map m, const Parts& p, int percent) {
    if (!m.sets) return m;
    const ModeSet& was = m.sets->at[size_t(m.mode)];
    ModeSet now = SetFrom(m, percent);
    const bool cells = was.tables == m.tables || (was.tables && m.tables && was.tables->SameCells(*m.tables));
    if (cells) now.tables = was.tables;
    if (cells && was.rows == now.rows && was.hold == now.hold && was.smoke == now.smoke && (m.mode == kEco || m.mode == kAggressive || was.percent == now.percent)) return m;
    auto s = std::make_shared<ModeSets>(*m.sets);
    if (m.mode == kNormal && (was.rows != now.rows || was.hold != now.hold)) Follow(*s, m, p);
    s->at[size_t(m.mode)] = std::move(now);
    m.sets = std::move(s);
    return m;
}

namespace {
Parts PartsOf(uint32_t key, Parts p) { // of the same car, when it had these on
    p.turboStage = int(key & 7), p.boostCap10 = int(key >> 3 & 63), p.intercooler = int(key >> 17 & 3), p.fuel = int(key >> 20 & 3), p.plugs = int(key >> 22 & 3);
    p.exhaust = key >> 9 & 1, p.cams = key >> 10 & 1, p.ports = key >> 11 & 1, p.forged = key >> 12 & 1, p.factoryTurbo = key >> 15 & 1;
    if (p.turboStage >= 2) p.fuel = p.fuel == 3 ? 0 : std::max(1, p.fuel);
    return p;
}
}

Map AsFlashed(Map m, const Parts& p) {
    if (!ModesFit(p)) return m;
    const Parts old = m.parts ? PartsOf(m.parts, p) : p;
    const Engine e = EngineOf(m.seed);
    const auto fits = [&](const Parts& q, const Tables& t) {
        for (int k = 0; k < kTables; k++) if (t.cells[size_t(k)].size() != TableRows(q, Table(k)).size() * size_t(kColumns)) return false;
        return true;
    };
    // A map that never had a turbo asks for no boost: the spring of the wastegate gives half of the kit's.
    const auto sprung = [&](Map& one) { if (p.Turbo() && !PeakBoost10(one)) one.boost10.fill((BoostLimit10(p) + 1) / 2); };
    const auto work = [&](Map one) {
        const auto was = one.tables;
        one.sets.reset(), one.tables = nullptr;
        if (!was) return sprung(one), one;
        if (!fits(old, *was)) return sprung(one), one; // a broken line keeps the five zones
        if (old.Key() == p.Key()) return SetTables(one, p, *was), one;
        SetTables(one, old, *was);
        Map zones = one;
        zones.tables = nullptr, sprung(zones);
        Tables t = TablesOf(p, zones);
        for (int k = 0; k < kTables; k++) {
            if (was->cells[size_t(k)].empty()) continue;
            const auto rows = TableRows(p, Table(k));
            for (size_t row = 0; row < rows.size(); row++)
                for (int c = 0; c < kColumns; c++) {
                    const double zone = ColumnZone(c), boost = std::max(0, rows[row] - 100) / 100.;
                    double v = TableAt(old, *was, Table(k), zone, rows[row]);
                    // The fuel stays, the air is another. At part throttle the lambda control takes care of it.
                    if (k == kMixtureTable && !p.diesel && rows[row] >= 100) v *= AirMass(p, e, zone, boost) / AirMass(old, e, zone, old.Turbo() ? boost : 0);
                    t.cells[size_t(k)][row * size_t(kColumns) + size_t(c)] = std::clamp(int(std::lround(v)), TableLimit(p, Table(k), false), TableLimit(p, Table(k), true));
                }
        }
        SetTables(one, p, std::move(t));
        return one;
    };
    if (!m.sets) return work(m);
    auto sets = std::make_shared<ModeSets>(*m.sets);
    if (NoAggressive(m)) sets->at[kAggressive] = AggressiveFrom(m, old); // the parts it was flashed for
    for (ModeSet& set : sets->at) {
        Map one = m;
        PutRows(one, set.rows), one.tables = set.tables;
        one = work(one), set.rows = RowsOf(one), set.tables = one.tables;
    }
    const int mode = m.mode == kAdvanced && !sets->at[kAdvanced].tables ? int(kNormal) : m.mode;
    m.sets = std::move(sets), m.mode = -1;
    return SetMode(m, mode);
}

double Hardness(const Map& m) { // what Simple allows an engine takes all day; the last of its power it does not
    if (m.sets) return m.mode == kAggressive; // a clean Advanced map is the player's reward; a bad one pays for its own knock and heat
    return m.modes && m.mode == kWhole;
}

double Wearing(const Map& m) { return m.sets && m.mode == kAggressive ? 4 : 1 + .8 * Hardness(m); }
double Thirst(const Map& m) { return m.sets && m.mode == kAggressive ? 1.4 : 1; }

Map WithMode(Map m, const Parts& p, int mode) {
    if (!ModesFit(p) || mode < 0 || mode >= kModes || (mode == kAggressive && !m.sets)) return m;
    const std::array<std::array<int, kZones>*, 3> rows{&m.boost10, &m.ignition, &m.fuel};
    if (m.sets) { // each its own
        m = SetMode(std::move(m), mode), Clamp(m, p), m.full = RowsOf(m), m.raced = true;
        return m;
    }
    if (!m.raced) {
        Clamp(m, p);
        for (size_t r = 0; r < 3; r++) std::copy(rows[r]->begin(), rows[r]->end(), m.full.begin() + ptrdiff_t(r * kZones));
    } else for (size_t r = 0; r < 3; r++) std::copy_n(m.full.begin() + ptrdiff_t(r * kZones), kZones, rows[r]->begin());
    m.raced = true, m.mode = mode;
    if (mode == kWhole) return m;
    // The gauges ask at every step: the last few are kept.
    Map key = m;
    key.pops = key.overrun = key.hardCut = key.tunerPercent = 0, key.modes = false, CopyCams(key, {});
    struct Known { Map key, rows; Parts parts; };
    thread_local std::array<Known, 8> known{};
    thread_local size_t next = 0;
    const Known* found = nullptr;
    for (const Known& k : known) if (k.key == key && k.parts == p) found = &k;
    if (!found) {
        Map full = m;
        full.antilag = full.smoke = 0;
        Known& k = known[next++ % known.size()];
        k = {key, Worked(full, p, mode), p}, found = &k;
    }
    m.boost10 = found->rows.boost10, m.ignition = found->rows.ignition, m.fuel = found->rows.fuel;
    return m;
}

Map Raced(const Map& m, const Parts& p) { return m.raced || (!m.modes && m.mode == kWhole) ? m : WithMode(m, p, m.mode); }

bool FuelTrims(const Parts& p) { return p.computer && !p.carburettor; }
bool IgnitionTrims(const Parts& p) { return FuelTrims(p) && !p.diesel; }

Map Trimmed(Map m, const Parts& p, const Trim& t) {
    if (t == Trim{}) return m;
    if (t.mode >= 0) m = WithMode(m, p, t.mode);
    for (int& b : m.boost10) b += t.boost;
    if (!m.jets) {
        for (int& i : m.ignition) i += t.ignition;
        for (int& f : m.fuel) f += t.fuel;
    }
    if (t.antilag >= 0) m.antilag = t.antilag;
    m = WithPops(m, t.pops, t.overrun);
    Clamp(m, p);
    if (m.jets) SetJets(m, p); // the distributor and the jets follow the boost
    return m;
}

double TrimPower(const Parts& p, const Map& map, const Trim& trim, double rpm) {
    if (trim == Trim{}) return 1;
    Map own = map;
    Clamp(own, p);
    const Map now = Trimmed(own, p, trim);
    const auto torque = [&](const Map& m) { return (p.original ? OriginalMultiplier(p, m, rpm, RaceHeat(m)) : Read(p, m, rpm, RaceHeat(m)).multiplier) * (1000 - m.hold) / 1000; };
    return torque(now) / std::max(.01, torque(own));
}

bool CamsOff(const CarConfig& config, const Parts& parts) {
    if (!parts.computer || parts.carburettor || !parts.camMode) return false;
    return previewing && previewMap ? previewMap->camOff : CurrentMap(config.pad82, parts).camOff;
}

Map RunningMap(const CarConfig& config, const Parts& parts) {
    Map map = previewing && previewMap ? *previewMap : Raced(CurrentMap(config.pad82, parts), parts);
    Clamp(map, parts);
    return map;
}

void Apply(sim::CarParams& params, const CarConfig& config, const Parts& parts) {
    if (previewing && !previewMap) return;
    if (parts.original && parts.Stock() && !previewing && !Find(config.pad82)) return;
    Map map = previewing ? *previewMap : Raced(CurrentMap(config.pad82, parts), parts);
    if (const int pops = fuel::Pops(config); !previewing) map = WithPops(map, pops); // chosen at the wheel
    Clamp(map, parts);
    const double heat = (previewing ? previewHeat : 1) * RaceHeat(map);
    params.reserved15E[0] = EcuFlags(map);
    params.reserved15E[1] = sim::kEcuMark;
    if (map.launch || map.flatShift || map.gearCut != std::array<int, 6>{}) {
        params.reserved15E[16] = sim::kStartMark, params.reserved15E[17] = uint8_t(map.launch ? map.launch100 : 0), params.reserved15E[18] = map.flatShift;
        for (size_t g = 0; g < 6; g++) params.reserved15E[19 + g] = uint8_t(map.gearCut[g]);
    }
    for (int i = 0; i < params.torquePointCount && i < 16; i++) {
        const double torque = params.torque[i] * (parts.original ? OriginalMultiplier(parts, map, params.torqueRpm100[i] * 100.0, heat) : Read(parts, map, params.torqueRpm100[i] * 100.0, heat).multiplier) * (1000 - map.hold) / 1000;
        params.torque[i] = uint16_t(std::clamp(std::lround(torque), 1L, 65535L));
    }
    auto shift = [](uint8_t& v, int by) { v = uint8_t(std::clamp(int(v) + by, 10, 250)); };
    shift(params.revLimitRpm100, map.revLimit100);
    shift(params.upshiftRpm100, std::min(map.revLimit100, kRevRoom100)); // an automatic still shifts where the power is
    if (parts.turboStage && !parts.original) { // less boost: the turbo reaches it earlier (about 100 rpm per 0.1 bar)
        const int top = *std::max_element(map.boost10.begin(), map.boost10.end());
        params.turboBoost10 = uint8_t(std::max(1, top));
        shift(params.turboSpoolRpm100, -std::max(0, parts.boostCap10 - top));
    }
}

} // namespace gt2::dyno

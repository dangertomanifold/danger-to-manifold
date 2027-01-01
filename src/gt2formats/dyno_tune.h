#pragma once
// The dyno's engine model: boost, ignition and fuel maps in five rpm zones. Parts change the air flow,
// so the mixture drifts until the fuel map is corrected; the power of BuildCarParams is reached only with a good map.
// It covers the cars of the expansion that keep a GT2 body ("z" + a letter) and every other car in the player's
// garage; those are marked in their configuration (kNoMap or a map's number), so rivals keep the original's power.
//
// CarConfig::pad82 holds the number of the car's map. Maps never change once stored: saving a new one takes a new
// number, so older replays keep the map they were driven with.
#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <vector>

namespace gt2 {
struct CarConfig;
namespace sim { struct CarParams; struct PartThrottle; }

namespace dyno {

constexpr int kZones = 5;
constexpr std::array<int, kZones> kZoneRpm = {2500, 3500, 4500, 5500, 6500};
constexpr uint16_t kNoMap = 0xFFFF; // CarConfig::pad82 of a garage car without a map of its own

constexpr int kRevRoom100 = 5; // the rev limit moves 500 rpm either way, unless the car allows more (HighRevs)

// The full tables of an ECU, for the dyno's Advanced pages: a column for every half zone from 1.5 below the first to 1 above the last,
// a row for a load (kPa in the manifold) or a pedal position, the highest first. What the engine does with the throttle wide open runs
// through them; the five zones of the Map are read off that path (SetTables) and `detail` keeps what lies between them, so everything
// that moves the zones (the modes, the D-pad, the tuner) works on top of the tables.
enum Table { kSparkTable, kMixtureTable, kBoostTable, kFuelTable, kTorqueTable, kTables };
// The spark or injection timing in degrees; a petrol engine's AFR or a diesel's smoke limiter, in tenths; the boost by pedal in 0.01 bar; a diesel's
// fuel by pedal and its torque limiter, in tenths of a mg.
constexpr int kColumns = 14, kFinePoints = 66; // `detail` has a point every tenth of a zone
struct Tables {
    std::array<std::vector<int>, kTables> cells; // rows of kColumns, empty = not on this engine
    bool ready = false;                          // `detail` is worked out
    uint32_t made = 0;                           // for the parts with this key
    std::array<std::array<float, kFinePoints>, 3> detail{}; // boost in bar, ignition, fuel in %
    bool SameCells(const Tables& o) const { return cells == o.cells; }
};

// The maps of one car (Mode): Normal is made on the dyno's Simple page. Eco and Aggressive are worked out from it, for the consumption and for all of the
// power the parts have, whatever it costs. Advanced has the full tables.
// The rest, from the rev limit to the cams, they share.
struct ModeSet {
    std::array<int, 3 * kZones> rows{};
    std::shared_ptr<const Tables> tables; // of Advanced; null there: the car has none yet
    int percent = -1;  // of the gain the parts allow
    int hold = 0, smoke = 0;
    bool operator==(const ModeSet&) const = default;
};
struct ModeSets {
    std::array<ModeSet, 4> at;
    bool operator==(const ModeSets&) const = default;
};
struct SetsOf : std::shared_ptr<const ModeSets> { // compared by what is in them
    using std::shared_ptr<const ModeSets>::shared_ptr;
    using std::shared_ptr<const ModeSets>::operator=;
    bool operator==(const SetsOf& o) const { return get() == o.get() || (get() && o.get() && *get() == *o.get()); }
};

struct Map {
    std::array<int, kZones> boost10{};  // 0.1 bar
    std::array<int, kZones> ignition{}; // degrees before top dead centre
    std::array<int, kZones> fuel{};     // % against the factory map
    int revLimit100 = 0;                // added to the rev limit
    uint32_t seed = 0;                  // the engine's own small differences; 0 = a typical engine
    int tunerPercent = 0;               // best result of the hired tuner with `tunerParts`
    uint32_t tunerParts = 0;
    uint32_t parts = 0;                 // Parts::Key() the map was saved with, 0 = unknown
    int hardCut = 0;                    // the rev limiter: 0 soft (fuel), 1 hard (ignition; a diesel's fuel, cut and back at once)
    int pops = 0;                       // 0 off, 1 light, 2 strong; what the versions before the overrun read
    int overrun = 0;                    // degrees the ignition is retarded by off the throttle, 0 = what `pops` meant (Overrun); on a diesel they stand for the post-injection's level
    // The cams of the engines in vtec.h, in place of the factory's setting.
    bool camOff = false;                // held still: no variable timing at all
    int camOn100 = 0, camOff100 = 0;    // two positions: the 100 rpm between which the intake cam is advanced; 0 = the factory's. `vtec100` is camOff100 of kCamSwitch
    bool camSet = false;                // a cam that turns all the time: the rows of `camAngle` count
    std::array<int, kZones> camAngle{}; // degrees of advance
    int antilag = 0;                    // 0 off, 1 light, 2 rally
    int smoke = 0;                      // a diesel's smoke map: 0 off, 1 light, 2 strong; fuel on top of `fuel`, which it leaves alone
    // For the start and the gears (sim::kStartMark), the same on all three maps.
    bool launch = false, flatShift = false; // the rev limit at a standing start; the ignition cut for a shift with the throttle open
    int launch100 = 0;                  // that limit, in 100 rpm; 0 = never set
    std::array<int, 6> gearCut{};       // % of the boost taken away in the gears 1..6
    int vtec100 = 0;                    // where the cams change over, in 100 rpm; 0 = as the factory set it (vtec.h)
    // Carburettors have three settings for the whole range; SetJets() works out `ignition` and `fuel` from them.
    // Maps of the versions that set every zone on its own have none: they drive as saved until FitJets().
    bool jets = false;
    // The three maps of one car, changed at the wheel (Mode). The rows above are the full ones, Aggressive; the other two are worked out from them.
    int mode = 0;       // the one the car starts a race with
    bool modes = false; // unlocked at the tuner's. Without it the car keeps to `mode`
    bool raced = false; // the rows are those of `mode`, `full` has the car's own (WithMode)
    std::array<int, 3 * kZones> full{};
    std::shared_ptr<const Tables> tables; // set on the Advanced pages, null = the five zones are all there is
    int hold = 0;                         // tenths of a per cent of the torque the ECU holds back: Simple ends at 90 % of the potential
    SetsOf sets;                          // the car's three maps; the rows above are then those of `mode`. null = cars of before v197: Normal and Eco are worked out from one
    int other = 0;                        // the number of the car's map of the other kind, 0 = none
    int mainJet = 0, airJet = 0, distributor = 0; // steps from kMainJetSize and kAirJetSize, degrees from the usual curve
    bool operator==(const Map&) const = default;
};

enum Mode { kAdvanced, kNormal, kEco, kAggressive, kModes, kWhole = kAdvanced /* the one map of cars of before v197, called Aggressive then */ };
inline constexpr const char* kModeNames[kModes] = {"ADVANCED", "NORMAL", "ECO", "AGGRESSIVE"};
inline constexpr int kModeOrder[kModes] = {kEco, kNormal, kAggressive, kAdvanced}; // at the wheel, up is further

// What can be set on variable valve timing (vtec.h): the changeover; the speeds an intake cam turns at and back; the same without the model's
// kPhaseMark, for the smooth ones of the first years; the angle in every zone.
enum Cams { kNoCams, kCamLift, kCamSwitch, kCamWindow, kCamAngle };

inline constexpr int kStockCooler = 3; // Parts::intercooler of a car that is sold with a turbo and a small intercooler

inline constexpr int kSparkBoost10 = 12;        // the boost the stock coils still fire through
inline constexpr double kSparkLoss = .3;        // torque lost to misfires, per bar above it

// What the model needs to know about the fitted parts.
struct Parts {
    int turboStage = 0;   // 0 none
    int boostCap10 = 0;   // the kit's boost
    // A turbo without an ECU (carburettors, mechanical injection): the spring of the wastegate holds the boost, and only a boost controller lets the
    // driver set it. With a manual one a factory turbo goes `springRoom10` over its spring; boostCap10 has it already.
    bool springOnly = false;
    int springRoom10 = 0;
    int intercooler = 0;  // expansion cars with a turbo kit: 0 none, 1 front mount (the power of the parts tables), 2 race core
    bool exhaust = false, cams = false, ports = false, forged = false, computer = false;
    // Original cars only (all left alone for the expansion's): their boost is the model's, not the table's.
    bool original = false, factoryTurbo = false, carburettor = false;
    bool pump = false;   // a diesel's mechanical pump: it cannot inject a second time, so no post-injection
    bool diesel = false; // no knock, no ignition: the timing is the injection's, and too much fuel is smoke
    bool openEcu = false; // sold with an ECU that can be tuned: race cars and the cars of the tuning houses. `computer` is set with it
    bool factoryEcu = false; // the maker's own ECU, which can be read and written (FactoryTunable), with no other in its place. `computer` is set with it
    int antilagStage = 3; // the turbo stage antilag starts at: 0 a racing car with a turbo of its own, less than 3 where no more is sold
    // From the Tuning Shop, without rows in the tables (fuel_parts.h): pump and injectors, by stage; 1 = colder plugs,
    // 2 = strong coils with them. The stock coils lose sparks above kSparkBoost.
    int fuel = 0, plugs = 0;
    int revScale100 = 100; // the zones against a 6500 rpm engine
    int revRoom100 = kRevRoom100; // how far the rev limit can be raised
    int vtecFactory = 0, vtecIdeal = 0; // rpm of the changeover of a DOHC VTEC engine: as sold, and the best one for these parts in a typical engine; 0 = none
    bool camTurns = false;              // the same for an intake cam that only turns (vtec.h, kSwitch)
    const char* camName = "";           // what its maker calls it
    int camMode = 0;                    // Cams
    int camStage = 0, camPeak = 0, camLimit = 0; // the sharper cams' stage; rpm of the stock engine's torque peak and of its red line
    uint32_t backyard = 0; // what was done to it in the backyard and works (backyard_mods.h), and where the ear left the distributor
    int luck = 0;
    uint8_t extras = 0;       // the intake, timing and cooling parts on it, a bit each (engine_extras.h); no map depends on them
    bool ownThrottles = false; // one per cylinder, from the last NA tune
    double partsGain = 1;  // power of the parts tables against the stock engine
    // The clutch holds a multiple of the stock engine's torque, by its stage (kClutchHolds). It does not touch the model.
    int clutchStage = 0;
    double clutchNm = 0; // 0 = unknown, never slips
    // The kits from Stage 2 on need the bigger pump and injectors of the Fuel department (either set feeds all of them).
    bool ShortOfFuel() const { return turboStage >= 2 && !fuel; }
    bool WeakSpark() const { return !diesel && Turbo() && plugs < 2 && boostCap10 > kSparkBoost10; }
    // What the tables' power stands for: the stock parts, but with the fuel its turbo needs and every spark (3 = coils without the colder plugs).
    Parts StockFuel() const { Parts p = *this; p.backyard = 0, p.luck = 0; p.fuel = turboStage >= 2, p.plugs = 0; if (p.WeakSpark()) p.plugs = 3; return p; }
    bool Turbo() const { return turboStage || factoryTurbo; }
    bool Mechanical() const { return carburettor || pump; } // no ECU at all: screws, one for the whole range, and one setup of them
    bool BoughtEcu() const { return computer && !factoryEcu; } // comes with a base map; the others start from the factory's
    bool Stock() const { return !turboStage && !exhaust && !cams && !ports && !forged; }
    int ZoneRpm(int zone) const { return (kZoneRpm[size_t(zone)] * revScale100 / 100 + 50) / 100 * 100; }
    uint32_t Key() const;
    bool operator==(const Parts&) const = default;
};

inline constexpr std::array<double, 4> kClutchHolds{1.3, 1.6, 2.0, 4.0}; // the last one holds everything our own cars can be tuned to (clutch_strength_checks.cpp)

Map Fresh(const Parts& parts, uint32_t seed); // what the ECU of a car nobody has mapped runs on
Map AsFlashed(Map map, const Parts& parts); // a map flashed for other parts, on these: the same boost, spark and fuel as before
bool SameParts(uint32_t savedKey, const Parts& parts); // Map::parts, those saved before the fuel parts came off the turbo kits included

struct Reading { // one zone of a pull
    double multiplier = 1; // against the power of the parts tables
    double afr = 0, knock = 0, exhaustTemp = 0, boost = 0, injectorDuty = 0;
    double misfire = 0; // the share of the sparks that fail
};

bool Tunable(uint32_t carId); // a car of the expansion with the dyno's own part tables
bool Active(uint32_t carId, const CarConfig& config); // the dyno's model runs for this car
bool Diesel(uint32_t carId);
bool FactoryTunable(uint32_t carId); // its own ECU can be tuned, nobody has to buy one
int Changeover(const Parts& parts, const Map& map);     // rpm the cams change over at with this map; 0 = not a VTEC engine
int IdealChangeover(const Parts& parts, uint32_t seed); // the best one for this very engine
constexpr int kLeastLaunch100 = 25, kMostLaunch100 = 80, kMostGearCut = 60, kGearStep = 5;
constexpr int kLeastVtec100 = 30, kMostVtec100 = 85;
constexpr int kNoChangeover = 25500; // Changeover() with the cams switched off: never
constexpr int kLeastCam100 = 10, kCamRoom100 = 5, kMostCamAngle = 45;
struct CamSpan { int on = 0, off = 0; }; // rpm the intake cam is advanced between
CamSpan CamSpanOf(const Parts& parts, const Map& map); // kCamSwitch and kCamWindow
CamSpan IdealCamSpan(const Parts& parts, uint32_t seed);
int CamAngle(const Parts& parts, const Map& map, int zone); // kCamAngle
int FactoryCamAngle(const Parts& parts, int zone);
int IdealCamAngle(const Parts& parts, uint32_t seed, int zone);
void SetIdealCams(Map& map, const Parts& parts);
void CopyCams(Map& to, const Map& from);
double CamGain(const Parts& parts, const Map& map, double rpm); // the torque against the factory's setting of the cams, which is 1; not the changeover's (sim/vtec.h)
bool CamsOff(const CarConfig& config, const Parts& parts);      // in the map this car runs

// Off the throttle: the ignition retarded, so that the charge still burns in the exhaust. More degrees are more and louder bangs, a hotter
// manifold and more wear. The first versions had two settings, and diesels still do.
constexpr int kOverrunStep = 5, kMostOverrun = 35, kLightOverrun = 10, kStrongOverrun = 25;
constexpr int Overrun(int pops, int degrees) { return !pops ? 0 : degrees ? degrees : pops == 1 ? kLightOverrun : kStrongOverrun; }
inline int Overrun(const Map& map) { return Overrun(map.pops, map.overrun); }
// A diesel burns its pops from a late injection, in five levels: the old light and strong are the second and the fourth.
constexpr std::array<int, 6> kPostInjection{0, 5, 10, 15, kStrongOverrun, kMostOverrun};
constexpr int PostLevel(int degrees) { int level = 0; while (level < 5 && kPostInjection[size_t(level)] < degrees) level++; return level; }
constexpr int OverrunStep(int degrees, int by, bool diesel) { return diesel ? kPostInjection[size_t(std::clamp(PostLevel(degrees) + by, 0, 5))] : std::clamp(degrees + by * kOverrunStep, 0, kMostOverrun); }
constexpr int PopsOf(int degrees) { return degrees <= 0 ? 0 : degrees <= 15 ? 1 : 2; }
bool TunerBuilt(uint32_t carId); // finished cars of the tuning houses: aftermarket ECU as sold, although the parts tables have a Computer
// Ours on carburettors: sold with mechanical injection or a small carburettor, the NA Tune kits bring the big ones.
// A new car needs its id in Carburettor() and part names in the pack, nothing else.
inline bool StockFuelling(const Parts& p) { return p.carburettor && !p.original && !p.cams; }
constexpr double kDieselAfr = 1.4; // the model's mixture against a diesel's: 12.6 is 17.6, the smoke limit
constexpr int kMainJetSize = 145, kAirJetSize = 180, kJetStep = 5; // 0.01 mm, as Weber stamps them
constexpr double kMainJetFuel = .03; // the fuel of one step of the main jet, over the whole range
constexpr int kCarburettorRevs100 = 110; // ours: sharper cams move the power up, the limiter stops here
bool HighRevs(uint32_t carId); // the rev limit can be set all the way up to kCarburettorRevs100 (the Civic 1.3)
bool Carburettor(uint32_t carId); // jets and a distributor (or mechanical injection) instead of an ECU
bool Injected(uint32_t carId); // of those: sold with mechanical injection
bool FuelComputer(uint32_t carId); // injects by an ECU, which knows what the engine burns; carburettors and a diesel's mechanical pump do not
void SetJets(Map& map, const Parts& parts); // the ignition and fuel rows of the jets and the distributor
void FitJets(Map& map, const Parts& parts); // the nearest jets and distributor setting to a map that has none
Map FactoryMap(const Parts& parts, uint32_t seed = 0);
Map BaseMap(const Parts& parts, uint32_t seed);     // a safe map for a typical engine
// The map the car runs: its saved one. Without one, or once an engine part has changed, a car with the Computer
// part gets the base map for its parts and a car without it the factory map. `seed` is for an engine without a saved map.
Map CurrentMap(uint16_t id, const Parts& parts, uint32_t seed = 0, bool* saved = nullptr);
const Map& BestMap(const Parts& parts, uint32_t seed); // the best values on the sliders' grid (cached)
// The same without knock on a hot engine: what a carburettor car's few settings can really reach. The power of the tables stays
// tied to BestMap, so saved maps drive as before. Not cached.
Map BestCleanMap(const Parts& parts, uint32_t seed);
Map Between(const Parts& parts, const Map& from, const Map& to, const std::array<double, kZones>& amount);
// `heat` 0 = the short pull on the dyno, 1 = after a few laps.
Reading Read(const Parts& parts, const Map& map, double rpm, double heat);
// The torque left when a worn turbo makes only `share` of the map's boost; the ECU trims fuel and timing to the air it gets.
double BoostPower(const Parts& parts, const Map& map, double rpm, double share);
// Turned at the wheel (the boost controller of the Tuning Shop, an open ECU's ignition, fuel, antilag and pops, the traction control): boost, ignition
// and fuel by the same step in every zone. The first four are for this race only, the car keeps the others (fuel_parts.h).
constexpr int kAbsOff = 1, kEspOff = 2; // Trim::off
struct Trim {
    int boost = 0;    // 0.1 bar against the map
    int ignition = 0; // degrees taken out, never above 0
    int fuel = 0;     // % on top of the map's: richer is cooler and knocks less, leaner makes the power until it hurts
    int antilag = -1; // as Map::antilag; -1 = the map's, or for tcs the car's own setting
    int tcs = -1;     // 0 off, else CarConfig::tcsLevel. Not the engine's, it only travels with the rest
    int pops = -1;    // as Map::pops
    int overrun = 0;  // as Map::overrun, with `pops` set
    int mode = -1;    // of the car's three maps; -1 = the one it started with. Boost, ignition and fuel are on top of it
    int valve = -1;   // of the exhaust: 0 closed, 1 open. Only heard
    int off = 0;      // kAbsOff, kEspOff: switched off at the wheel. Not the engine's either
    bool operator==(const Trim&) const = default;
};
bool IgnitionTrims(const Parts& parts);                    // with an ECU that can be tuned; a diesel has no ignition
bool FuelTrims(const Parts& parts);
Map Trimmed(Map map, const Parts& parts, const Trim& trim);
// The car's maps, see Mode. Without `sets` (before v197) the car's own map is the whole one, Normal gives about a tenth of it away;
// Eco is lean with less boost and ignition, for the consumption. Cars whose ECU can be tuned have them.
bool ModesFit(const Parts& parts);
Map Together(Map shared, const Parts& parts, const Map& simple, const Map* advanced, int mode); // three maps for a car that has none; what they share is `shared`'s
Map Stowed(Map map, const Parts& parts, int percent); // what was changed goes into `sets`, and Eco and Aggressive follow Normal
Map SetMode(Map map, int mode);  // another of the `sets`, from a Stowed() map
bool HasMode(const Map& map, int mode); // there may be no Advanced
const char* ModeName(const Map& map);
double Hardness(const Map& map); // 0..1: how much of its price a hard map asks for, in heat
double Wearing(const Map& map);  // how many times faster the engine and the turbo wear by it
double Thirst(const Map& map);   // how much more it burns under load: the price of Aggressive, on top of what its mixture says
Map WithMode(Map map, const Parts& parts, int mode); // from any of the three
Map Raced(const Map& map, const Parts& parts);       // the rows the car drives with: WithMode(map.mode)
int PeakBoost10(const Map& map);
double TrimPower(const Parts& parts, const Map& map, const Trim& trim, double rpm); // the torque against the map's own, at one engine speed
Map WithPops(Map map, int pops, int overrun = 0); // -1 = as it is; the degrees of the map stay where `pops` is what they are
Map RunningMap(const CarConfig& config, const Parts& parts); // Raced(CurrentMap), or the one of a Preview, within its limits
void Clamp(Map& map, const Parts& parts);
// ---- the tables
constexpr double ColumnZone(int column) { return -1.5 + .5 * column; } // in zones: 0 = the first
int ZoneSpeed(const Parts& parts, double zone); // rpm, to the next 50
std::vector<int> TableRows(const Parts& parts, Table table); // kPa or % of pedal, from the top; empty = this engine has no such table
bool TablesFit(const Parts& parts);             // an ECU that can be tuned
Tables TablesOf(const Parts& parts, const Map& map); // that do what the five zones do
void SetTables(Map& map, const Parts& parts, Tables tables); // the zones follow
int TableLimit(const Parts& parts, Table table, bool most);
double TableAt(const Parts& parts, const Tables& tables, Table table, double zone, double row); // between the cells
double FullLoad(const Parts& parts, const Map& map, double zone);  // kPa with the throttle wide open
double MostLoad(const Parts& parts, double zone);                  // what the turbo can make there
// The engine held on the rollers at one speed and load, by the map's tables. `multiplier` is the torque against the same map's at another point.
Reading ReadHeld(const Parts& parts, const Map& map, double zone, double load, double heat, const Map* running = nullptr /* the same map in its mode, Raced() */, double most = 1e9 /* mg a diesel's pedal asks for */);
// The engine on the road: the share of its full load it runs at (sim::EngineCharge) and the pedal, 0..1. `running` is `map` with its mode and what
// was turned at the wheel. `load`, if given, gets the kPa.
Reading ReadDriven(const Parts& parts, const Map& map, const Map& running, double rpm, double charge, double pedal, double heat, double* load = nullptr);
sim::PartThrottle PartThrottleOf(const Parts& parts, const Map& map, const Map& running);
double ZoneAt(const Parts& parts, double rpm);
int BoostLimit10(const Parts& parts);
bool AntilagFits(const Parts& parts);   // with the Computer part, from Parts::antilagStage
void ApplyClutch(sim::CarParams& params, const Parts& parts); // how much the clutch holds and how hard it closes on a shift
bool SmokeFits(const Parts& parts);     // any diesel with the Computer part, with or without a turbo
constexpr std::array<double, 3> kSmokeFuel{0, .12, .35}, kSmokePower{1, .99, .97}; // the smoke map: more fuel, and what is left of the power
Map WithoutSmoke(Map map);              // the player's own map: what the tuner, Potential and the advice go by
uint8_t EcuFlags(const Map& map);       // CarBody::ecuFlags (car_body.h)
double RaceHeat(const Map& map);        // `heat` of Read() in a race: antilag cooks the engine
constexpr double kKnockShown = .5;      // degrees of knock from which the gauges, the dyno and the wear count it
double RaceKnock(const Parts& parts, const Map& map, int zone); // the worst knock of a race from halfway to the zone below to halfway to the next
// Less ignition (or distributor), more fuel where the exhaust is hot, until the engine does not knock in a race. True when it had to.
// `cool`: until the exhaust and the mixture are out of the yellow too. For maps nobody has chosen, not for the player's.
bool TakeOutKnock(Map& map, const Parts& parts, bool cool = false);

// What the dyno's page shows in green.
constexpr double kRichAfr = 11.4, kLeanAfr = 13.3, kRichDiesel = 16.5, kLeanDiesel = 21, kWarmExhaust = 940, kBusyInjectors = .9; // and no misfires
// 0 = every reading of the page is green, on the hot engine of a race. A smoke map is rich on purpose and does not count.
double Warnings(const Parts& parts, const Map& map);
// The most power with every reading green: the hired tuner's map. `ease` 0..1 holds a zone back from it, still green. An
// engine that cannot be all green gets the map closest to it.
Map SafeMap(const Parts& parts, uint32_t seed, int antilag, const std::array<double, kZones>& ease = {}, const Map* most = nullptr);

// The store: one line per map, only ever appended. Without a path the maps live in memory.
void SetStore(const std::filesystem::path& path);
std::optional<Map> Find(uint16_t id);
uint16_t Save(const Map& map); // 0 when the store is full

// BuildCarParams calls this last. `config.pad82` picks the map; Preview replaces it while it lives (the dyno page).
void Apply(sim::CarParams& params, const CarConfig& config, const Parts& parts);
struct Preview {
    Preview(const Map* map, double heat); // map null = no dyno effect at all
    ~Preview();
    Preview(const Preview&) = delete;
    Preview& operator=(const Preview&) = delete;
};

} // namespace dyno
} // namespace gt2

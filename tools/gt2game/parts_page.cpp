#include "parts_page.h"

#include <algorithm>

#include "game/career/achievements.h"
#include "game/career/car_history.h"
#include "game/career/tuning.h"
#include "gt2formats/semi_auto.h"
#include "gt2formats/abs_parts.h"
#include "gt2formats/manual_swap.h"
#include "gt2formats/shift_lockout.h"
#include "gt2formats/vtec.h"
#include "gt2formats/car_wear.h"
#include "gt2formats/fuel_parts.h"
#include "gt2formats/engine_extras.h"
#include "gt2formats/drift_parts.h"
#include "gt2formats/backyard_mods.h"
#include "gt2formats/gauge_parts.h"
#include "gt2formats/part_prices.h"
#include "gt2formats/tuning_pages.h"
#include "gt2formats/tyre_width.h"
#include "gt2formats/units.h"
#include "page_canvas.h"

namespace gt2game {
using namespace gt2;
using namespace page;

namespace {
const char* TitleOf(int tuneKind) {
    switch (tuneKind) {
    case career::kTuneBrakes: return "BRAKES";
    case career::kTuneBrakeController: return "BRAKE CONTROL";
    case career::kTuneClutch: return "CLUTCH";
    case career::kTuneComputer: return "ECU";
    case career::kTuneDisplacement: case career::kTuneEngineBalance: return "ENGINE";
    case career::kTuneFlywheel: return "FLYWHEEL";
    case career::kTuneGearbox: return "GEARBOX";
    case career::kTuneIntercooler: return "INTERCOOLER";
    case career::kTuneLightweight: return "WEIGHT REDUCTION";
    case career::kTuneLsd: return "DIFFERENTIAL";
    case career::kTuneMuffler: return "EXHAUST";
    case career::kTuneNaTune: return "CAMS AND NA TUNE";
    case career::kTunePortPolish: return "CYLINDER HEAD";
    case career::kTunePropellerShaft: return "DRIVESHAFT";
    case career::kTuneSuspension: return "SUSPENSION";
    case career::kTuneTurbo: return "TURBO";
    default: return "PARTS";
    }
}

std::string PowerText(int ps) {
    const std::string format = DisplayPowerText("%d hp");
    char text[32];
    std::snprintf(text, sizeof text, format.c_str(), DisplayPower(ps));
    return text;
}

// "+12 to +49 hp, +20 to +60 Nm": from fitting the part to a perfect map, each against the same car without it. True = it can gain.
std::pair<std::string, bool> GainText(const PartsShop::Part& p) {
    if (!p.gain) return {};
    const auto range = [](int a, int b, const char* unit) {
        const auto [low, high] = std::minmax(a, b);
        char text[48];
        if (low == high) std::snprintf(text, sizeof text, "%+d %s", low, unit);
        else std::snprintf(text, sizeof text, "%+d to %+d %s", low, high, unit);
        return std::string(text);
    };
    const auto &g = *p.gain;
    const int hp = DisplayPower(g.fitted.ps) - DisplayPower(g.now.ps), nm = DisplayTorque(g.fitted.nm) - DisplayTorque(g.now.nm);
    const int hpTuned = g.tunable ? DisplayPower(g.tuned.ps) - DisplayPower(g.nowTuned.ps) : hp, nmTuned = g.tunable ? DisplayTorque(g.tuned.nm) - DisplayTorque(g.nowTuned.nm) : nm;
    if (!hp && !nm && !hpTuned && !nmTuned) return {};
    return {range(hp, hpTuned, PowerWord()) + ", " + range(nm, nmTuned, TorqueWord()), std::max(hp, hpTuned) > 0 || std::max(nm, nmTuned) > 0};
}

bool NeedsDyno(int tuneKind) { // parts whose full gain comes with a map
    switch (tuneKind) {
    case career::kTuneComputer: case career::kTuneNaTune: case career::kTuneMuffler: case career::kTuneTurbo: case career::kTunePortPolish:
    case career::kTuneEngineBalance: case career::kTuneIntercooler: return true;
    default: return false;
    }
}

bool IsEnginePart(int kind) { return kind < 0x32 && (NeedsDyno(career::PartTuneStage(kind).kind) || career::PartTuneStage(kind).kind == career::kTuneDisplacement); }

constexpr int kKit = 0x40; // + 0 the stock body, + 1..4 the bodies of the racing modification (one purchase, part 0x22)
bool IsKit(int kind) { return kind >= kKit && kind <= kKit + 4; }

constexpr int kBoostGauge = 0x60, kMixtureGauge = 0x61; // no parts of the disc (gt2formats/gauge_parts.h)
bool IsGauge(int kind) { return kind == kBoostGauge || kind == kMixtureGauge; }
uint8_t GaugeBit(int kind) { return kind == kBoostGauge ? gauges::kBoost : gauges::kMixture; }
int GaugePrice(int kind) { return kind == kBoostGauge ? 250 : 300; }

constexpr int kController = 0x62; // the boost controller (gt2formats/fuel_parts.h)
constexpr int kScrew = 0x63; // the manual one, for a turbo without an ECU (gt2formats/backyard_mods.h: ScrewFitted)
bool SellsScrew(const dyno::Parts& p) { return p.Turbo() && (p.carburettor || p.pump); }
constexpr int kWeldedDiff = 0x64, kSteeringKit = 0x65; // no parts of the disc (gt2formats/drift_parts.h), for rear-driven cars
constexpr int kExtra = 0x78; // + extras::Part: the cone filter, the throttle body, the timing kit, the water pump (gt2formats/engine_extras.h)
bool IsExtra(int kind) { return kind >= kExtra && kind < kExtra + extras::kParts; }
int ExtraOf(int kind) { return kind - kExtra; }
bool IsIntake(int kind) { return kind == kExtra + extras::kFilter || kind == kExtra + extras::kThrottle; }
int ExtraPrice(int kind, uint32_t carPrice) { static constexpr int kPrice[] = {180, 420, 650, 280}; return prices::ForCar(kPrice[ExtraOf(kind)], carPrice); }
const MenuPages::PartText& ExtraText(int kind, const dyno::Parts& p, std::string_view carName) {
    static const MenuPages::PartText kCone = {"Cone Filter, Cold Air Intake", "A cone filter that breathes cold air from behind the front bumper. A few horsepower, most of them at high revs.", "conefilter"};
    static const MenuPages::PartText kConeTuned = {"Cone Filter, Cold Air Intake", "A cone filter that breathes cold air from behind the front bumper. A small gain: the tuned engine on this car breathes well already.", "conefilter"};
    static const MenuPages::PartText kBody = {"Big Bore Throttle Body", "More air with the throttle wide open. A small gain at high revs, and a hair less below 2500 rpm. Best together with sharp cams.", "throttlebody"};
    static const MenuPages::PartText kBelt = {"Kevlar Timing Belt Kit", "A reinforced belt with a new tensioner and idlers. No more power, but the engine wears slower, most of all at high revs.", "timingkit"};
    static const MenuPages::PartText kChain = {"Double-Row Timing Chain Kit", "A stronger chain with new guides and a tensioner. No more power, but the engine wears slower, most of all at high revs.", "timingchain"};
    static const MenuPages::PartText kEither = {"Performance Timing Kit", "A stronger timing drive with a new tensioner. No more power, but the engine wears slower, most of all at high revs.", "timingkit"};
    static const MenuPages::PartText kWater = {"Uprated Water Pump", "Moves more coolant. The engine stays cooler when you keep your foot down, and it wears a little slower. No more power.", "waterpump"};
    static const MenuPages::PartText kWaterTurbo = {"Uprated Water Pump", "Moves more coolant. A turbo makes a lot of heat: the engine stays cooler when you keep your foot down, and both wear slower. No more power.", "waterpump"};
    switch (ExtraOf(kind)) {
    case extras::kFilter: return p.cams ? kConeTuned : kCone;
    case extras::kThrottle: return kBody;
    case extras::kTiming: { const auto drive = extras::DriveOf(carName); return drive == extras::Drive::kBelt ? kBelt : drive == extras::Drive::kChain ? kChain : kEither; }
    default: return p.Turbo() ? kWaterTurbo : kWater;
    }
}
// Parts of the NA tunes and of the cylinder head that are only an intake: they stand with the intake. With cams in the same box they stay with the engine.
bool HasWord(const std::string& s, std::initializer_list<const char*> words) { for (const char* w : words) if (s.find(w) != std::string::npos) return true; return false; }
bool OnlyIntake(int kind, const MenuPages::PartText& t) { return ((kind >= 0x1D && kind <= 0x1F) || kind == 0x20) && HasWord(t.name, {"Throttle", "Airbox", "Intake", "Filter", "Induction", "Cold Air"}) && !HasWord(t.name, {"Cam", "Ported", "Compression", "Injector"}) && !HasWord(t.text, {"cams"}); }
constexpr int kHydro = 0x66; // the hydraulic handbrake, for every car (drift_parts.h)
constexpr int kLockout = 0x6C; // the downshift lockout, for a gearbox with a clutch pedal (gt2formats/shift_lockout.h)
constexpr int kManual = 0x6D; // the manual conversion, for an automatic (gt2formats/manual_swap.h)
bool IsGearbox(int kind) { return kind >= 13 && kind <= 15; } // the disc's: manuals all three
constexpr int kAbs = 0x67; // the anti-lock brakes, for a car made without them (gt2formats/abs_parts.h)
bool SellsAbs(const career::GarageCar& car) { return !abs::Factory(car.carId) && !abs::InController(car.carId); }
bool IsDrift(int kind) { return kind == kWeldedDiff || kind == kSteeringKit; }
bool SellsDrift(const career::GarageCar& car) { const int drive = car.weightDrive >> 13; return drive != 1 && drive != 2; } // neither front nor four-wheel drive
// The gauges and the drift parts: two bits of the same byte each, and they come off again.
bool IsDifferential(int kind) { return kind >= 0x15 && kind <= 0x18; } // a welded one takes its place
bool IsFlagPart(int kind) { return IsExtra(kind) || IsGauge(kind) || IsDrift(kind) || kind == kController || kind == kScrew || kind == kHydro || kind == kAbs || kind == kLockout || kind == kManual; }
uint8_t FlagBit(int kind) { return IsGauge(kind) ? GaugeBit(kind) : kind == kWeldedDiff ? drift::kWelded : drift::kAngleKit; }
int FlagPrice(int kind, uint32_t carPrice) { return IsExtra(kind) ? ExtraPrice(kind, carPrice) : kind == kController ? 450 : kind == kScrew ? 75 : kind == kHydro ? 200 : kind == kAbs ? prices::ForCar(900, carPrice) : kind == kManual ? prices::ForCar(1800, carPrice) : kind == kLockout ? prices::ForCar(450, carPrice) : IsGauge(kind) ? GaugePrice(kind) : prices::ForCar(kind == kWeldedDiff ? 250 : 1900, carPrice); }

constexpr int kRoadTyres = 0x6A; // the ones the car came on (gt2formats/chassis_wear.h): no part of the disc, always there
bool IsTyre(int kind) { return kind == kRoadTyres || (kind >= 0x27 && kind <= 0x2D); }
int TyreStage(int kind) { return kind == kRoadTyres ? 0 : kind - 0x26; }
constexpr double kUsedTyre = .05; // from here on the shop sells another set of the ones on the car
constexpr int kFrontWidth = 0x68, kRearWidth = 0x69; // the size of the tyres on the car (gt2formats/tyre_width.h)
bool IsWidth(int kind) { return kind == kFrontWidth || kind == kRearWidth; }
int AxleOf(int kind) { return kind - kFrontWidth; }
int WidthPrice(int steps, uint32_t carPrice) { return steps ? prices::ForCar(300 + 60 * std::max(steps, 0), carPrice) : 0; } // a pair of rims and tyres

// No parts of the disc either (gt2formats/fuel_parts.h): the group's number + the stage.
constexpr int kFuelPart = 0x70, kIgnitionPart = 0x74;
bool IsFuel(int kind) { return kind == kFuelPart + 1 || kind == kFuelPart + 2 || kind == kIgnitionPart + 1 || kind == kIgnitionPart + 2; }
int FuelGroup(int kind) { return kind < kIgnitionPart ? fuel::kFuel : fuel::kIgnition; }
int FuelStage(int kind) { return kind & 3; }
int FuelPrice(int kind, uint32_t carPrice, const dyno::Parts& p) { return prices::ForCar(kind == kFuelPart + 1 ? p.carburettor && !p.diesel && !p.Turbo() ? 250 : 1200 : kind == kFuelPart + 2 ? 2200 : kind == kIgnitionPart + 1 ? p.diesel ? 200 : 300 : p.carburettor && !p.Turbo() ? 600 : 1800, carPrice); }
bool SellsFuel(int kind, const dyno::Parts& p) { // every engine has both groups; twin pumps are for carburettors under boost, one set of glow plugs for a diesel
    return FuelStage(kind) == 1 || (FuelGroup(kind) == fuel::kIgnition ? !p.diesel : !p.carburettor || p.diesel || p.Turbo());
}
const MenuPages::PartText& FuelText(int kind, const dyno::Parts& p) {
    static const MenuPages::PartText kInjectors[] = {
        {"Palbro 255 Pump, 440 cc Injectors", "The stock injectors run short with a big turbo. This set feeds every turbo kit for this car.", "fuel-injectors"},
        {"Palbro 450 Pump, 1000 cc Injectors", "Fuel to spare for the biggest turbo. A small one gains no more than with the smaller set.", "fuel-injectors"}};
    static const MenuPages::PartText kDiesel[] = {
        {"Bigger Nozzles, Uprated Fuel Pump", "The stock nozzles and pump run short with a big turbo. This set feeds every turbo kit for this car.", "fuel-injectors"},
        {"Race Nozzles, Twin Fuel Pumps", "Fuel to spare for the biggest turbo. A small one gains no more than with the smaller set.", "fuel-injectors"}};
    static const MenuPages::PartText kCarburettor[] = {
        {"Faucet Red Top Pump, Filter Ring", "An electric pump and a regulator keep the float bowls full under boost.", "fuel-pump"},
        {"Twin Faucet Pumps, Filter Ring", "Fuel to spare for the biggest turbo. A small one gains no more than with the smaller set.", "fuel-pump"}};
    static const MenuPages::PartText kFacet = {"Faucet Pump, Filter Ring Regulator", "Steady fuel for any carburettor. No more power, but the filter keeps the jets clean twice as long.", "fuel-pump"};
    static const MenuPages::PartText kGlow = {"Borshch Glow Plugs, Relay", "Easy cold starts. No more power, but the engine wears a little slower.", "ignition-plugs"};
    static const MenuPages::PartText kMsdNa = {"MSG Ignition Box, Blister Coil", "A stronger spark that lasts: this coil wears much slower than the stock one. The colder plugs come with it.", "ignition-box"};
    static const MenuPages::PartText kPlugs = {"NGO Iridium Plugs, One Step Colder", "The engine knocks later, so the dyno can add some ignition.", "ignition-plugs"};
    static const MenuPages::PartText kLumenition = {"Lumenation Ignition, Colder Plugs", "No points to wear out, and the engine knocks later. Set the distributor on the dyno to use it.", "ignition-plugs"};
    static const MenuPages::PartText kCoils = {"High-Output Coil Packs, Colder Plugs", "A full spark at any boost. The stock coils start to misfire above 1.2 bar. The colder plugs come with them.", "coilpacks"};
    static const MenuPages::PartText kMsd = {"MSG Ignition Box, Blister Coil", "A full spark at any boost. The stock coil starts to misfire above 1.2 bar. The colder plugs come with it.", "ignition-box"};
    if (p.diesel && FuelGroup(kind) == fuel::kIgnition) return kGlow;
    if (p.carburettor && !p.diesel && !p.Turbo() && FuelGroup(kind) == fuel::kFuel && FuelStage(kind) == 1) return kFacet;
    if (p.carburettor && !p.Turbo() && FuelGroup(kind) == fuel::kIgnition && FuelStage(kind) == 2) return kMsdNa;
    if (FuelGroup(kind) == fuel::kIgnition) return FuelStage(kind) == 1 ? p.carburettor ? kLumenition : kPlugs : p.carburettor ? kMsd : kCoils;
    return (p.diesel ? kDiesel : p.carburettor ? kCarburettor : kInjectors)[FuelStage(kind) - 1];
}

struct GroupKinds { const char* name; std::vector<int> kinds; };
const std::vector<GroupKinds>& AllGroups() {
    static const std::vector<GroupKinds> groups = {
        {"Intake", {kExtra + extras::kFilter, kExtra + extras::kThrottle, 0x1D, 0x1E, 0x1F, 0x20}}, {"Engine", {7, 8, 9, 0x20, kExtra + extras::kTiming, kExtra + extras::kPump}}, {"Turbo", {0x2E, 0x2F, 0x30, 0x31}}, {"Intercooler", {0x10, 0x11}}, {"Cams, NA tune", {0x1D, 0x1E, 0x1F}},
        {"Exhaust", {0x1A, 0x1B, 0x1C}}, {"Fuel", {kFuelPart + 1, kFuelPart + 2}}, {"Ignition", {kIgnitionPart + 1, kIgnitionPart + 2}}, {"Electronics", {6, kScrew, kController, kBoostGauge, kMixtureGauge, 0x26, 0, 0x19}}, {"Clutch, flywheel", {3, 4, 5, 10, 11, 12}}, {"Gearbox", {kManual, 13, 14, 15, kLockout, 0x21}},
        {"Differential", {0x15, 0x16, 0x17, 0x18, kWeldedDiff}}, {"Suspension", {0x23, 0x24, 0x25, kSteeringKit}}, {"Brakes", {1, 2, kAbs, kHydro}},
        {"Tyres", {kRoadTyres, 0x27, 0x28, 0x29, 0x2A, 0x2B, 0x2C, 0x2D}}, {"Tyre width", {kFrontWidth, kRearWidth}}, {"Weight", {0x12, 0x13, 0x14}},
        {"Body kits", {kKit, kKit + 1, kKit + 2, kKit + 3, kKit + 4}}};
    return groups;
}

// The names of a car without its own part list.
const std::map<int, MenuPages::PartText>& CommonTexts() {
    static const std::map<int, MenuPages::PartText> texts = {
        {0, {"Stability Control", "Brakes single wheels to keep the car in line.", "abs"}},
        {1, {"Sports Brakes", "Bigger rotors and harder pads. Shorter stops.", "brakes"}},
        {2, {"Brake Balance Controller", "Lets you set front and rear brakes separately.", "abs"}},
        {3, {"Sports Clutch", "Quicker shifts. Holds more torque than the stock one.", "clutch"}},
        {4, {"Twin-Plate Clutch", "Lighter, much quicker shifts. For a tuned engine.", "clutch"}},
        {5, {"Triple-Plate Clutch", "The quickest shifts. Holds the most torque.", "clutch"}},
        {6, {"Sports ECU", "Opens the fuel, ignition and boost maps on the dyno.", "ecu"}},
        {7, {"Bore and Stroke Kit", "More displacement, more torque everywhere.", "pistons"}},
        {8, {"Stroker Crank Kit", "The biggest displacement this block can take.", "pistons"}},
        {9, {"Forged Internals", "Forged pistons and rods on a balanced crank. Revs more freely and takes big boost.", "pistons"}},
        {10, {"Sports Flywheel", "A little lighter than stock.", "flywheel"}},
        {11, {"Semi-Racing Flywheel", "The engine revs up faster.", "flywheel"}},
        {12, {"Racing Flywheel", "The lightest one. Very sharp throttle response.", "flywheel"}},
        {13, {"Close-Ratio Gear Set", "Shorter steps between the gears.", "gears"}},
        {14, {"Super Close-Ratio Gear Set", "The shortest steps. The final drive can be set.", "gears"}},
        {15, {"Full Custom Gearbox", "Every ratio can be set.", "sequential"}},
        {0x10, {"Sports Intercooler", "Cooler air for the turbo, more power.", "intercooler"}},
        {0x11, {"Racing Intercooler", "The biggest core. For big boost.", "intercooler"}},
        {0x12, {"Weight Reduction, Stage 1", "Rear seats, carpets and sound deadening out.", "stripped"}},
        {0x13, {"Weight Reduction, Stage 2", "Lighter panels and windows.", "carbon"}},
        {0x14, {"Weight Reduction, Stage 3", "A bare shell with a roll cage.", "cage"}},
        {0x15, {"1-Way Differential", "Locks on power only.", "diff"}},
        {0x16, {"2-Way Differential", "Locks on power and off the throttle.", "diff"}},
        {0x17, {"1.5-Way Differential", "Locks less off the throttle.", "diff"}},
        {0x18, {"Full Custom Differential", "Preload and both ramps can be set.", "diff"}},
        {0x19, {"Active Yaw Control", "Moves torque between the rear wheels in corners.", "diff"}},
        {0x1A, {"Sports Exhaust", "A freer back box. More sound, a little power.", "silencer"}},
        {0x1B, {"Headers, Semi-Racing Exhaust", "A tubular manifold in place of the cast one, and a wider pipe behind it.", "headers"}},
        {0x1C, {"Long Headers, Racing Exhaust", "Headers to tailpipe. The most flow.", "exhaust"}},
        {0x1D, {"NA Tune, Stage 1", "Mild cams and a tuned head. A little less at low revs.", "cams"}},
        {0x1E, {"NA Tune, Stage 2", "Sharper cams. More at the top, less at low revs.", "cams"}},
        {0x1F, {"NA Tune, Stage 3", "Throttle bodies and race cams. All at the top, weak at low revs.", "itb"}},
        {0x20, {"Ported Cylinder Head", "Better flow at high revs.", "head"}},
        {0x21, {"Carbon Driveshaft", "Less rotating mass.", "driveshaft"}},
        {0x23, {"Sports Suspension", "Lower and stiffer springs.", "springs"}},
        {0x24, {"Semi-Racing Suspension", "Ride height and damping can be set.", "coilovers"}},
        {0x25, {"Racing Suspension", "Everything can be set.", "coilovers"}},
        {0x26, {"Traction Control", "Stops wheelspin out of slow corners.", "abs"}},
        {kRoadTyres, {"Road Tyres", "What the car came on. The least grip of all, but cheap, and they last the longest.", "tyre-road"}},
        {0x27, {"Sports Tyres", "Road tyres with a softer compound.", "tyre-sport"}},
        {0x28, {"Racing Slicks, Hard", "The least grip of the slicks, but they last.", "tyre-slick"}},
        {0x29, {"Racing Slicks, Medium", "Between grip and wear.", "tyre-slick"}},
        {0x2A, {"Racing Slicks, Soft", "More grip, faster wear.", "tyre-slick"}},
        {0x2B, {"Racing Slicks, Super Soft", "The most grip. They do not last long.", "tyre-slick"}},
        {0x2C, {"Simulation Tyres", "The grip of a real road tyre. The car slides like in life.", "tyre-road"}},
        {0x2D, {"Dirt Tyres", "Needed for the dirt races.", "tyre-dirt"}},
        {0x2E, {"Turbo Kit, Stage 1", "Low boost with quick response.", "turbo"}},
        {0x2F, {"Turbo Kit, Stage 2", "More boost for the middle and top.", "turbo"}},
        {0x30, {"Turbo Kit, Stage 3", "A big turbo. Expect some lag.", "turbo"}},
        {0x31, {"Turbo Kit, Stage 4", "The biggest turbo. All of its power is at the top.", "turbo"}},
        {kWeldedDiff, {"Welded Differential", "Both rear wheels always turn together. Easy to slide, stubborn in slow corners. Replaces the differential on the car.", "diff"}},
        {kSteeringKit, {"Steering Angle Kit", "New knuckles and arms, 60 degrees of lock. Catches slides that end in a spin on the stock steering.", "steering-kit"}},
        {kHydro, {"Milwood Hydraulic Handbrake", "A tall lever with a cylinder of its own on the rear brakes. One pull locks the rear wheels and throws the tail out.", "hydro-handbrake"}},
        {kAbs, {"Tevez ABS Kit", "This car left the factory without ABS: hold the brake pedal to the floor and the wheels lock. With this kit they keep turning.", "abs"}},
        {kManual, {"Manual Conversion", "The automatic comes out. A manual gearbox goes in, with a clutch, a third pedal and a lever: from now on you change gear. The ratios stay as they are. The other gearboxes need this first.", "manualswap"}},
        {kLockout, {"NoShift Downshift Lockout", "A solenoid on the shifter watches the revs. A lower gear that would take the engine over its limit does not go in, and neither does reverse on the move. No more money shifts.", "sequential"}},
        {kScrew, {"Manual Boost Controller", "No ECU on this engine: the spring of the wastegate holds the boost. This valve in its hose lets you set the boost on the dyno.", "manual-boost-controller"}},
        {kController, {"Greedy Profet Boost Controller", "No longer sold. On an engine without an ECU it sets the boost on the dyno. With an ECU the map does that, and the D-pad picks the map.", "boost-controller"}},
        {kFrontWidth, {"Front Tyre Width", "Wider holds more and turns in better. It is heavier and drags more.", "tyre-sport"}},
        {kRearWidth, {"Rear Tyre Width", "Wider puts more power down. Much wider than the front, the car pushes wide in corners.", "tyre-sport"}},
        {kBoostGauge, {"Digital Boost Gauge", "Shows boost in figures and LEDs. Replaces the stock dial in races.", "gauge-boost"}},
        {kMixtureGauge, {"Wideband AFR Gauge", "Reads the mixture from the exhaust. Green is safe. Replaces the stock dial in races.", "gauge-afr"}}};
    return texts;
}

int Wrapped(Canvas& c, const font::Font& f, int x, int y, int width, std::string_view s, uint32_t colour) { // returns the y below
    s = gt2::lang::Tr(s);
    while (!s.empty()) {
        size_t end = s.size();
        while (end != std::string_view::npos && end > 0 && Canvas::Width(f, s.substr(0, end)) > width) end = s.rfind(' ', end - 1);
        if (end == std::string_view::npos || end == 0) end = s.size();
        c.Text(f, x, y, s.substr(0, end), colour);
        s.remove_prefix(std::min(s.size(), end + 1));
        y += f.height + 4;
    }
    return y;
}

void Paint(Canvas& c, const PartPicture& p, int x0, int y0, int w, int h) {
    if (p.width < 2 || p.height < 2) return;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            const double u = std::clamp((x + .5) * p.width / w - .5, 0.0, p.width - 1.001), v = std::clamp((y + .5) * p.height / h - .5, 0.0, p.height - 1.001);
            const size_t at = size_t(v) * size_t(p.width) + size_t(u);
            const double fu = u - int(u), fv = v - int(v);
            c.px[size_t(y0 + y) * Canvas::W + size_t(x0 + x)] = Mix(Mix(p.px[at], p.px[at + 1], fu), Mix(p.px[at + size_t(p.width)], p.px[at + size_t(p.width) + 1], fu), fv);
        }
}
// ---- the look of the list: the department's photograph, glass panels on it
int DepartmentOf(int kind) { // whose photograph (tuning_pages.h)
    if (IsKit(kind) || kind == 0 || kind == 0x22 || kind == 0x19 || kind == 0x26 || (kind >= 0x12 && kind <= 0x14)) return 7;
    if (kind == kHydro || kind == kAbs) return 1;
    if (kind == kLockout || kind == kManual) return 3;
    if (IsDrift(kind)) return kind == kWeldedDiff ? 3 : 5;
    if (IsWidth(kind) || kind == kRoadTyres) return 6;
    if (IsGauge(kind) || kind >= kFuelPart) return 2;
    if (kind >= 0x27 && kind <= 0x2D) return 6;
    switch (career::PartTuneStage(kind).kind) {
    case career::kTuneMuffler: return 0;
    case career::kTuneBrakes: case career::kTuneBrakeController: return 1;
    case career::kTuneClutch: case career::kTuneFlywheel: case career::kTuneGearbox: case career::kTuneLsd: case career::kTunePropellerShaft: return 3;
    case career::kTuneTurbo: return 4;
    case career::kTuneIntercooler: return tuning_page::kIntercoolers;
    case career::kTuneSuspension: return 5;
    default: return 2;
    }
}

void Backdrop(Canvas& c, int department) { // paler than on the menu's page: text stands on it
    const auto& photo = tuning_page::Photograph(department, Canvas::W, Canvas::H);
    for (int y = 0; y < Canvas::H; y++) {
        const double shade = .2 * std::clamp((y - 30) / 90.0, 0.0, 1.0) * std::clamp((700 - y) / 60.0, 0.0, 1.0);
        for (int x = 0; x < Canvas::W; x++) c.px[size_t(y) * Canvas::W + size_t(x)] = Mix(kBack, photo[size_t(y) * Canvas::W + size_t(x)], shade);
    }
}

// A white plate on the photograph; `lit` = the chosen one, yellow with a hard shadow.
void Glass(Canvas& c, int x, int y, int w, int h, double r, bool lit) {
    if (lit) c.Round(x + 4, y + 4, w, h, r, kText);
    c.Round(x, y, w, h, r, kText), c.Round(x + (lit ? 3 : 2), y + (lit ? 3 : 2), w - (lit ? 6 : 4), h - (lit ? 6 : 4), std::max(1.0, r - 2), lit ? kCell : kPanel);
}

// The part's picture in a frame of the shops' tiles, its corners rounded.
void Framed(Canvas& c, const PartPicture& p, int x, int y, int w, int h) {
    constexpr double r = 16;
    std::vector<uint32_t> under;
    for (int j = 0; j < h; j++) under.insert(under.end(), c.px.begin() + ptrdiff_t(y + j) * Canvas::W + x, c.px.begin() + ptrdiff_t(y + j) * Canvas::W + x + w);
    c.Box(x, y, w, h, Raw(6));
    const int fit = std::min(w, p.height > 1 ? h * p.width / p.height : w); // in its own proportions
    Paint(c, p, x + (w - fit) / 2, y, fit, h);
    if (fit < w && p.width > 1) // its edges run out into the dark
        for (int j = 0; j < h; j++)
            for (int side = 0; side < 2; side++) {
                const int room = (w - fit) / 2, from = side ? x + room + fit - 1 : x + room;
                const uint32_t edge = c.px[size_t(y + j) * Canvas::W + size_t(from)];
                for (int i = 1; i <= room; i++) c.px[size_t(y + j) * Canvas::W + size_t(side ? std::min(from + i, x + w - 1) : from - i)] = Mix(edge, Raw(6), double(i) / room);
            }
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
            const double dx = std::max({r - (i + .5), i + .5 - (w - r), 0.0}), dy = std::max({r - (j + .5), j + .5 - (h - r), 0.0});
            if (dx > 0 && dy > 0) c.Blend(x + i, y + j, under[size_t(j) * size_t(w) + size_t(i)], std::clamp(std::hypot(dx, dy) - r + .5, 0.0, 1.0));
        }
    c.Round(x, y, w, h, r, kText, 3);
}
} // namespace

std::string CommonPartName(int kind) {
    const auto found = CommonTexts().find(kind);
    return found == CommonTexts().end() ? "Racing Body" : found->second.name;
}

PartsShop::PartsShop(career::GarageBlock& garage, int slot, int kind, const career::CareerData& data, const MenuPages& names, std::string carName, Pictures pictures, Grip grip)
    : garage_(garage), slot_(slot), data_(data), names_(names), carName_(std::move(carName)), pictures_(std::move(pictures)), grip_(std::move(grip)), sheet_(std::make_unique<career::TuneSheet>()) {
    const uint32_t car = career::GarageCarAt(garage_, slot_).carId;
    // A car that comes with an open ECU needs no second one; who bought it before keeps it.
    const auto ownEcu = [&](int k) { return k == 6 && !career::PartOwned(career::GarageCarAt(garage_, slot_), k) && DynoPartsOf(data_.tables, career::GarageCarAt(garage_, slot_).config).openEcu; };
    department_ = DepartmentOf(kind == kAll ? 6 : kind);
    if (kind == kAll) {
        title_ = "Tuning Shop";
        for (const auto& g : AllGroups()) {
            Group group{g.name, {}};
            for (int k : g.kinds) {
                const bool intake = std::string_view(g.name) == "Intake";
                if (const auto* text = !IsExtra(k) && k >= 0x1D && k <= 0x20 ? TextOf(k) : nullptr; text && OnlyIntake(k, *text) != intake) continue;
                if (IsExtra(k) ? !SellsExtra(k) : IsFuel(k) ? !SellsFuel(k, DynoPartsOf(data_.tables, career::GarageCarAt(garage_, slot_).config))
                    : k == kScrew ? !SellsScrew(DynoPartsOf(data_.tables, career::GarageCarAt(garage_, slot_).config))
                    : k == kController ? !fuel::ControllerOwned(career::GarageCarAt(garage_, slot_).config) // not sold any more, see dyno::Mode
                    : IsGauge(k) ? k != kMixtureGauge && !DynoPartsOf(data_.tables, career::GarageCarAt(garage_, slot_).config).Turbo()
                    : IsDrift(k) ? !SellsDrift(career::GarageCarAt(garage_, slot_))
                    : k == kAbs ? !SellsAbs(career::GarageCarAt(garage_, slot_))
                    : k == kManual ? !SellsManual()
                    : k == kLockout ? !SellsLockout()
                    : IsWidth(k) || k == kHydro ? false
                    : k == kRoadTyres ? career::PartRow(data_.tables, 0x27, car) < 0
                    : IsKit(k) ? !names_.PartTextOf(car, k) || (k > kKit && career::RacingModifyStageRow(data_.tables, car, uint8_t(k - kKit)) < 0) : career::PartRow(data_.tables, k, car) < 0) continue;
                if (ownEcu(k)) continue;
                Part p;
                p.kind = k, p.text = TextOf(k);
                if (p.text) group.parts.push_back(p);
            }
            if (!group.parts.empty()) groups_.push_back(std::move(group));
        }
        if (!groups_.empty()) parts_ = groups_[0].parts;
        Refresh();
        return;
    }
    if (IsExtra(kind)) {
        title_ = kind == kExtra ? "Intake" : kind == kExtra + extras::kTiming ? "Timing kit" : "Water pump";
        none_ = kind == kExtra + extras::kTiming ? "A rotary engine has no camshafts and no timing drive." : "This engine is cooled by air. There is no water to pump.";
        const auto add = [&](int k) {
            Part p;
            p.kind = k, p.text = TextOf(k);
            parts_.push_back(p);
        };
        for (int k : {kExtra + extras::kFilter, kExtra + extras::kThrottle, kExtra + extras::kTiming, kExtra + extras::kPump})
            if (SellsExtra(k) && (kind == kExtra ? IsIntake(k) : k == kind)) add(k);
        if (kind == kExtra)
            for (int k = 0x1D; k <= 0x20; k++)
                if (const auto* text = TextOf(k); text && career::PartRow(data_.tables, k, car) >= 0 && OnlyIntake(k, *text)) add(k);
        Refresh();
        return;
    }
    if (IsGauge(kind)) {
        title_ = "Electronics"; // the ECU, the boost controller, the gauges, the traction, stability and yaw control
        const bool turbo = DynoPartsOf(data_.tables, career::GarageCarAt(garage_, slot_).config).Turbo();
        for (int k : {6, kScrew, kController, kBoostGauge, kMixtureGauge, 0x26, 0, 0x19}) {
            if (k == kScrew ? !SellsScrew(DynoPartsOf(data_.tables, career::GarageCarAt(garage_, slot_).config)) : k == kController ? !fuel::ControllerOwned(career::GarageCarAt(garage_, slot_).config) : IsFlagPart(k) ? k != kMixtureGauge && !turbo : career::PartRow(data_.tables, k, car) < 0 || ownEcu(k)) continue;
            Part p;
            p.kind = k, p.text = TextOf(k);
            parts_.push_back(p);
        }
        Refresh();
        return;
    }
    if (kind == kFuelPart || kind == kIgnitionPart) {
        title_ = kind == kFuelPart ? "Fuel" : "Ignition";
        const auto fitted = DynoPartsOf(data_.tables, career::GarageCarAt(garage_, slot_).config);
        if (kind == kFuelPart) none_ = "This car has no engine that burns fuel.";
        else none_ = "This car has no engine that burns fuel.";
        for (int k = kind + 1; k <= kind + fuel::kStages; k++) {
            if (!IsFuel(k) || !SellsFuel(k, fitted)) continue;
            Part p;
            p.kind = k, p.text = TextOf(k);
            parts_.push_back(p);
        }
        Refresh();
        return;
    }
    if (kind == 0x22) { // the bodies of our own cars
        title_ = "Body Kits";
        for (int k = kKit; k < kKit + 8; k++)
            if (const auto* text = names_.PartTextOf(car, k); text && (k == kKit || career::RacingModifyStageRow(data_.tables, car, uint8_t(k - kKit)) >= 0)) {
                Part p;
                p.kind = k, p.text = text;
                parts_.push_back(p);
            }
        Refresh();
        return;
    }
    const int family = career::PartTuneStage(kind).kind;
    // Every sign of a department has parts of its own. The tyres share the suspension's number, and both have a sign "For professionals":
    // the slicks are one page, each other tyre is one, and so is the racing suspension. The driving aids are a page too.
    const auto shelf = [](int k) { return !k || k == 0x19 || k == 0x26 ? 3 : k >= 0x28 && k <= 0x2B ? 0x28 : k == 0x25 || (k >= 0x27 && k <= 0x2D) ? k : 0; };
    if (ownEcu(kind)) none_ = "This car already has an aftermarket ECU. Tune it on the dyno.";
    title_ = !shelf(kind) ? TitleOf(family) : shelf(kind) == 3 ? "DRIVING AIDS" : kind == 0x27 ? "SPORTS TYRES" : kind == 0x2C || kind == 0x25 ? "FOR PROFESSIONALS" : kind == 0x2D ? "DIRT TYRES" : "RACING SLICKS";
    for (int k = 0; k < 0x32; k++) {
        if (shelf(k) != shelf(kind) || (!shelf(k) && career::PartTuneStage(k).kind != family) || career::PartRow(data_.tables, k, car) < 0 || ownEcu(k)) continue;
        const auto* text = TextOf(k);
        if (!text) continue;
        if (OnlyIntake(k, *text)) { none_ = "The intake parts for this car are in Intake."; continue; }
        if (k == kind) selected_ = int(parts_.size());
        Part p;
        p.kind = k, p.text = text;
        parts_.push_back(p);
    }
    if (shelf(kind) == 0x27) {
        Part p;
        p.kind = kRoadTyres, p.text = TextOf(kRoadTyres);
        parts_.insert(parts_.begin(), p), selected_++;
    }
    if (shelf(kind) >= 0x27) // the tyres
        for (int k : {kFrontWidth, kRearWidth}) {
            Part p;
            p.kind = k, p.text = TextOf(k), p.size = tyres::Steps(career::GarageCarAt(garage_, slot_).config, AxleOf(k));
            parts_.push_back(p);
        }
    if (family == career::kTuneGearbox && !shelf(kind) && SellsManual()) {
        Part p;
        p.kind = kManual, p.text = TextOf(kManual);
        parts_.insert(parts_.begin(), p);
        selected_ = NeedsManual(kind) ? 0 : selected_ + 1;
    }
    if (family == career::kTuneGearbox && !shelf(kind) && SellsLockout()) {
        Part p;
        p.kind = kLockout, p.text = TextOf(kLockout);
        parts_.push_back(p);
    }
    if (family == career::kTuneBrakes && SellsAbs(career::GarageCarAt(garage_, slot_))) {
        Part p;
        p.kind = kAbs, p.text = TextOf(kAbs);
        parts_.push_back(p);
    }
    if (const int own = family == career::kTuneLsd && !shelf(kind) ? kWeldedDiff : kind == 0x25 ? kSteeringKit : family == career::kTuneBrakes ? kHydro : 0;
        own && (own == kHydro || SellsDrift(career::GarageCarAt(garage_, slot_)))) {
        Part p;
        p.kind = own, p.text = TextOf(own);
        parts_.push_back(p);
    }
    Refresh();
}

// An automatic that has gears to change: a CVT and the two speeds of an old one shift by themselves whatever is in the tunnel.
bool PartsShop::SellsManual() const {
    const auto& car = career::GarageCarAt(garage_, slot_);
    if (!manual::Automatic(car.carId)) return false;
    const auto stock = CatalogueCarConfig(data_.tables, car.carId);
    return manual::Owned(car.config) || (stock && data_.tables.RowAs<GearboxRow>(kTableGearbox, stock->gearbox).gearCount >= 3);
}

bool PartsShop::SellsLockout() const { return lockout::Sells(career::GarageCarAt(garage_, slot_).carId) && (!manual::Automatic(career::GarageCarAt(garage_, slot_).carId) || SellsManual()); }

bool PartsShop::NeedsManual(int kind) const {
    const auto& car = career::GarageCarAt(garage_, slot_);
    return (IsGearbox(kind) || kind == kLockout) && manual::Automatic(car.carId) && SellsManual() && !manual::Converted(data_.tables, car.config);
}

bool PartsShop::SellsExtra(int kind) const {
    const auto& car = career::GarageCarAt(garage_, slot_);
    if (extras::Owned(car.config, ExtraOf(kind))) return true; // who has bought it keeps it
    const auto parts = DynoPartsOf(data_.tables, car.config);
    if (!extras::Sells(car.carId, PlainCarName(carName_), parts, ExtraOf(kind))) return false;
    if (kind == kExtra + extras::kFilter) // a filter of the car's own is on the shelf already
        for (int k = 0x1D; k <= 0x1F; k++)
            if (const auto* text = TextOf(k); text && career::PartRow(data_.tables, k, car.carId) >= 0 && OnlyIntake(k, *text) && HasWord(text->name, {"Airbox", "Filter", "Induction", "Cold Air"})) return false;
    if (kind == kExtra + extras::kThrottle) { // one per cylinder on the car already
        if (parts.ownThrottles) return false;
        for (int k = 0x1D; k <= 0x1F; k++)
            if (const auto* text = parts.cams && career::PartTuneStage(k).stage == sheet_->stage[career::kTuneNaTune] ? TextOf(k) : nullptr; text && HasWord(text->name, {"Throttle"})) return false;
    }
    return true;
}

double PartsShop::TyreWear() const {
    const auto now = career::history::ChassisOf(career::GarageCarAt(garage_, slot_));
    return now.old ? 1 : std::max(now.front, now.rear);
}

const MenuPages::PartText* PartsShop::TextOf(int kind) const {
    if (const auto* own = names_.PartTextOf(career::GarageCarAt(garage_, slot_).carId, kind)) return own; // for fuel parts: the sizes for this very engine
    if (IsFuel(kind)) return &FuelText(kind, DynoPartsOf(data_.tables, career::GarageCarAt(garage_, slot_).config));
    if (IsExtra(kind)) return &ExtraText(kind, DynoPartsOf(data_.tables, career::GarageCarAt(garage_, slot_).config), carName_);
    const auto found = CommonTexts().find(kind);
    return found == CommonTexts().end() ? nullptr : &found->second;
}

bool PartsShop::MoveGroup(int by) {
    const int n = int(groups_.size());
    if (n < 2) return false;
    group_ = ((group_ + by) % n + n) % n;
    parts_ = groups_[size_t(group_)].parts;
    for (Part& p : parts_) if (IsWidth(p.kind)) p.size = tyres::Steps(career::GarageCarAt(garage_, slot_).config, AxleOf(p.kind));
    Refresh(parts_);
    selected_ = 0, asked_ = bad_ = false, message_.clear();
    Gains();
    return true;
}

void PartsShop::Refresh() {
    auto& car = career::GarageCarAt(garage_, slot_);
    fuel::MarkSharpCams(car.config), career::MarkFuelApart(car, data_.tables), career::MarkManual(car, data_.tables), vtec::Mark(data_.tables, car.config); // a car that just came to the garage
    career::LoadCarSheet(*sheet_, car, data_.tables);
    Refresh(parts_);
    for (Group& g : groups_) Refresh(g.parts);
    std::vector<uint8_t> scratch(0x400, 0);
    const auto figures = career::SheetFigures(*sheet_, data_.tables, career::BuildScratch{scratch.data()});
    powerNow_ = figures.power, torqueNow_ = int(std::lround(figures.torque * .980665));
    Gains();
}

void PartsShop::Gains() {
    for (Part& p : parts_) {
        p.gain.reset();
        if (IsFuel(p.kind) && !p.fitted) {
            CarConfig after = sheet_->config;
            fuel::Fit(after, FuelGroup(p.kind), FuelStage(p.kind));
            p.gain = career::GainOf(career::GarageCarAt(garage_, slot_), sheet_->config, after, false, data_);
            continue;
        }
        if (IsIntake(p.kind) && !p.fitted) {
            p.gain = career::GainOf(career::GarageCarAt(garage_, slot_), sheet_->config, *With(p), false, data_);
            continue;
        }
        if (IsFlagPart(p.kind) || IsKit(p.kind) || IsWidth(p.kind) || p.fitted || !IsEnginePart(p.kind)) continue;
        p.gain = career::PartGainOf(career::GarageCarAt(garage_, slot_), *sheet_, p.kind, data_);
        if (p.dryPower = 0; NeedsFuel(p.kind)) p.dryPower = p.gain->tuned.ps, p.gain = career::GainOf(career::GarageCarAt(garage_, slot_), sheet_->config, *With(p), false, data_);
    }
}

// Only one of a family is on the car at a time, and each does more than the one before it: their order is their stage. Counted over what is
// sold for this car, also when a part stands in another group. 0 = fitted together with the others, or the only one; a differential and a tyre are a choice, no step.
int PartsShop::StageOf(int kind) const {
    const auto& car = career::GarageCarAt(garage_, slot_);
    int stage = 0, sold = 0;
    const auto count = [&](int k, bool sells) { if (sells) sold++, stage = k == kind ? sold : stage; };
    if (IsFuel(kind)) {
        const auto parts = DynoPartsOf(data_.tables, car.config);
        for (int k = kind - FuelStage(kind) + 1, i = 0; i < fuel::kStages; i++, k++) count(k, IsFuel(k) && (SellsFuel(k, parts) || fuel::Owned(car.config, FuelGroup(k), FuelStage(k))));
    } else if (kind >= 0 && kind < 0x32 && !IsTyre(kind) && !IsDifferential(kind) && kind != 0x19 && kind != 0x22) {
        const int family = career::PartTuneStage(kind).kind;
        for (int k = 0; k < 0x32; k++) count(k, !IsTyre(k) && career::PartTuneStage(k).kind == family && career::PartRow(data_.tables, k, car.carId) >= 0 && TextOf(k));
    }
    return sold > 1 ? stage : 0;
}

// Its name, with the stage before it unless the name says it already.
std::string PartsShop::StageTag(const Part& p) const {
    const std::string tag = p.stage ? "Stage " + std::to_string(p.stage) : "";
    return p.text->name.find("Stage ") != std::string::npos && p.text->name.find(tag) != std::string::npos ? "" : tag;
}

// The maker's own "Stage 2" in the name of our first stage would only confuse: it is left out when it is another number than ours.
std::string PartsShop::ShownName(const Part& p) const {
    std::string name(lang::Tr(p.text->name));
    size_t at = name.find("Stage ");
    if (!p.stage || StageTag(p).empty() || at == std::string::npos || at + 6 >= name.size() || !std::isdigit(static_cast<unsigned char>(name[at + 6]))) return name;
    size_t end = at + 6;
    while (end < name.size() && (std::isdigit(static_cast<unsigned char>(name[end])) || name[end] == '.')) end++;
    if (end < name.size() && name[end] == ' ') end++;
    else while (at && (name[at - 1] == ' ' || name[at - 1] == ',')) at--;
    return name.erase(at, end - at);
}

void PartsShop::Refresh(std::vector<Part>& parts) {
    const auto& car = career::GarageCarAt(garage_, slot_);
    for (Part& p : parts) {
        p.stage = StageOf(p.kind);
        if (IsWidth(p.kind)) {
            p.price = WidthPrice(p.size, uint32_t(career::ClassPrice(data_.tables, car.carId)));
            p.fitted = p.size == tyres::Steps(car.config, AxleOf(p.kind)), p.owned = p.fitted;
            continue;
        }
        if (IsFlagPart(p.kind)) {
            p.price = FlagPrice(p.kind, uint32_t(career::ClassPrice(data_.tables, car.carId)));
            if (p.kind == kScrew) p.owned = career::PartOwned(car, 0x37) || backyard::ScrewFitted(car.config), p.fitted = backyard::ScrewFitted(car.config);
            else if (p.kind == kController) p.owned = fuel::ControllerOwned(car.config), p.fitted = fuel::ControllerFitted(car.config);
            else if (IsExtra(p.kind)) p.owned = extras::Owned(car.config, ExtraOf(p.kind)), p.fitted = extras::Fitted(car.config, ExtraOf(p.kind));
            else if (p.kind == kHydro) p.owned = drift::HydroOwned(car.config), p.fitted = drift::HydroFitted(car.config);
            else if (p.kind == kLockout) p.owned = lockout::Owned(car.config), p.fitted = lockout::Fitted(car.config);
            else if (p.kind == kManual) p.owned = manual::Owned(car.config), p.fitted = manual::Fitted(car.config);
            else if (p.kind == kAbs) p.owned = abs::KitOwned(car.config), p.fitted = abs::KitFitted(car.config);
            else p.owned = gauges::Owned(car.config.byte7B, FlagBit(p.kind)), p.fitted = gauges::Fitted(car.config.byte7B, FlagBit(p.kind));
            continue;
        }
        if (IsFuel(p.kind)) {
            p.price = FuelPrice(p.kind, uint32_t(career::ClassPrice(data_.tables, car.carId)), DynoPartsOf(data_.tables, car.config)), p.owned = fuel::Owned(car.config, FuelGroup(p.kind), FuelStage(p.kind)), p.fitted = fuel::Fitted(car.config, FuelGroup(p.kind)) == FuelStage(p.kind);
            continue;
        }
        if (IsKit(p.kind)) {
            uint32_t price = 0;
            if (p.kind > kKit) career::RacingModifyStageRow(data_.tables, car.carId, uint8_t(p.kind - kKit), &price);
            p.price = int(price), p.owned = p.kind == kKit || career::PartOwned(car, 0x22), p.powerAfter = -1;
            p.fitted = p.owned && std::max<int>(sheet_->stage[career::kTuneRacingModify], 0) == p.kind - kKit;
            continue;
        }
        if (p.kind == kRoadTyres) {
            p.price = career::RoadTyresPrice(data_.tables, car.carId), p.owned = true, p.fitted = sheet_->stage[career::kTuneTyresFront] == 0, p.powerAfter = -1;
            p.worn = p.fitted ? TyreWear() : 0;
            continue;
        }
        const auto preview = career::PreviewPart(car, *sheet_, p.kind, data_);
        auto stage = career::PartTuneStage(p.kind);
        if (IsTyre(p.kind)) stage.kind = career::kTuneTyresFront, stage.stage = int16_t(p.kind - 0x26);
        p.price = preview.price, p.owned = preview.owned != 0, p.powerAfter = preview.powerAfter;
        p.fitted = p.owned && sheet_->stage[stage.kind] == stage.stage && !(IsDifferential(p.kind) && drift::Fitted(car.config.byte7B, drift::kWelded));
        if (IsTyre(p.kind)) p.worn = p.fitted ? TyreWear() : 0;
        powerNow_ = preview.powerBefore;
    }
}

bool PartsShop::Move(int by) {
    const int to = std::clamp(selected_ + by, 0, int(parts_.size()) - 1);
    if (to == selected_) return false;
    selected_ = to, asked_ = bad_ = false, message_.clear();
    return true;
}

bool PartsShop::Resize(int by) {
    if (parts_.empty() || !IsWidth(parts_[size_t(selected_)].kind)) return false;
    Part& part = parts_[size_t(selected_)];
    const int to = std::clamp(part.size + by, tyres::kNarrowest, tyres::kWidest);
    if (to == part.size) return false;
    part.size = to, asked_ = bad_ = false, message_.clear();
    Refresh(parts_);
    return true;
}

std::string PartsShop::SizeText(int axle, int steps) const {
    CarConfig config = career::GarageCarAt(garage_, slot_).config;
    tyres::Fit(config, axle, steps);
    sim::CarParams record{};
    career::BuildMenuRecord(data_.tables, config, record);
    const auto size = tyres::SizeOf(record, config, axle);
    return Format("%d/%d R%d", size.mm, size.profile, size.inches);
}

std::optional<CarConfig> PartsShop::With(const Part& part) const {
    const auto& car = career::GarageCarAt(garage_, slot_);
    if (part.kind == kController || part.kind == kScrew || part.kind == kHydro || part.kind == kAbs || part.kind == kLockout || part.kind == kManual) return {};
    CarConfig after = car.config;
    if (part.fitted) return after;
    if (IsWidth(part.kind)) tyres::Fit(after, AxleOf(part.kind), part.size);
    else if (IsFuel(part.kind)) fuel::Fit(after, FuelGroup(part.kind), FuelStage(part.kind));
    else if (IsExtra(part.kind)) extras::Fit(after, ExtraOf(part.kind), true);
    else if (IsFlagPart(part.kind)) after.byte7B = gauges::With(after.byte7B, FlagBit(part.kind), true);
    else { // the way FitPart goes, on a sheet of its own
        auto sheet = std::make_unique<career::TuneSheet>(*sheet_);
        const auto stage = career::PartTuneStage(part.kind == kRoadTyres ? 0x27 : part.kind);
        if (IsKit(part.kind)) career::SetTuneStage(*sheet, career::kTuneRacingModify, int16_t(part.kind - kKit), data_);
        else if (IsTyre(part.kind))
            for (int axle : {career::kTuneTyresFront, career::kTuneTyresRear}) career::SetTuneStage(*sheet, axle, int16_t(TyreStage(part.kind)), data_);
        else career::SetTuneStage(*sheet, stage.kind, stage.stage, data_);
        after = sheet->config;
        if (IsDifferential(part.kind)) after.byte7B = drift::Fitted(after.byte7B, drift::kWelded) ? drift::With(after.byte7B, drift::kWelded, false) : after.byte7B;
        if (!part.owned) wear::FreshPart(after, part.kind);
        if (NeedsFuel(part.kind)) fuel::Fit(after, fuel::kFuel, 1); // what it is worth, not what the stock injectors leave of it
    }
    return after;
}

bool PartsShop::GripTuned(const Part& part) const {
    return !part.fitted && part.gain && part.gain->tunable && !(part.gain->nowTuned == part.gain->tuned);
}

bool PartsShop::GripOf(const Part& part, GripFigures& now, GripFigures& after) const {
    if (!grip_ || IsGauge(part.kind) || (IsExtra(part.kind) && !IsIntake(part.kind))) return false;
    const auto with = With(part);
    if (!with) return false;
    const auto& car = career::GarageCarAt(garage_, slot_);
    if (GripTuned(part)) { // the pair of GainOf
        CarConfig before = car.config, tuned = *with;
        if (part.gain->needsComputer) before.computer = tuned.computer = uint16_t(career::PartRow(data_.tables, 6, car.carId));
        now = grip_(before, DynoPartsOf(data_.tables, before).computer), after = grip_(tuned, true);
    } else now = grip_(car.config, false), after = part.fitted ? now : grip_(*with, false);
    return now.measured && after.measured;
}

std::string PartsShop::NameOf(int kind) const {
    const auto* text = TextOf(kind);
    return text ? text->name : "the part before it";
}

bool PartsShop::NeedsFuel(int kind) const {
    return kind >= 0x2F && kind <= 0x31 && !fuel::Fitted(career::GarageCarAt(garage_, slot_).config, fuel::kFuel);
}

std::string PartsShop::Described(const Part& part) const {
    const auto& car = career::GarageCarAt(garage_, slot_);
    const bool carburettors = part.kind >= 0x1D && part.kind <= 0x1F && dyno::Carburettor(car.carId) && !(dyno::Injected(car.carId) && !dyno::Tunable(car.carId));
    const bool moved = part.kind >= 0x1D && part.kind <= 0x1F && OnlyIntake(part.kind, *part.text);
    const bool manual = IsGearbox(part.kind) && gt2::manual::Automatic(car.carId) && !SellsManual() && data_.tables.RowAs<GearboxRow>(kTableGearbox, size_t(std::max(0, career::PartRow(data_.tables, part.kind, car.carId)))).gearCount >= 3; // in place of a CVT
    return part.text->text + (manual ? " A manual: from then on you change gear." : "") + (moved ? " Takes the place of the NA tune on the car." : "") + (carburettors ? " Pops when you lift." : ""); // game/audio/exhaust_pops.h
}

bool PartsShop::HasFactoryAbs(const Part& part) const { // said where the kit would be
    return (part.kind == 1 || part.kind == 2 || part.kind == kHydro) && abs::Factory(career::GarageCarAt(garage_, slot_).carId);
}

std::string PartsShop::FuelHint(const Part& part) const {
    if (NeedsManual(part.kind)) return "This car is an automatic. Fit the Manual Conversion first.";
    if (!NeedsFuel(part.kind)) return {};
    const std::string name = NameOf(kFuelPart + 1);
    if (part.fitted) return "Short of fuel: fit " + name + " from Fuel.";
    return "Needs " + name + " from Fuel." + (part.dryPower ? " Mapped without: " + PowerText(part.dryPower) + "." : "");
}

void PartsShop::Fit(int kind) {
    std::vector<uint8_t> scratch(0x400, 0);
    auto& car = career::GarageCarAt(garage_, slot_);
    career::LoadCarSheet(*sheet_, car, data_.tables);
    if (kind == kRoadTyres) career::RemovePart(garage_, slot_, 0x27, data_, career::BuildScratch{scratch.data()});
    else if (IsFuel(kind) || IsWidth(kind) || IsExtra(kind)) career::StoreCarSheet(car, *sheet_, data_.tables, career::BuildScratch{scratch.data()});
    else career::FitPart(garage_, slot_, IsKit(kind) ? 0x22 : kind, car.paint, *sheet_, int16_t(IsKit(kind) ? kind - kKit : 0), data_, career::BuildScratch{scratch.data()});
    Refresh();
}

// The ECU keeps the map it had: what that does to the engine with the parts that are on the car now.
std::string PartsShop::OldMap(const career::GarageCar& car) const {
    const auto parts = DynoPartsOf(data_.tables, car.config);
    const auto flashed = dyno::Find(car.config.pad82);
    if (!flashed || !flashed->sets || !dyno::ModesFit(parts) || dyno::SameParts(flashed->parts, parts)) return {};
    const auto map = dyno::RunningMap(car.config, parts);
    double knock = 0, afr = parts.diesel ? 99 : 0, heat = 0;
    for (int z = 1; z < dyno::kZones; z++) {
        const auto r = dyno::Read(parts, map, parts.ZoneRpm(z), dyno::RaceHeat(map));
        knock = std::max(knock, dyno::RaceKnock(parts, map, z)), heat = std::max(heat, r.exhaustTemp), afr = parts.diesel ? std::min(afr, r.afr) : std::max(afr, r.afr);
    }
    const char* what = knock > dyno::kKnockShown ? "it knocks" : parts.diesel ? afr < dyno::kRichDiesel ? "it smokes" : nullptr : afr > dyno::kLeanAfr + .05 ? "it runs too lean" : nullptr;
    if (!what && heat > 950) what = "the exhaust gets too hot";
    return what ? std::string("The ECU still has the old map and ") + what + ". Tune it before you drive!" : std::string();
}

bool PartsShop::Accept() {
    if (parts_.empty()) return false;
    const Part part = parts_[size_t(selected_)];
    const int bought = IsKit(part.kind) ? 0x22 : part.kind;
    bad_ = false;
    if (NeedsManual(part.kind)) {
        bad_ = true, asked_ = false, message_ = "This car is an automatic. Fit the Manual Conversion first.";
        return false;
    }
    if (IsWidth(part.kind)) {
        auto& car = career::GarageCarAt(garage_, slot_);
        if (part.fitted) {
            message_ = "This size is on the car.";
            return false;
        }
        if (part.price > garage_.money) {
            bad_ = true, asked_ = false, message_ = "Not enough money.";
            return false;
        }
        const std::string size = SizeText(AxleOf(part.kind), part.size);
        if (!asked_) {
            asked_ = true, message_ = (part.price ? "Fit " + size + " for $" + Thousands(part.price) : "Back to " + size + " for free") + "? Press again to confirm.";
            return false;
        }
        garage_.money -= part.price;
        tyres::Fit(car.config, AxleOf(part.kind), part.size);
        Fit(part.kind); // the figures of the garage follow
        asked_ = false, message_ = "Fitted. The choice stays when you change the tyres.";
        return true;
    }
    if (IsFlagPart(part.kind)) { // also comes off again
        auto& car = career::GarageCarAt(garage_, slot_);
        if (!part.owned && part.price > garage_.money) {
            bad_ = true, asked_ = false, message_ = "Not enough money.";
            return false;
        }
        if (!part.owned && !asked_) {
            asked_ = true, message_ = "Buy for $" + Thousands(part.price) + "? Press again to confirm.";
            return false;
        }
        if (!part.owned) garage_.money -= part.price;
        if (part.kind == kScrew) career::SetPartBit(car.partsOwned, 0x37), backyard::FitScrew(car.config, !part.fitted);
        else if (part.kind == kController) fuel::FitController(car.config, !part.fitted);
        else if (IsExtra(part.kind)) extras::Fit(car.config, ExtraOf(part.kind), !part.fitted);
        else if (part.kind == kHydro) drift::FitHydro(car.config, !part.fitted);
        else if (part.kind == kLockout) lockout::Fit(car.config, !part.fitted);
        else if (part.kind == kManual) { // the automatic has its own gears: another set goes to the garage with the manual
            std::vector<uint8_t> scratch(0x400, 0);
            if (part.fitted && manual::OtherGearbox(data_.tables, car.config)) career::RemovePart(garage_, slot_, 13, data_, career::BuildScratch{scratch.data()});
            manual::Fit(car.config, !part.fitted);
            if (!part.owned) wear::FreshPart(car.config, 13);
        }
        else if (part.kind == kAbs) abs::FitKit(car.config, !part.fitted);
        else car.config.byte7B = gauges::With(car.config.byte7B, FlagBit(part.kind), !part.fitted);
        asked_ = false;
        if (IsExtra(part.kind)) Fit(part.kind); // the figures of the garage follow
        else Refresh();
        message_ = IsExtra(part.kind) && part.fitted ? "Off the car. The stock part is back." : part.kind == kScrew ? part.fitted ? "Off the car. The spring holds the boost again." : "Fitted. Set the boost on the dyno, 0.1 bar at a time." : part.kind == kLockout ? part.fitted ? "Off the car. A money shift can break the gearbox again." : "Fitted. A gear that is too low stays out." : part.kind == kManual ? part.fitted ? "The automatic is back. It changes gear by itself." : "Fitted. From now on you change gear." : part.kind == kAbs ? part.fitted ? "Off the car. The wheels can lock again." : "Fitted. Brake as hard as you like, the wheels keep turning." : !part.fitted ? "Fitted." : IsGauge(part.kind) ? "Off the car. The stock gauge is back." : part.kind == kController ? "Off the car. The map sets the boost." : part.kind == kHydro ? "Off the car. The stock handbrake is back." : "Off the car. It stays in your garage.";
        return true;
    }
    if (IsFuel(part.kind)) { // also comes off again
        auto& car = career::GarageCarAt(garage_, slot_);
        if (!part.owned && part.price > garage_.money) {
            bad_ = true, asked_ = false, message_ = "Not enough money.";
            return false;
        }
        if (!part.owned && !asked_) {
            asked_ = true, message_ = "Buy for $" + Thousands(part.price) + "? Press again to confirm.";
            return false;
        }
        if (!part.owned) {
            garage_.money -= part.price;
            wear::Wear now = wear::Of(car.config); // the new ones do not come worn
            (FuelGroup(part.kind) == fuel::kFuel ? now.injectors : now.coils) = 0;
            wear::Put(car.config, now);
        }
        fuel::Fit(car.config, FuelGroup(part.kind), part.fitted ? 0 : FuelStage(part.kind));
        asked_ = false;
        Fit(part.kind);
        message_ = part.fitted ? "Off the car. The stock parts are back. Map the engine again." : "Fitted. Map the engine on the dyno to use all of it.";
        if (const std::string risk = OldMap(car); !risk.empty()) bad_ = true, message_ = (part.fitted ? "Off the car. " : "Fitted. ") + risk;
        return true;
    }
    if (part.fitted && part.worn >= kUsedTyre) { // another set of the same
        if (part.price > garage_.money) {
            bad_ = true, asked_ = false, message_ = "Not enough money.";
            return false;
        }
        if (!asked_) {
            asked_ = true, message_ = "A new set for $" + Thousands(part.price) + "? Press again to confirm.";
            return false;
        }
        garage_.money -= part.price;
        auto& car = career::GarageCarAt(garage_, slot_);
        auto now = career::history::ChassisOf(car);
        now.front = now.rear = 0, now.old = false;
        career::history::KeepChassis(car, now, 0);
        asked_ = false, Refresh(), message_ = "Four new tyres on the car.";
        return true;
    }
    if (part.fitted) {
        message_ = "This part is on the car.";
        return false;
    }
    if (!part.owned) {
        const int check = career::PartPurchaseCheck(garage_, slot_, bought, data_.tables);
        if (check != 1) {
            bad_ = true, asked_ = false;
            message_ = check == -1 ? "Not enough money." : check == -9 ? "Stock rods will not take this boost. Buy the " + NameOf(9) + " first."
                     : check == -10 ? "An intercooler cools the air of a turbo. Buy a turbo kit first."
                     : check == -5 ? "Buy the " + NameOf(0x12) + " first." : check == -6 ? "Buy the " + NameOf(0x13) + " first." : "This part does not fit the car.";
            return false;
        }
        if (!asked_) {
            asked_ = true;
            message_ = "Buy for $" + Thousands(part.price) + "? Press again to confirm.";
            return false;
        }
        if (bought == 0x14 && part.price > career::GarageCarAt(garage_, slot_).value) career::feats::Unlock(career::feats::kPolish); // worth more than the car
        career::BuyPart(garage_, slot_, bought, data_.tables);
        wear::FreshPart(career::GarageCarAt(garage_, slot_).config, bought);
    }
    asked_ = false;
    Fit(part.kind);
    if (auto& flags = career::GarageCarAt(garage_, slot_).config.byte7B; IsDifferential(part.kind) && drift::Fitted(flags, drift::kWelded)) {
        flags = drift::With(flags, drift::kWelded, false); // the welded one goes to the garage
        Refresh();
    }
    message_ = "Fitted.";
    if (!IsKit(part.kind) && NeedsDyno(career::PartTuneStage(part.kind).kind))
        message_ += " Map the engine on the dyno to use all of it.";
    if (const std::string hint = FuelHint(parts_[size_t(selected_)]); !hint.empty()) message_ = "Fitted. " + hint;
    if (const std::string risk = OldMap(career::GarageCarAt(garage_, slot_)); !risk.empty() && !IsKit(part.kind) && IsEnginePart(part.kind)) bad_ = true, message_ = "Fitted. " + risk;
    return true;
}

// Under the description: the engine now, or what it makes with the part, as fitted and on a perfect map.
void PartsShop::DrawFigures(Canvas& c, const Part& part, int x, int y0, int width) const {
    if ((IsFlagPart(part.kind) && !IsIntake(part.kind)) || IsWidth(part.kind)) return;
    const auto &small = font::kSmall, &medium = font::kMedium;
    const auto arrow = [&](int at, int middle, int length, int head) {
        c.Line(at, middle, at + length, middle, kMain, head / 3.0);
        c.Line(at + length - head, middle - head, at + length, middle, kMain, head / 3.0), c.Line(at + length - head, middle + head, at + length, middle, kMain, head / 3.0);
        return at + length;
    };
    if (part.gain && !GainText(part).first.empty()) {
        const auto& g = *part.gain;
        const auto pair = [&](int at, int y, int a, int b, const std::string& unit) {
            const std::string before = std::to_string(a);
            c.Text(small, at, y, before, kText);
            const int next = arrow(at + Canvas::Width(small, before) + 7, y + small.height / 2 + 1, 18, 5);
            c.Text(small, next + 8, y, std::to_string(b) + " " + unit, b > a ? kGood : b < a ? kWarn : kText);
        };
        const auto line = [&](int y, const char* label, const career::PartGain::Figures& from, const career::PartGain::Figures& to) {
            c.Text(small, x, y, label, kDim);
            pair(x + width - 335, y, DisplayPower(from.ps), DisplayPower(to.ps), PowerWord());
            pair(x + width - 160, y, DisplayTorque(from.nm), DisplayTorque(to.nm), TorqueWord());
        };
        // What sharp cams take from the bottom, and what a turbo gives back there: a third line.
        const int family = IsFuel(part.kind) || IsExtra(part.kind) ? -1 : int(career::PartTuneStage(part.kind).kind), step = family < 0 ? 26 : family == career::kTuneNaTune || family == career::kTuneTurbo ? 22 : 26;
        if (step == 22) y0 -= 16;
        line(g.tunable ? y0 : y0 + 12, "Just fitted", g.now, g.fitted);
        if (g.tunable) line(y0 + step, g.needsComputer ? "With ECU, tuned" : "Fully tuned", g.nowTuned, g.tuned);
        if (step == 22) {
            const int y = g.tunable ? y0 + 2 * step : y0 + 12 + step;
            c.Text(small, x, y, "Low revs, " + std::to_string(career::PartGain::kLowRpm) + " rpm", kDim);
            pair(x + width - 160, y, DisplayTorque((g.tunable ? g.nowTuned : g.now).lowNm), DisplayTorque((g.tunable ? g.tuned : g.fitted).lowNm), TorqueWord());
        }
        return;
    }
    const std::string now = PowerText(powerNow_);
    c.Text(medium, x, y0 + 6, now + "   " + std::to_string(DisplayTorque(torqueNow_)) + " " + TorqueWord(), kText);
}

// The car on the test pad: as it is, and with the part. Green is better.
void PartsShop::DrawGrip(Canvas& c, const Part& part, const GripFigures& now, const GripFigures& after, int x, int y, int width) const {
    const auto& small = font::kSmall;
    constexpr int kRow = 25;
    c.Box(x, y - 3, width, 1, kLine);
    const std::string tuned = GripTuned(part) ? ", tuned" : "";
    int row = 0;
    const auto line = [&](const std::string& label, double a, double b, const char* format, double noise, bool more) {
        const int at = y + kRow * row++;
        c.Text(small, x, at, label, kDim);
        const auto text = [&](double v) { return v < 0 ? std::string("-") : Format(format, v); };
        const std::string from = text(a), to = text(b);
        if (part.fitted || from == to || (a >= 0 && b >= 0 && std::abs(a - b) < noise)) {
            c.Text(small, x + width, at, from, kText, 2);
            return;
        }
        const bool better = b >= 0 && (a < 0 || (b > a) == more);
        c.Text(small, x + width, at, to, better ? kGood : kWarn, 2);
        const int tip = x + width - 112, middle = at + small.height / 2 + 1;
        c.Line(tip - 18, middle, tip, middle, kMain, 5 / 3.0), c.Line(tip - 5, middle - 5, tip, middle, kMain, 5 / 3.0), c.Line(tip - 5, middle + 5, tip, middle, kMain, 5 / 3.0);
        c.Text(small, tip - 28, at, from, kText, 2);
    };
    for (int i = 0; i < 2; i++) line(Format("Cornering at %d km/h", GripFigures::kSpeeds[i]), now.corner[i], after.corner[i], "%.2f g", i ? .03 : .012, true);
    line("Braking, 100-0 km/h", now.braking, after.braking, "%.1f m", .15, false);
    line("0-100 km/h" + tuned, now.to100, after.to100, "%.1f s", .06, false);
    line("Throttle before wheelspin" + tuned, now.throttle, after.throttle, "%.0f %%", 1, true);
}

namespace {
void Chooser(Canvas& c, int right, int y, const std::string& value, bool less, bool more) { // < 205/55 R16 >
    c.Text(font::kSmall, right, y, ">", more ? kMain : Grey(60), 2);
    c.Text(font::kSmall, right - 80, y, value, kText, 1);
    c.Text(font::kSmall, right - 160, y, "<", less ? kMain : Grey(60));
}
} // namespace

std::string PartsShop::OnTheCar(const Part& p) {
    return p.worn < kUsedTyre ? "On the car" : Format("On the car, %d%% worn.  New set $", int(std::lround(p.worn * 100))) + Thousands(p.price);
}

std::vector<uint32_t> PartsShop::DrawAll() {
    Canvas c;
    Header(c, title_, manual::NameOf(data_.tables, career::GarageCarAt(garage_, slot_).carId, career::GarageCarAt(garage_, slot_).config, carName_), garage_.money);
    const auto &small = font::kSmall, &medium = font::kMedium;
    if (parts_.empty()) {
        c.Text(medium, 40, 90, "There are no parts for this car.", kDim);
        Footer(c, "{X}leave");
        return std::move(c.px);
    }
    const int step = groups_.size() > 16 ? 32 : 36;
    constexpr int kTop = 76, kGroupW = 210, kListX = 270, kListW = 450, kPictureX = 740, kPictureW = 500;
    for (size_t i = 0; i < groups_.size(); i++) {
        const Group& g = groups_[i];
        const bool on = int(i) == group_;
        const int y = kTop + int(i) * step;
        c.Box(40, y, kGroupW, step - 3, on ? kMain : kPanel);
        c.Text(small, 50, y + (step - 3 - small.height) / 2, g.name, on ? kWhite : kText);
        int fitted = 0;
        for (const Part& p : g.parts) fitted += p.fitted;
        if (fitted) c.Box(40 + kGroupW - 18, y + (step - 3) / 2 - 3, 9, 9, on ? kWhite : kGood); // something of the group is on the car
    }
    GripFigures now, after;
    const bool grip = GripOf(parts_[size_t(selected_)], now, after); // it takes the lower part of the picture
    const int kPictureH = grip ? 216 : 375;
    const int row = parts_.size() > 7 ? 65 : parts_.size() > 6 ? 72 : 82;
    for (size_t i = 0; i < parts_.size(); i++) {
        const Part& p = parts_[i];
        const bool on = int(i) == selected_;
        const int y = kTop + int(i) * row;
        Row(c, kListX, y, kListW, row - 8, on);
        if (p.fitted) c.Box(kListX, y, 4, row - 8, kGood);
        const bool tight = parts_.size() > 7;
        const std::string stage = StageTag(p), tag = stage.empty() ? stage : stage + "  ", name = ShownName(p);
        const auto& f = !tight && Canvas::Width(medium, tag) + Canvas::Width(medium, name) <= kListW - 32 ? medium : small;
        const int line = y + (tight ? 15 : (row - 8) / 4 + 7) - f.height / 2;
        const bool beside = Canvas::Width(f, tag) + Canvas::Width(f, name) <= kListW - 32; // a very long name: its stage stands below, with the price
        if (beside) c.Text(f, kListX + 16, line, tag, kMain);
        c.Text(f, kListX + 16 + (beside ? Canvas::Width(f, tag) : 0), line, name, kText);
        const int lower = beside ? 0 : Canvas::Width(small, tag);
        const int below = y + row - (tight ? 37 : 40);
        if (lower) c.Text(small, kListX + 16, below, tag, kMain);
        c.Text(small, kListX + 16 + lower, below, p.fitted ? OnTheCar(p) : p.owned ? "In your garage" : IsWidth(p.kind) && !p.price ? "Free" : "$" + Thousands(p.price), p.fitted ? kGood : p.owned ? kSteel : p.price <= garage_.money ? kDim : kBad);
        if (IsWidth(p.kind)) Chooser(c, kListX + kListW - 16, below, SizeText(AxleOf(p.kind), p.size), p.size > tyres::kNarrowest, p.size < tyres::kWidest);
        if (const auto [gain, good] = GainText(p); !gain.empty()) c.Text(small, kListX + kListW - 16, below, gain, good ? kGood : kWarn, 2);
    }
    const Part& part = parts_[size_t(selected_)];
    c.Box(kPictureX, kTop, kPictureW, kPictureH, kBack);
    if (const std::string& name = part.text->picture; !name.empty()) {
        auto [found, fresh] = loaded_.try_emplace(name);
        if (fresh && pictures_) found->second = pictures_(name);
        Paint(c, found->second, kPictureX, kTop, kPictureW, kPictureH);
    }
    Wrapped(c, small, kPictureX, kTop + kPictureH + 8, kPictureW, Described(part), kText);
    DrawFigures(c, part, kPictureX, grip ? 384 : 519, kPictureW);
    if (grip) DrawGrip(c, part, now, after, kPictureX, 442, kPictureW);
    if (!message_.empty()) Wrapped(c, small, kListX, 600, kListW, message_, bad_ ? kBad : asked_ ? kMain : kGood);
    else if (const std::string hint = FuelHint(part); !hint.empty()) Wrapped(c, small, kListX, 600, kListW, hint, kWarn);
    else if (HasFactoryAbs(part)) Wrapped(c, small, kListX, 600, kListW, "This car has ABS from the factory.", kDim);
    if (!part.fitted || part.worn >= kUsedTyre) Buy(c, kPictureX, kPictureX + kPictureW, 612, part.owned && !part.fitted ? "In your garage" : IsWidth(part.kind) && !part.price ? "Free" : Thousands(part.price), (part.owned && !part.fitted) || part.price <= garage_.money ? kText : kBad, part.owned && !part.fitted ? "FIT" : "BUY");
    Footer(c, std::string("{LB}{RB} group     {U}part     ") + (IsWidth(part.kind) ? "{S}size     " : "") + (part.fitted ? IsFlagPart(part.kind) || IsFuel(part.kind) ? "{A}take off     " : part.worn >= kUsedTyre ? "{A}new set     " : "" : part.owned ? "{A}fit     " : "{A}buy and fit     ") + "{X}leave");
    return std::move(c.px);
}

std::vector<uint32_t> PartsShop::Draw() {
    if (!groups_.empty() || title_ == "Tuning Shop") return DrawAll();
    Canvas c;
    Backdrop(c, !parts_.empty() ? DepartmentOf(parts_[0].kind) : department_);
    Header(c, Capitals(title_), manual::NameOf(data_.tables, career::GarageCarAt(garage_, slot_).carId, career::GarageCarAt(garage_, slot_).config, carName_), garage_.money);
    if (parts_.empty()) {
        c.Text(font::kMedium, 40, 90, !none_.empty() ? std::string_view(none_) : title_ == "Body Kits" ? career::PartRow(data_.tables, 0x22, career::GarageCarAt(garage_, slot_).carId) >= 0 ? "Racing bodies are in the Body Shop on the map, with all their liveries." : "Nobody makes a racing body or a body kit for this car." : "Nobody makes this part for the car.", kDim);
        Footer(c, "{X}leave");
        return std::move(c.px);
    }
    constexpr int kListX = 40, kListW = 570, kRow = 84, kTop = 76, kPictureX = 640, kPictureW = 600;
    for (size_t i = 0; i < parts_.size(); i++) {
        const Part& p = parts_[i];
        const bool on = int(i) == selected_;
        const int y = kTop + int(i) * kRow;
        Glass(c, kListX, y, kListW, kRow - 10, 12, on);
        if (on) c.cursor[0] = kListX + kListW - 8, c.cursor[1] = y + kRow / 2;
        if (p.fitted) c.Arc(kListX + kListW - 24, y + 25, 0, 6, -181, 181, kGood); // on the car
        const std::string stage = StageTag(p), tag = stage.empty() ? stage : stage + "  ", name = ShownName(p);
        const auto& f = Canvas::Width(font::kMedium, tag) + Canvas::Width(font::kMedium, name) <= kListW - 46 ? font::kMedium : font::kSmall;
        const bool beside = Canvas::Width(f, tag) + Canvas::Width(f, name) <= kListW - 46;
        c.Text(f, kListX + 16 + (beside ? Canvas::Width(f, tag) : 0), y + 25 - f.height / 2, name, kText);
        c.Text(beside ? f : font::kSmall, kListX + 16, beside ? y + 25 - f.height / 2 : y + 44, tag, kMain);
        c.Text(font::kSmall, kListX + 16 + (beside ? 0 : Canvas::Width(font::kSmall, tag)), y + 44, p.fitted ? OnTheCar(p) : p.owned ? "In your garage" : IsWidth(p.kind) && !p.price ? "Free" : "$" + Thousands(p.price), p.fitted ? kGood : p.owned ? kSteel : kDim);
        if (IsWidth(p.kind)) Chooser(c, kListX + kListW - 16, y + 44, SizeText(AxleOf(p.kind), p.size), p.size > tyres::kNarrowest, p.size < tyres::kWidest);
        if (const auto [gain, good] = GainText(p); !gain.empty()) c.Text(font::kSmall, kListX + kListW - 16, y + 44, gain, good ? kGood : kWarn, 2);
    }

    const Part& part = parts_[size_t(selected_)];
    GripFigures now, after;
    const bool grip = GripOf(part, now, after); // it takes the lower part of the picture
    const int kPictureH = grip ? 216 : 372;
    if (const std::string& name = part.text->picture; !name.empty()) {
        auto [found, fresh] = loaded_.try_emplace(name);
        if (fresh && pictures_) found->second = pictures_(name);
        Framed(c, found->second, kPictureX, kTop, kPictureW, kPictureH);
    } else Framed(c, {}, kPictureX, kTop, kPictureW, kPictureH);
    Wrapped(c, font::kSmall, kPictureX, kTop + kPictureH + 8, kPictureW, Described(part), kText);
    DrawFigures(c, part, kPictureX, grip ? 384 : 519, kPictureW);
    if (grip) DrawGrip(c, part, now, after, kPictureX, 442, kPictureW);
    if (!message_.empty()) Wrapped(c, font::kSmall, kListX, 600, kListW, message_, bad_ ? kBad : asked_ ? kMain : kGood);
    else if (const std::string hint = FuelHint(part); !hint.empty()) Wrapped(c, font::kSmall, kListX, 600, kListW, hint, kWarn);
    else if (HasFactoryAbs(part)) Wrapped(c, font::kSmall, kListX, 600, kListW, "This car has ABS from the factory.", kDim);
    if (!part.fitted || part.worn >= kUsedTyre) Buy(c, kPictureX, kPictureX + kPictureW, 612, part.owned && !part.fitted ? "In your garage" : IsWidth(part.kind) && !part.price ? "Free" : Thousands(part.price), (part.owned && !part.fitted) || part.price <= garage_.money ? kText : kBad, part.owned && !part.fitted ? "FIT" : "BUY");
    if (IsWidth(part.kind)) Footer(c, part.fitted ? "{U}choose     {S}size     {X}leave" : "{U}choose     {S}size     {A}buy and fit     {X}leave");
    else Footer(c, part.fitted ? IsFlagPart(part.kind) || IsFuel(part.kind) ? "{U}choose     {A}take off     {X}leave" : part.worn >= kUsedTyre ? "{U}choose     {A}new set     {X}leave" : "{U}choose     {X}leave" : part.owned ? "{U}choose     {A}fit     {X}leave" : "{U}choose     {A}buy and fit     {X}leave");
    return std::move(c.px);
}

} // namespace gt2game

#include "game/career/fuel_tank.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "game/career/career_state.h"
#include "game/career/garage.h"
#include "game/sim/car_body.h"
#include "game/sim/drivetrain.h"
#include "gt2formats/dyno_tune.h"
#include "gt2formats/gtmode_tables.h"

namespace gt2::career::tank {
namespace {
constexpr double kSteps = 250;                         // of GarageCar::byteA1
constexpr double kPetrol = .300 / .745, kDiesel = .215 / .835; // litres per kWh at full load
constexpr double kPetrolAfr = 12.6, kDieselAfr = 17.6; // the mixtures those stand for
constexpr double kIdleLitres = .9;                     // an hour
} // namespace

double Capacity(const CarParamTables& tables, uint32_t carId) {
    auto config = CatalogueCarConfig(tables, carId);
    if (!config) return 50;
    const dyno::Parts parts = DynoPartsOf(tables, *config);
    if (parts.openEcu && !dyno::TunerBuilt(carId)) return 100; // a racing car's safety cell
    sim::CarParams record{};
    BuildMenuRecord(tables, *config, record);
    int16_t kg = 0;
    std::memcpy(&kg, reinterpret_cast<const uint8_t*>(&record) + 0x5A, 2);
    return std::clamp(std::round(kg * .045), 22.0, 85.0);
}

Car Of(const CarParamTables& tables, const GarageCar& car) {
    Car out;
    out.capacity = Capacity(tables, car.carId);
    out.litres = out.capacity * (1 - std::min(1.0, car.byteA1 / kSteps));
    out.power = car.powerFlags & 0x3FFF;
    out.diesel = dyno::Diesel(car.carId);
    out.afr = out.diesel ? kDieselAfr : kPetrolAfr;
    if (dyno::Active(car.carId, car.config)) { // the car's own map
        const dyno::Parts parts = DynoPartsOf(tables, car.config);
        const dyno::Map map = dyno::RunningMap(car.config, parts);
        double sum = 0;
        for (int z = 2; z < dyno::kZones; z++) sum += dyno::Read(parts, map, parts.ZoneRpm(z), dyno::RaceHeat(map)).afr / (dyno::kZones - 2);
        if (sum > 5) out.afr = sum / dyno::Thirst(map);
    }
    return out;
}

void Put(GarageCar& car, double capacity, double litres) {
    // Up, so that an all but empty tank is not found full of a last litre.
    car.byteA1 = uint8_t(std::clamp(std::ceil((1 - litres / capacity) * kSteps - 1e-6), 0.0, kSteps));
}

double Burnt(const sim::CarBody& body, bool native, double afr, bool diesel, double seconds, int post, bool mapped) {
    const double rpm = std::max(0, int(body.engineRpm));
    double litres = kIdleLitres / 3600 * seconds;
    if (body.revLimiterActive != 0 || rpm <= 0) return litres;
    // The curve is the torque with all the boost (1/4 Nm); a turbo that has not spooled up takes less air and gets less fuel.
    const int count = std::clamp<int>(body.engineTorqueCount, 1, 16);
    const double speed = rpm / 60 * 4096;
    double torque = body.engineTorqueYs[count - 1];
    for (int i = 0; i < count; i++)
        if (speed <= body.engineTorqueXs[i]) {
            const double x0 = i ? body.engineTorqueXs[i - 1] : 0, y0 = i ? body.engineTorqueYs[i - 1] : body.engineTorqueYs[0];
            const double span = body.engineTorqueXs[i] - x0;
            torque = span > 0 ? y0 + (body.engineTorqueYs[i] - y0) * (speed - x0) / span : body.engineTorqueYs[i];
            break;
        }
    double demand = body.throttle / 4096.0;
    if (!native) {
        demand = body.engineLoad / 4096.0;
        if (body.boostCap != 0) demand /= std::max(1.0, sim::BoostMultiplier(body, body.engineRpm, body.engineRpm) / 4096.0);
    }
    demand = std::clamp(demand, 0.0, 1.0);
    if (diesel && post > 0 && body.throttle < 0x200 && rpm > 1500) demand = std::max(demand, .004 * post); // off the throttle it goes on injecting: up to a seventh of full load
    const double kW = std::max(0.0, torque / 4) * rpm / 9549 * demand;
    const double normal = diesel ? kDieselAfr : kPetrolAfr;
    if (!diesel && !mapped && demand < .6) afr = 14.7; // part throttle runs at the normal mixture
    return litres + kW * (diesel ? kDiesel : kPetrol) * normal / std::clamp(afr, normal * .6, normal * 1.6) / 3600 * seconds;
}

double Need(const Car& car, double km) {
    // Fitted to the thirstiest of AI races of 20 cars of 20 to 700 PS on eleven courses, with some 10 % to spare.
    const double normal = car.diesel ? kDieselAfr : kPetrolAfr;
    const double per100 = 1.75 * std::pow(std::max(car.power, 10.0), .62) * (car.diesel ? kDiesel / kPetrol : 1);
    return km * per100 / 100 * std::max(1.0, normal / car.afr);
}

double Thirst(const Car& car, double km, bool pits) {
    const double need = Need(car, km), most = car.capacity * .95;
    return pits || need <= most ? 1 : most / need;
}

int Price(double litres) { return std::max(0, int(std::ceil(litres - .05))); }
int PumpSeconds(double litres) { return int(std::ceil(std::max(0.0, litres) / kPumpLitres)); }

} // namespace gt2::career::tank

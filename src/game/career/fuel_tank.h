#pragma once
// The petrol tank of the garage cars: what an engine burns, how much a race takes and what is left for the
// next one. The garage car keeps the used share of its tank (GarageCar::byteA1, unused by the original and 0), so the cars of
// older saves start with a full one. The rivals burn nothing.
#include <cstdint>

#include "gt2formats/car_params.h"

namespace gt2 {
class CarParamTables;
namespace sim { struct CarBody; }
namespace career {
struct GarageCar;
namespace tank {

struct Car { // what the race needs to know
    double capacity = 0, litres = 0;
    double power = 0; // PS, for Need()
    bool diesel = false;
    double afr = 12.6; // at full load where nothing better is known (the dyno's map)
};
double Capacity(const CarParamTables& tables, uint32_t carId); // litres: by the weight the car is sold with, racing cars have a cell
Car Of(const CarParamTables& tables, const GarageCar& car);
void Put(GarageCar& car, double capacity, double litres);

// Litres in `seconds` at the state the race's last step left the engine in.
double Burnt(const sim::CarBody& body, bool native, double afr, bool diesel, double seconds, int post = 0, bool mapped = false /* `afr` is that of the throttle, not of full load */); // `post`: a diesel's post-injection, dyno::Overrun
// What a race of `km` takes at most: a hard race on a fast course. Less than that in the tank is worth a question.
double Need(const Car& car, double km);
// Without a pit stop no race may need more than a full tank: the share of its thirst the engine keeps.
double Thirst(const Car& car, double km, bool pits);

int Price(double litres); // Cr
constexpr double kPumpLitres = 4; // per second in the pits, while the tyres are changed
int PumpSeconds(double litres);

} // namespace tank
} // namespace career
} // namespace gt2

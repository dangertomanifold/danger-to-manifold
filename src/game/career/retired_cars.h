#pragma once
// Cars withdrawn for good (ForgottenCar, car_info.h) leave the garage of an old save too: they are paid back at the price of a new one.
#include <string>
#include <vector>

#include "game/career/career_state.h"

namespace gt2::career {
struct RetiredCar { uint32_t carId = 0; int32_t money = 0; std::string name; };
// Takes them out of the garage and adds the money. Empty when there is none, and then nothing has changed.
std::vector<RetiredCar> TakeBackRetiredCars(GarageBlock& g);
bool HasRetiredCars(const GarageBlock& g);
}

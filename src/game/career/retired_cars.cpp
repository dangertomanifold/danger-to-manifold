#include "game/career/retired_cars.h"

#include "game/career/garage.h"
#include "gt2formats/car_info.h"
#include "gt2formats/car_prices.h"

namespace gt2::career {
bool HasRetiredCars(const GarageBlock& g) {
    for (int i = 0; i < g.count; i++) if (ForgottenCar(GarageCarAt(g, i).carId)) return true;
    return false;
}

std::vector<RetiredCar> TakeBackRetiredCars(GarageBlock& g) {
    std::vector<RetiredCar> out;
    for (int i = g.count - 1; i >= 0; i--) {
        const uint32_t id = GarageCarAt(g, i).carId;
        if (!ForgottenCar(id)) continue;
        const int32_t money = prices::Fresh(id, 0);
        out.insert(out.begin(), RetiredCar{id, money, {}});
        RemoveCar(g, i);
        AddMoney(g, money);
    }
    return out;
}
}

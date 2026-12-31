// The marshals (game/sim/race_flags.h): when the flag comes out, whom it binds and what a pass costs.
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "game/sim/race_flags.h"

using namespace gt2::sim;

static void Check(bool ok, const std::string& what) {
    if (!ok) throw std::runtime_error(what);
}

int main() {
    try {
        constexpr int32_t kLength = 4000 << 16;
        auto bodies = std::make_unique<std::array<CarBody, 4>>();
        std::vector<const CarBody*> cars;
        for (CarBody& b : *bodies) b = CarBody{}, cars.push_back(&b);
        const auto place = [&](int car, double metres, double speed) {
            (*bodies)[size_t(car)].courseDistance = int32_t(metres * 65536), (*bodies)[size_t(car)].forwardSpeed = int32_t(speed * 4096);
        };
        const auto surface = [&](int car, int8_t kind) { for (auto& w : (*bodies)[size_t(car)].wheels) w.surface = kind; };
        RaceFlags flags;
        const auto run = [&](int steps) { for (int i = 0; i < steps; i++) flags.Update(cars, kLength); };
        place(0, 50, 40), place(1, 3900, 40), place(2, 3880, 45), place(3, 2000, 40); // 0 sits past the line, 1 and 2 come to it
        run(100);
        Check(!flags.Yellow() && flags.Power(1) == 0x1000, "green while everybody races");
        surface(0, 3);
        run(100);
        Check(!flags.Yellow(), "fast over the grass is racing");
        place(0, 50, 5);
        run(30);
        Check(!flags.Yellow(), "a second is nothing");
        run(30);
        Check(flags.Yellow() && flags.Cause() == 0, "off the road");
        Check(flags.Power(0) == 0x1000 && flags.Power(1) == RaceFlags::kPower && flags.Power(3) == RaceFlags::kPower, "less power for all but the car in trouble");
        Check(flags.Holds(1) && flags.Holds(2) && !flags.Holds(3) && flags.Ahead(1) == 150, "no overtaking across the line up to the car");
        place(2, 3901, 45), run(1);
        Check(!flags.Penalised(2), "beside is not past");
        place(2, 3910, 45), run(1);
        Check(flags.Penalised(2) && !flags.Penalised(1) && flags.Power(2) == RaceFlags::kPenalty, "a pass costs power");
        place(2, 3890, 40), run(1);
        Check(!flags.Penalised(2), "until the place is given back");
        place(1, 60, 40), place(2, 55, 40), run(1);
        Check(!flags.Holds(1), "behind it the road is free");
        surface(0, 0), place(0, 80, 40), run(130);
        Check(!flags.Yellow(), "green again");
        Check(!flags.Penalised(1) && !flags.Penalised(2), "nobody passed");
        place(0, 80, 0), run(100);
        Check(!flags.Yellow(), "the same car has to wait for its next flag");
        run(700);
        Check(flags.Yellow(), "a car standing on the road");
        run(800);
        Check(!flags.Yellow(), "no flag for ever");
        std::cout << "race flag checks passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL " << e.what() << "\n";
        return 1;
    }
}

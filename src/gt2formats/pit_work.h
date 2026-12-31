#pragma once
// The pit crew of a long race: what can be done to the car while its tyres are changed, how long that takes and
// what it costs. The wear itself is car_wear.h's; a race is worn in pieces, from one repair to the next.
#include <string>
#include <utility>
#include <vector>

#include "gt2formats/car_wear.h"
#include "gt2formats/chassis_wear.h"

namespace gt2::wear {

struct PitCar { // the car at the start
    Wear wear;
    dyno::Parts parts;
    dyno::Map map;
    double peakNm = 0;
    uint32_t price = 0; // of the car
    int partPrice[kServices]{}; // a new clutch and turbo of the fitted stage, 0 = none (ServicePrice)
    int64_t money = 0;
    chassis::Wear chassis; // its tyres and brakes
    chassis::Kit kit;
    std::vector<std::pair<std::string, std::string>> loose; // what the backyard left badly fitted, for the start of the race
};
constexpr int kTyreSeconds = 5; // the original's stop
constexpr double kLaneSeconds = 25; // what the way through the lane usually costs
struct PitChoice {
    std::string name;
    unsigned parts = 0; // bit k = service kService + k
    int seconds = 0;    // with the tyres
    int cost = 0;       // Cr; tyres are free, as in the original
};

class PitCrew {
public:
    explicit PitCrew(const PitCar& car) : car_(car), wear_(car.wear), raced_(car.wear) {}
    Wear At(double km, Causes* causes = nullptr) const; // the wear after so much of the race
    std::vector<PitChoice> Choices(double km) const;    // the first is the tyres alone; only what helps and what he can pay
    // Which of Choices() is worth its time with so much of the race left; the B-Spec driver's own decision.
    int Advised(double km, double kmLeft) const;
    bool WorthStop(double km, double kmLeft) const;     // whether that work alone is worth a trip down the lane, with the tyres still good
    struct Gain { double power = 1, clutch = 1; int spoolRpm = 0; double boost = 1; bool limpEnds = false; }; // against the car as it runs now; boost: the share the turbo then makes
    double PowerGain(unsigned parts, double rpm) const; // at one engine speed
    Gain Gains(unsigned parts) const;
    static Gain Changed(const PitCar& car, const Wear& was, const Wear& now); // of a fault on the road
    const dyno::Parts& Fitted() const { return car_.parts; }
    void Change(const Wear& now);                       // the coils and the code, on the road (race_faults.h)
    const Wear& Raced() const { return raced_; }        // what the car runs with now
    double Power() const;                               // the share of its power the car runs with
    void Repair(unsigned parts, double km);             // done, and to be paid
    void Trim(const dyno::Trim& trim, double km);       // boost or ignition turned at the wheel: the engine wears by it from here on
    void Overheated(double seconds, double km);         // driven on for so long after the warning (engine_heat.h)
    bool Turbo() const { return car_.parts.Turbo(); }
    int Cost() const { return cost_; }

private:
    std::pair<int, double> Best(double km, double kmLeft) const; // of Choices(), and the seconds it wins beside the tyres
    PitCar car_;
    Wear wear_;       // at `from_`
    Wear raced_;      // the wear the race's car was built with
    double from_ = 0;
    dyno::Trim trim_; // since `from_`
    Causes causes_;   // before it
    int cost_ = 0;
};

} // namespace gt2::wear

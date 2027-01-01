#pragma once
// The lamps of ABS, TC and ESP on our gauges, and which of them the player has switched off at the wheel.
#include <array>
#include <map>
#include <string>

#include "game/sim/aid_lamps.h"
#include "game/sim/car_setup.h"
#include "gt2formats/dyno_tune.h"

namespace gt2game {
// By car (dyno::Trim::off). Kept as long as the game runs: started again, every car has its aids on, as after turning a real key.
inline std::map<std::string, int>& AidsOff() {
    static std::map<std::string, int> off;
    return off;
}
// GaugeState::aids. A car with the mark has no ABS, whatever the race does about it.
inline std::array<int, 3> AidsShown(const gt2::sim::AidLamps& l, const gt2::sim::CarBody& b, const gt2::sim::CarParams& p, int off) {
    using gt2::sim::AidLamps;
    return {AidLamps::Shown(l.abs, p.reserved15E[25] != gt2::sim::kNoAbsMark, off & gt2::dyno::kAbsOff),
            AidLamps::Shown(l.tcs, p.tcsGain10 != 0, p.tcsGain10 != 0 && b.tcsFalloffGain == 0),
            AidLamps::Shown(l.esp, p.asmYawGain100 != 0, off & gt2::dyno::kEspOff)};
}
} // namespace gt2game

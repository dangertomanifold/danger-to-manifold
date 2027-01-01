#include <cstdio>
#include <memory>

#include "game/sim/pad_rumble.h"

using namespace gt2::sim;
static int bad = 0;
static void Check(bool ok, const char* what) { if (!ok) bad++; std::printf("%s: %s\n", ok ? "ok" : "FAILED", what); }

int main() {
    const auto car = [] { // full throttle at 100 km/h on a smooth road, four wheel drive
        auto b = std::make_unique<CarBody>();
        b->forwardSpeed = int32_t(27.8 * 4096), b->loadSoundLevel = 60;
        for (Wheel& w : b->wheels) w.load = 3300, w.driveForce = 3000, w.slipRatio = 200, w.damperForce = 900;
        return b;
    };
    Check(PadRumble(*car()) == 0, "a clean pull is quiet, whatever the original sends");
    { auto b = car(); for (Wheel& w : b->wheels) w.driveForce = 0, w.brakeForce = 5000, w.slipRatio = -400; Check(PadRumble(*b) == 0, "so is clean braking"); }
    { auto b = car(); b->wheels[0].damperForce = b->wheels[1].damperForce = 12000; const int one = PadRumble(*b); b->wheels[2].damperForce = b->wheels[3].damperForce = 12000; Check(one > 60 && PadRumble(*b) > one, "a bump is felt, a bigger one more"); }
    { auto b = car(); b->wheels[0].surface = b->wheels[1].surface = 1; Check(PadRumble(*b) >= 40, "a kerb is felt"); }
    { auto b = car(); b->wheels[2].slipRatio = 1400; const int some = PadRumble(*b); b->wheels[2].slipRatio = 4096; Check(some > 20 && PadRumble(*b) == 90, "a spinning wheel is felt"); b->wheels[2].slipRatio = -4096; Check(PadRumble(*b) == 90, "and a locked one"); b->forwardSpeed = 0; Check(PadRumble(*b) == 0, "not at a standstill"); b->forwardSpeed = 90000, b->wheels[2].load = 0; Check(PadRumble(*b) == 0, "nor in the air"); }
    { auto b = car(); b->impactHold = 400; Check(PadRumble(*b) == 255, "a wall is felt in full"); }
    return bad != 0;
}

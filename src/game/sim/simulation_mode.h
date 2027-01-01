#pragma once
#include <cstdint>
namespace gt2::sim {
// The adapter resolves imported catalogue entries and active GT4 replacements.
enum class VehicleOrigin : uint8_t { Gt2, Gt4 };
// Street is ours: the GT2 solver with the tyres and the steering of street_physics.h for the cars driven with a pad.
enum class SimulationMode : uint8_t { Gt2, Gt4, Hybrid, Street };
enum class SimulationBackend : uint8_t { Gt2, Gt4 };
constexpr SimulationMode ParseSimulationMode(int value) {
    return value>=0 && value<=3 ? SimulationMode(value) : SimulationMode::Gt2;
}
constexpr SimulationBackend BackendFor(SimulationMode mode, VehicleOrigin origin) {
    return mode==SimulationMode::Gt4 || (mode==SimulationMode::Hybrid && origin==VehicleOrigin::Gt4)
        ? SimulationBackend::Gt4 : SimulationBackend::Gt2;
}
constexpr const char* SimulationModeLabel(SimulationMode mode) {
    return mode==SimulationMode::Gt4 ? "GT4" : mode==SimulationMode::Hybrid ? "Hybrid" : mode==SimulationMode::Street ? "Danger to Manifold" : "GT2";
}
// The F10 menu's order: the two that need no GT4 data come first.
constexpr SimulationMode StepSimulationMode(SimulationMode mode, int direction) {
    constexpr SimulationMode order[] = {SimulationMode::Gt2, SimulationMode::Street, SimulationMode::Gt4, SimulationMode::Hybrid};
    int at = 0;
    while (order[at] != mode) ++at;
    return order[(at + (direction < 0 ? 3 : 1)) % 4];
}
// GT4 courses use native GT4 AI; converted GT2 courses keep their host route driver.
// Availability is supplied by the race adapter, not by the presence of exported assets.
constexpr bool CanUseSimulationMode(SimulationMode mode, bool gt4AdapterReady) {
    return mode==SimulationMode::Gt2 || mode==SimulationMode::Street || gt4AdapterReady;
}
}

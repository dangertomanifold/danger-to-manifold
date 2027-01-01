#pragma once

namespace gt2game {
inline bool aiCatchUp = false; // the original "rubber band"; off by default here, the modern AI races without it
inline bool AiCatchUpEnabled() { return aiCatchUp; }
inline int cpuLevel = 1; // the opponents: game/sim/cpu_variation.h CpuLevel
inline constexpr const char* kCpuLevels[] = {"Easy", "Normal", "Hard"};
inline int backyardEvents = 1; // random events of the Backyard Mods (gt2formats/backyard_events.h): 0 off, 1 normal, 2 chaos
inline bool fuelUse = true; // the player's garage car burns fuel in races and starts the next one with what is left (game/career/fuel_tank.h)
inline int consumptionUnit = 1; // of the consumption beside the gauges: 0 = not shown, 1 = l/100 km, 2 = UK mpg, 3 = US mpg
inline bool tyreHeat = true;    // tyres warm up, overheat and cool down: game/sim/tyre_heat.h, for the player only
inline bool tyreDegrees = true; // the figures beside the tyres of the HUD
inline int racingLine = 0; // ours: the line ahead of the player (racing_line.h): 0 off, 1 only where to brake, 2 all of it
inline bool yellowFlags = true; // the marshals: reduced power and no overtaking at an accident (game/sim/race_flags.h)
}

#pragma once

namespace gt2game {
inline bool aiCatchUp = false; // the original "rubber band"; off by default here, the modern AI races without it
inline bool AiCatchUpEnabled() { return aiCatchUp; }
inline bool cpuVariation = true; // "CPU Variation": the persona AI layer with race craft (default on)
inline int backyardEvents = 1; // random events of the Backyard Mods (gt2formats/backyard_events.h): 0 off, 1 normal, 2 chaos
inline bool fuelUse = true; // the player's garage car burns fuel in races and starts the next one with what is left (game/career/fuel_tank.h)
inline int consumptionUnit = 1; // of the consumption beside the gauges: 0 = not shown, 1 = l/100 km, 2 = UK mpg, 3 = US mpg
inline bool yellowFlags = true; // the marshals: reduced power and no overtaking at an accident (game/sim/race_flags.h)
inline bool CpuVariationEnabled() { return cpuVariation; }
}

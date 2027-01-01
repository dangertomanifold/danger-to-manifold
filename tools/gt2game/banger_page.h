#pragma once
// The Banger Cup's two pages, without a window: the scrutineer's list before the start, where the parts everybody must have can be
// fitted on the spot, and what was left of the car after the last lap.
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "event_card.h"

namespace gt2game {
struct BangerPage {
    struct Group { const char *name, *course; int power, laps; bool won = false; };
    struct Check { std::string what, state; int price = 0; bool ok = false, free = false; }; // price: what fitting it costs; 0, not free and not ok = the car stays out
    std::array<Group, 2> groups;
    int group = 0;                 // the car's own; Group::power: PS, the border between the two
    std::vector<Check> checks;
    EventCardInfo race;            // the course, the field, the prizes
    int home = 0;                  // for everybody who reaches the finish
    std::string car;
    int money = 0, selected = 0;   // 0 start, 1 leave
    int rivals = -1;               // race_options.h cpuLevel
    bool Out() const { for (const auto& c : checks) if (!c.ok && !c.price && !c.free) return true; return false; }
    int Bill() const { int sum = 0; for (const auto& c : checks) sum += c.ok ? 0 : c.price; return sum; }
    int Missing() const { int n = 0; for (const auto& c : checks) n += !c.ok; return n; }
    std::vector<uint32_t> Draw() const; // 1280 x 720
};
struct BangerResult {
    struct Event { int lap; std::string what, effect; bool bad = true; };
    struct Part { std::string name; double before = 0, after = 0; }; // worn, 0..1
    std::string car;
    int place = 0, prize = 0, home = 0, money = 0, laps = 5, done = 5; // place 0 = it never got there
    bool gaveUp = false;           // it ran, but nobody drove it on
    std::vector<Event> events;
    std::vector<Part> parts;
    std::vector<uint32_t> Draw() const;
};
} // namespace gt2game

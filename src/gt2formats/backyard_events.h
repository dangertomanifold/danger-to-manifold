#pragma once
// Random events in the backyard. ONE FILE FOR ALL OF THEM: a new event is one more row of kEvents below, nothing else has to be
// written. The page (tools/gt2game/backyard_page.cpp) shows a row as a window with at most two choices, rolls the dice once and keeps the result
// with the car (career::history::KeepLoose). Whatever goes wrong is small, is put right for kPutRight on the same page and never ruins a car.
// Plain ASCII, up to 150 characters a text; the tests check it. Brands are parodies: Carliing, Gregggs, Halfrauds, WD-41.
#include <cstdint>

#include "gt2formats/backyard_mods.h"
#include "gt2formats/garage_words.h"

namespace gt2::backyard {
constexpr int kEventMods = kMods + 1; // the mods and the part worn tyres (the page's last row)
constexpr int kPutRight = 15;         // $
enum EventLevel : int { kEventsOff, kEventsNormal, kEventsChaos, kEventLevels };
constexpr int kEventChance[kEventLevels] = {0, 20, 50}; // per cent of the fittings

// What can be wrong with a car afterwards. The numbers are per cent.
enum Trouble : int { kFine, kWeak, kRattle, kBadBrakes, kTroubles };
struct TroubleWords { const char *name, *text; int power, shake, brakes; };
inline constexpr TroubleWords kTrouble[kTroubles] = {
    {"", "", 0, 0, 0},
    {"Down on power", "It works against you now. A little.", 5, 0, 0},
    {"Something rattles", "It shakes at speed. The rattle is free.", 0, 45, 0},
    {"Weak brakes", "Something is not as tight as it was. Brake early.", 0, 0, 25},
};
// What a mod does when it went on backwards, in the order of Mod, the tyres last.
inline constexpr Trouble kBackwards[kEventMods] = {
    kWeak, kWeak, kWeak, kWeak, kWeak, kWeak, kWeak, kRattle, kRattle, kRattle, kWeak, kBadBrakes, kWeak, kWeak, kRattle, kWeak, kRattle,
    kRattle, kWeak, kWeak, kRattle, kWeak, kRattle, kWeak, kWeak, kBadBrakes, kRattle,
};

enum When : int { kBeforeFitting, kAfterFitting };
enum Price : int { kFree = 0, kFullPrice = -1, kHalfPrice = -2 }; // of the mod, before it is fitted; or so many dollars
struct Choice {
    const char* label;
    int cost;                // a Price or dollars
    int odds;                // per cent that it goes wrong
    bool later;              // nobody knows until the next race
    bool backwards;          // the trouble is kBackwards of the mod; otherwise a rattle or the brakes, by the dice
    words::Say good, bad;    // what is said; empty = no second window. With `later` only `good` is shown, it gives nothing away
};
struct Event {
    const char* title;
    When when;
    uint32_t mods;           // the mods it can happen to, Bit(mod) each; the tyres are Bit(kMods)
    words::Say text;
    Choice choices[2];
};
constexpr uint32_t kAnyMod = ~0u;

inline constexpr Event kEvents[] = {
    {"HOLD MY BEER", kBeforeFitting, kAnyMod,
     {{"Your mate is here with a Carliing. \"Hold my beer, I've done this loads of times. Half price.\"",
       "\"You're doing it wrong,\" says your mate. \"Hold my beer. I'll do it for half.\"",
       "Your mate puts down his Gregggs. \"Give me that. Half price and you hold the beer.\"",
       "\"I saw a video about this,\" says your mate and hands you his Carliing. \"Half price, mate.\""}},
     {{"Let him", kHalfPrice, 30, false, true,
       {{"It's on. It works. You are both surprised.", "Done in ten minutes. He wants his beer back. It's empty.", "Perfect job. He will talk about it until March.", "It's on, and only one plaster was needed."}},
       {{"He put it on backwards. \"That's how they do it in Germany.\"", "It's on backwards. The arrow was only a suggestion, he says.", "Backwards. And he has left. With your 10 mm socket.", "He fitted it back to front, upside down, and with great confidence."}}},
      {"Do it myself", kFullPrice, 0, false, false, {}, {}}}},

    {"3 BOLTS LEFT", kAfterFitting, kAnyMod,
     {{"All done. There are 3 bolts left on the floor. \"Probably not needed.\"",
       "Everything is back together. 3 bolts are not. \"Spares,\" you say. Nobody believes it.",
       "You sweep up and find 3 bolts. The car had them this morning.",
       "3 bolts left over. That makes the car lighter, so it's a tuning part. Right?"}},
     {{"Take it apart", 15, 0, false, false,
       {{"Found where they go. You never speak of this again.", "Two were for the mod. The third is from a washing machine.", "They were quite needed, as it turns out.", "All in. A bit of WD-41 and nobody will know."}}, {}},
      {"Drive it", kFree, 40, true, false,
       {{"The bolts go in the ashtray, with the others.", "What's the worst that could happen?", "That's the spirit. Radio up, so you don't hear it.", "Three bolts lighter. Off you go."}}, {}}}},
};
constexpr int kEventCount = int(sizeof kEvents / sizeof kEvents[0]);
inline constexpr words::Say kPutRightWords = {{"Put right. It took four minutes and one swear word.", "Fixed. Righty tighty, lefty loosey. Who knew?", "All as it should be. Well, as it was.", "Sorted. Nobody saw anything."}};

constexpr uint32_t EventDice(uint32_t carId, int mod, uint32_t day, uint32_t which) { // the same after a reload: the day and the car decide
    uint32_t h = carId * 0x9E3779B1u ^ uint32_t(mod + 1) * 0x85EBCA77u ^ (day + 1) * 0xC2B2AE3Du ^ which * 0x27D4EB2Fu;
    h = (h ^ h >> 15) * 0x2C1B3C6Du, h = (h ^ h >> 12) * 0x297A2D39u;
    return h ^ h >> 15;
}
struct OddFit { int power = 0, shake = 0, brakes = 0; };
constexpr void AddTrouble(OddFit& o, int trouble) { // several at once stay bearable
    if (trouble <= kFine || trouble >= kTroubles) return;
    const auto& t = kTrouble[trouble];
    o.power = o.power + t.power > 10 ? 10 : o.power + t.power, o.brakes = o.brakes + t.brakes > 35 ? 35 : o.brakes + t.brakes;
    if (t.shake > o.shake) o.shake = t.shake;
}
// The event for this fitting, or -1. `last` is the one before, which never comes twice in a row.
constexpr int EventFor(uint32_t carId, int mod, uint32_t day, int level, int last) {
    if (level <= kEventsOff || level >= kEventLevels || int(EventDice(carId, mod, day, 0) % 100) >= kEventChance[level]) return -1;
    for (int i = 0, first = int(EventDice(carId, mod, day, 1) % uint32_t(kEventCount)); i < kEventCount; i++) {
        const int e = (first + i) % kEventCount;
        if (e != last && kEvents[e].mods >> mod & 1) return e;
    }
    return -1;
}
constexpr Trouble TroubleOf(const Choice& c, int mod, uint32_t carId, uint32_t day) { // kFine: it went well
    if (int(EventDice(carId, mod, day, 2) % 100) >= c.odds) return kFine;
    return c.backwards ? kBackwards[mod] : Trouble(kRattle + EventDice(carId, mod, day, 3) % 2);
}
} // namespace gt2::backyard

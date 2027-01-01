#pragma once
// Lines from films at the moments they fit: over the picture (tools/gt2game/achievement_toast.h) or under the place on the results.
// Only one at a time, and most of them not every time, so that they stay a surprise. They are quotes: no language translates them.
// What has been said before is kept as notes in the achievements' store.
#include <cstdint>
#include <optional>
#include <string>

namespace gt2::career {
struct GarageCar;

namespace lines {
enum Id {
    kAlmost, kFirstOrLast, kSerious, kInch, kMoney,                          // the results; the first and kInch also after a drag race
    kTooSoon, kGranny, kQuarter, kTenSecond, kAfford, kRoads,
    kNeedForSpeed, kIAmSpeed, kHouston, kFlesh, kShallNotPass, kHasta, kBack, kFriend,
    kCount
};
inline bool on = true;                            // F10

const char* Text(int id);
// Asks for a line over the picture. False when it is not its turn: another one was there a moment ago, or this one was the last time.
bool Say(int id);
bool SayOnce(int id, const std::string& about);   // once for each car or the like
std::optional<int> Take();                        // the one to show now
void Comment(std::string text);                   // another remark for the same place, not from a film: always, whatever F10 says
std::optional<std::string> TakeComment();
inline int onResults = 0;                         // counts the lines on the results page: one over the picture then goes away

// Under the place on the results. `gap`: seconds between the first two, < 0 = not known. `bigPrize`: PrizeIsBig.
std::string AfterRace(int place, int cars, double gap = -1, bool bigPrize = false);
bool PrizeIsBig(int64_t prize, int64_t moneyBefore);
void AfterQuarter(int32_t ms, const std::string& car); // a run down the strip that reached the end
void AfterDuel(bool won, bool red, int32_t behindMs);  // behindMs: between the two, whoever won
void Bought(const GarageCar& car, int64_t price);
void Reset();                                     // for the tests: nothing waits, nothing was said
inline constexpr int32_t kCloseDuelMs = 300;      // also of the achievement
} // namespace lines
} // namespace gt2::career

#include "game/career/movie_lines.h"

#include <chrono>
#include <cstdio>
#include <iterator>
#include <random>
#include <utility>

#include "game/career/achievements.h"
#include "game/career/career_state.h"

namespace gt2::career::lines {
namespace {
using Clock = std::chrono::steady_clock;
struct Info { const char *key, *text; int every; }; // every: 2 = the first time, the third, the fifth...
constexpr Info kInfos[] = {
    {"almost", "Dude, I almost had you", 1},
    {"first-or-last", "If you ain't first, you're last", 1},
    {"serious", "Why so serious?", 1},
    {"inch", "It doesn't matter if you win by an inch or a mile", 1},
    {"money", "Show me the money!", 2},
    {"too-soon", "Too soon, junior", 2},
    {"granny", "Granny shifting, not double clutching like you should", 2},
    {"quarter", "I live my life a quarter mile at a time", 1},
    {"ten-second", "You owe me a 10-second car", 1},
    {"afford", "More than you can afford, pal", 3},
    {"roads", "Where we're going, we don't need roads", 2},
    {"need-for-speed", "I feel the need, the need for speed", 1},
    {"i-am-speed", "I am speed", 1},
    {"houston", "Houston, we have a problem", 1},
    {"flesh-wound", "It's just a flesh wound", 2},
    {"shall-not-pass", "You shall not pass!", 2},
    {"hasta", "Hasta la vista, baby", 1},
    {"back", "I'll be back", 2},
    {"friend", "Say hello to my little friend", 1},
};
static_assert(std::size(kInfos) == kCount);
constexpr auto kQuiet = std::chrono::seconds(20), kStale = std::chrono::seconds(15);
std::optional<int> waiting;
std::optional<std::string> comment;
std::optional<Clock::time_point> last;

bool Turn(int id) { // counts the occasion
    const std::string note = std::string("line-") + kInfos[id].key;
    const int before = int(feats::Note(note));
    feats::SetNote(note, before + 1);
    return before % kInfos[id].every == 0;
}
bool Quiet() { return last && Clock::now() - *last < kQuiet; }
void Put(int id) {
    waiting = id, last = Clock::now();
    std::printf("film line: %s\n", kInfos[id].text);
}
} // namespace

const char* Text(int id) { return id >= 0 && id < kCount ? kInfos[id].text : ""; }

bool Say(int id) {
    if (!on || id < 0 || id >= kCount || Quiet() || !Turn(id)) return false;
    Put(id);
    return true;
}
bool SayOnce(int id, const std::string& about) {
    if (!on || id < 0 || id >= kCount || Quiet()) return false; // it is asked again
    const std::string note = std::string("line-") + kInfos[id].key + '-' + about;
    if (feats::Note(note) > 0) return false;
    feats::SetNote(note, 1);
    Put(id);
    return true;
}
std::optional<int> Take() {
    const auto id = std::exchange(waiting, std::nullopt);
    return id && on && Clock::now() - *last < kStale ? id : std::nullopt;
}

static std::string Remark(int place, int cars, double gap, bool bigPrize) {
    if (!on || place < 1) return "";
    if (place == 1) {
        if (bigPrize && Turn(kMoney)) return Text(kMoney);
        return cars != 1 && gap >= 0 && gap < .5 ? Text(kInch) : "";
    }
    if (place == cars) return Text(kSerious);
    static std::minstd_rand dice(uint32_t(Clock::now().time_since_epoch().count() / 1000));
    return Text((dice() >> 8 & 1) ? kAlmost : kFirstOrLast);
}
void Comment(std::string text) { comment = std::move(text), waiting.reset(), last = Clock::now(); } // and no film line right after it
std::optional<std::string> TakeComment() { return std::exchange(comment, std::nullopt); }

std::string AfterRace(int place, int cars, double gap, bool bigPrize) {
    std::string text = Remark(place, cars, gap, bigPrize);
    if (!text.empty()) waiting.reset(), last = Clock::now(), ++onResults; // never two at once
    return text;
}
bool PrizeIsBig(int64_t prize, int64_t moneyBefore) { return prize >= 10000 || (prize >= 3000 && prize * 2 >= moneyBefore); }

void AfterQuarter(int32_t ms, const std::string& car) {
    if (!on) return;
    const int runs = int(feats::Note("line-runs")) + 1;
    feats::SetNote("line-runs", runs);
    if (!(ms > 0 && ms < 11000 && SayOnce(kTenSecond, car)) && runs % 10 == 0) Say(kQuarter);
    feats::Save();
}
void AfterDuel(bool won, bool red, int32_t behindMs) {
    if (!red && behindMs < kCloseDuelMs) Say(won ? kInch : kAlmost);
}
void Bought(const GarageCar& car, int64_t price) {
    const int kg = car.weightDrive & 0x1FFF;
    if (price > 0 && price <= 6000 && kg > 0 && kg <= 850) Say(kFriend), feats::Save();
}
void Reset() { waiting.reset(), comment.reset(), last.reset(); }
} // namespace gt2::career::lines

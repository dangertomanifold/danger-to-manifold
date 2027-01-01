#pragma once
// Achievements, the jokes among them hidden until they are done. The store is a small text file beside the saves, one for all careers; what
// counts towards them (blow-offs, repairs, last places...) is kept there by name.
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace gt2::career {
struct CareerState;
struct GarageCar;

namespace feats {

enum Id {
    kFirstBlood, kCleanSweep, kPhotoFinish, kLastToFirst, kUnderdog, kSleeper, kLongHaul, kLicensed,
    kTenSecond, kAlmost, kStreetKing, kSideways,
    kBaseline, kDoItYourself, kDoubleUp, kBigTurbo, kCarbLife, k500Club, kBudgetBoost,
    kBarnFind, kTrustMe, kNotToday, kHardBargain, kLimpHome, kMoneyShift, kGoodAsNew,
    kPetrolhead, kEuroTrip, kHighMiler, kCompletionist,
    kRanWhenParked, kRollingCoal, kAllShow, kSundayDriver, kBestFriend, kCheckEngine, kStuTuTu, kParticipation, kPolish, kNoFuel, kWrongTool, kOneMorePull,
    kSellerNice, kBald, kDearShift, kRacingR,
    kNoAbs, // at the end of the hidden ones
    kCount
};
struct Info {
    const char* key;  // in the store: never changes
    const char* name;
    const char* how;
    int category;     // of kCategories
    int target = 1;   // more than 1: it is counted
    const char* unit = "";
};
inline constexpr const char* kCategories[] = {"RACING", "DRAG & DRIFT", "TUNING", "USED CARS", "COLLECTION", "FOR THE LULZ"};
inline constexpr int kCategoryCount = 6, kLulz = 5; // the last one is the hidden one
const Info& Of(int id);
inline bool Hidden(int id) { return Of(id).category == kLulz; }

void SetStore(const std::filesystem::path& path); // without a path it lives in memory
bool Has(int id);
int Unlocked();                                   // how many
int Unlocked(int category);
int Total(int category);
double Progress(int id);                          // towards its target
bool Unlock(int id);                              // true when it is new
void Reach(int id, double value);                 // its progress is at least this
void Add(int id, double by = 1);
void Restart(int id);                             // a row was broken: from zero, unless it is done
// Notes of our own about a car or a purchase, by any name without blanks.
double Note(const std::string& name);
void SetNote(const std::string& name, double value);
std::string CarNote(const char* what, const GarageCar& car);
void Save();                                      // the counters; an unlocked one is written at once
std::optional<int> Take();                        // the next one to announce, oldest first

// What the race's view saw.
struct Race {
    bool seen = false;      // false: nothing was watched (a replay, a run without a window)
    int startPlace = 0;     // 1 = first
    int cars = 0;
    bool close = false;     // the next car was less than .1 s behind the winner
    bool fuelled = false;   // the crew filled the tank
    double gap = -1;        // seconds between the first two over the line, < 0 = not seen
    double topKmh = 0;
    bool broke = false;     // a part of the player's car gave up
    bool lamp = false;      // the engine lamp was on at the end
    bool limp = false;      // ... in limp mode
    double km = 0;
};
// ... and what the career knows about the car and the field. `place` 0 = not finished.
struct Result {
    Race race;
    int place = 0;
    bool own = true;        // the player drove most of it
    bool diesel = false, carburettor = false, backyard = false, bald = false, wornOutAggressive = false;
    int power = 0;
    std::vector<int> rivals; // their power
    int racesBefore = 0;    // of this car, in the player's hands
};
void AfterRace(const Result& r, const GarageCar& car);
void AfterPull(double power, double stockPower, bool ownAdvanced); // a pull on the dyno; the last: a map of the player's own, in Advanced, that does not knock
void AfterPurchase(const GarageCar& car, bool spares, bool hiddenFault, bool faults, bool haggled);
void Spent(const GarageCar& car, int money, bool style); // rims and styling, or the engine
void Garage(const CareerState& state, const std::vector<std::string>& makes, int turboStage); // looked at from the menus
} // namespace feats
} // namespace gt2::career

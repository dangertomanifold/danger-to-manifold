#include "game/career/achievements.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <deque>
#include <fstream>
#include <map>
#include <mutex>
#include <set>
#include <sstream>

#include "game/career/car_history.h"
#include "game/career/career_state.h"

namespace gt2::career::feats {
namespace {
constexpr Info kInfos[] = {
    {"first-blood", "First Blood", "Win your first race", 0},
    {"clean-sweep", "Clean Sweep", "Win every race of one championship", 0},
    {"photo-finish", "Photo Finish", "Win by less than 0.1 s", 0},
    {"last-to-first", "From Last to First", "Win from last place on the grid", 0},
    {"underdog", "Underdog", "Win with the least powerful car", 0},
    {"sleeper", "Sleeper", "Beat a 300+ hp rival in a diesel", 0},
    {"long-haul", "Long Haul", "Finish a race with a pit stop for fuel", 0},
    {"licensed", "Licensed to Drive", "Earn every licence", 0, 6},
    {"ten-second", "10 Second Car", "Run the quarter mile in under 11 s", 1},
    {"almost", "Almost Had You", "Lose a drag race by less than 0.3 s", 1},
    {"street-king", "Street King", "Win 10 drag races", 1, 10},
    {"sideways", "Sideways", "Set the best score of a drift contest", 1},
    {"baseline", "Baseline", "Do your first dyno pull", 2},
    {"do-it-yourself", "Do It Yourself", "Make your own map without knock", 2},
    {"double-up", "Double Up", "Double the stock power of a car", 2},
    {"big-turbo", "Big Turbo Club", "Fit a Stage 4 turbo", 2},
    {"carb-life", "Carb Life", "Win a race in a car with carburettors", 2},
    {"500-club", "500 Club", "Measure more than 500 hp", 2},
    {"budget-boost", "Budget Boost", "Win in a car with a Backyard Mod", 2},
    {"barn-find", "Barn Find", "Win in a car sold as Spares or Repair", 3},
    {"trust-me", "Trust Me, Bro", "Buy a car with a hidden fault", 3},
    {"not-today", "Not Today", "Scan out a hidden fault and walk away", 3},
    {"hard-bargain", "Hard Bargain", "Haggle a price down and buy the car", 3},
    {"limp-home", "Limp Home", "Reach the finish in limp mode", 3},
    {"money-shift", "Money Shift", "Kill an engine on the Aggressive map", 3},
    {"good-as-new", "Good as New", "Fix every fault of a beater", 3},
    {"petrolhead", "Petrolhead", "Have 10 cars in the garage", 4, 10},
    {"euro-trip", "Euro Trip", "Own cars of 5 European makes", 4, 5},
    {"high-miler", "High Miler", "Race 1,000 km in one car", 4, 1000, " km"},
    {"completionist", "Completionist", "Unlock everything else", 4, kCount - 1},
    {"ran-when-parked", "It Ran When Parked", "Break a used car in its first race", 5},
    {"rolling-coal", "Rolling Coal", "Hide a rival in your diesel smoke", 5},
    {"all-show", "All Show, No Go", "Spend more on looks than on tuning", 5},
    {"sunday-driver", "Sunday Driver", "Finish a race, never above 100 km/h", 5},
    {"best-friend", "Mechanic's Best Friend", "Repair the same car 10 times", 5, 10},
    {"check-engine", "Check Engine? What Engine?", "Race 100 km with the engine light on", 5, 100, " km"},
    {"stu-tu-tu", "Stu-Tu-Tu", "Set off the blow-off valve 100 times", 5, 100},
    {"participation", "Participation Trophy", "Finish last 10 times", 5, 10},
    {"polish", "Polish the Turd", "Fit Stage 3 panels worth more than the car", 5},
    {"no-fuel", "Fuel? What Fuel?", "Run dry on the last lap", 5},
    {"wrong-tool", "Wrong Tool for the Job", "Enter a drift contest in a diesel", 5},
    {"one-more-pull", "One More Pull", "Do 20 dyno pulls in a row", 5, 20},
    {"seller-nice", "Seller Seemed Nice", "Buy 3 hidden faults in a row", 5, 3},
    {"bald", "Bald Is Beautiful", "Win on completely bald tyres", 5},
    {"dear-shift", "Most Expensive Downshift", "Ignore the money shift warning", 5},
    {"racing-r", "R for Racing", "Ask for reverse at speed, twice", 5},
    {"no-abs", "Absolutely Bad Stopping", "The pedal is not a switch: 3 lock-ups, then the grass", 5},
};
static_assert(std::size(kInfos) == kCount);

std::recursive_mutex mutex; // the race's view and the menus are one thread today; nothing here is worth a crash if that changes
std::filesystem::path storePath;
std::array<bool, kCount> done{};
std::array<double, kCount> progress{};
std::map<std::string, double> notes;
std::deque<int> waiting;
bool dirty = false;

int Find(const std::string& key) {
    for (int i = 0; i < kCount; i++) if (key == kInfos[i].key) return i;
    return -1;
}
void Write() {
    dirty = false;
    if (storePath.empty()) return;
    const auto fresh = std::filesystem::path(storePath).concat(".new");
    {
        std::ofstream out(fresh, std::ios::trunc);
        for (int i = 0; i < kCount; i++) if (done[size_t(i)] || progress[size_t(i)] > 0) out << (done[size_t(i)] ? "done " : "at ") << kInfos[i].key << ' ' << progress[size_t(i)] << '\n';
        for (const auto& [name, value] : notes) out << "note " << name << ' ' << value << '\n';
        if (!out.flush()) return void(std::printf("achievements: %s cannot be written\n", fresh.string().c_str()));
    }
    std::error_code error; // the old file stays whole until the new one is
    std::filesystem::rename(fresh, storePath, error);
    if (error) std::printf("achievements: %s\n", error.message().c_str());
}
} // namespace

const Info& Of(int id) { return kInfos[size_t(std::clamp(id, 0, int(kCount) - 1))]; }

void SetStore(const std::filesystem::path& path) {
    const std::lock_guard lock(mutex);
    storePath = path, done = {}, progress = {}, dirty = false;
    notes.clear(), waiting.clear();
    std::ifstream in(path);
    for (std::string line; std::getline(in, line);) {
        std::istringstream words(line);
        std::string what, name;
        double value = 0;
        if (!(words >> what >> name >> value)) continue;
        if (what == "note") notes[name] = value;
        else if (const int id = Find(name); id >= 0) progress[size_t(id)] = value, done[size_t(id)] = what == "done";
    }
}
bool Has(int id) { return id >= 0 && id < kCount && done[size_t(id)]; }
int Unlocked() { return int(std::ranges::count(done, true)); }
int Unlocked(int category) {
    int n = 0;
    for (int i = 0; i < kCount; i++) n += done[size_t(i)] && kInfos[i].category == category;
    return n;
}
int Total(int category) { return int(std::ranges::count(kInfos, category, &Info::category)); }
double Progress(int id) { return id == kCompletionist ? Unlocked() - Has(id) : Has(id) ? Of(id).target : std::min(progress[size_t(id)], double(Of(id).target)); }

bool Unlock(int id) {
    const std::lock_guard lock(mutex);
    if (id < 0 || id >= kCount || done[size_t(id)]) return false;
    done[size_t(id)] = true, progress[size_t(id)] = Of(id).target;
    waiting.push_back(id);
    std::printf("achievement: %s\n", Of(id).name);
    if (id != kCompletionist && Unlocked() == kCount - 1) Unlock(kCompletionist);
    Write();
    return true;
}
void Reach(int id, double value) {
    const std::lock_guard lock(mutex);
    if (Has(id) || value <= progress[size_t(id)]) return;
    progress[size_t(id)] = value, dirty = true;
    if (value >= Of(id).target - 1e-9) Unlock(id);
}
void Add(int id, double by) { Reach(id, progress[size_t(id)] + by); }
void Restart(int id) {
    const std::lock_guard lock(mutex);
    if (!Has(id) && progress[size_t(id)] > 0) progress[size_t(id)] = 0, dirty = true;
}
double Note(const std::string& name) {
    const std::lock_guard lock(mutex);
    const auto it = notes.find(name);
    return it == notes.end() ? 0 : it->second;
}
void SetNote(const std::string& name, double value) {
    const std::lock_guard lock(mutex);
    if (Note(name) != value) notes[name] = value, dirty = true;
}
std::string CarNote(const char* what, const GarageCar& car) { return std::string(what) + '-' + std::to_string(car.config.word7E); }
void Save() {
    const std::lock_guard lock(mutex);
    if (dirty) Write();
}
std::optional<int> Take() {
    const std::lock_guard lock(mutex);
    if (waiting.empty()) return std::nullopt;
    const int id = waiting.front();
    waiting.pop_front();
    return id;
}

void AfterRace(const Result& r, const GarageCar& car) {
    Restart(kOneMorePull);
    if (r.place > 0 && r.own) {
        const int cars = std::max(r.race.cars, int(r.rivals.size()) + 1);
        const bool won = r.place == 1 && cars > 1;
        if (won) {
            Unlock(kFirstBlood);
            if (r.race.seen && r.race.close) Unlock(kPhotoFinish);
            if (r.race.seen && r.race.startPlace == cars) Unlock(kLastToFirst);
            if (r.power > 0 && !r.rivals.empty() && std::ranges::all_of(r.rivals, [&](int p) { return p > r.power; })) Unlock(kUnderdog);
            if (r.diesel && std::ranges::any_of(r.rivals, [](int p) { return p >= 300; })) Unlock(kSleeper);
            if (r.carburettor) Unlock(kCarbLife);
            if (r.backyard) Unlock(kBudgetBoost);
            if (r.bald) Unlock(kBald);
            if (Note(CarNote("spares", car)) > 0) Unlock(kBarnFind);
        }
        if (cars > 1 && r.place == cars) Add(kParticipation);
        if (r.race.seen) {
            if (r.race.fuelled) Unlock(kLongHaul);
            if (r.race.limp) Unlock(kLimpHome);
            if (r.race.topKmh > 0 && r.race.topKmh <= 100) Unlock(kSundayDriver);
        }
    }
    if (r.race.seen && r.race.lamp) Add(kCheckEngine, r.race.km);
    if (r.race.seen && r.race.broke && !r.racesBefore && Note(CarNote("used", car)) > 0) Unlock(kRanWhenParked);
    if (r.wornOutAggressive) Unlock(kMoneyShift);
    double km = 0; // without what it came with
    for (const auto& e : history::Of(car)) if (e.kind == history::Entry::kRace) km += e.value / 10.0;
    Reach(kHighMiler, km);
    Save();
}

void AfterPull(double power, double stockPower, bool ownAdvanced) {
    Unlock(kBaseline);
    if (power > 500) Unlock(k500Club);
    if (stockPower > 0 && power >= 2 * stockPower) Unlock(kDoubleUp);
    if (ownAdvanced) Unlock(kDoItYourself);
    Add(kOneMorePull);
    Save();
}

void AfterPurchase(const GarageCar& car, bool spares, bool hiddenFault, bool faults, bool haggled) {
    SetNote(CarNote("used", car), 1);
    if (spares) SetNote(CarNote("spares", car), 1);
    if (spares || faults) SetNote(CarNote("beater", car), 1);
    if (haggled) Unlock(kHardBargain);
    if (hiddenFault) Unlock(kTrustMe), Add(kSellerNice);
    else Restart(kSellerNice);
    Save();
}

void Spent(const GarageCar& car, int money, bool style) {
    if (money <= 0) return;
    const std::string looks = CarNote("looks", car), engine = CarNote("engine", car);
    SetNote(style ? looks : engine, Note(style ? looks : engine) + money);
    if (Note(looks) >= 2000 && Note(looks) > Note(engine)) Unlock(kAllShow); // one sticker is no show
    Save();
}

void Garage(const CareerState& state, const std::vector<std::string>& makes, int turboStage) {
    static const std::set<std::string> europe{"Alfa Romeo", "Alfa", "Aston Martin", "Audi", "BMW", "Citroen", "Citroën", "Fiat", "Ford (Europe)", "Jaguar", "Lancia", "Lister", "Lotus",
                                              "Mercedes-Benz", "Mercedes", "MG", "Mini", "Opel", "Peugeot", "Porsche", "Renault", "Rover", "RUF", "Ruf", "Seat", "SEAT", "TVR", "Vauxhall",
                                              "Venturi", "Volkswagen", "VW", "Volvo", "Skoda", "Triumph", "Pagani", "AC", "Alpine", "Bentley", "Caterham", "Ginetta", "Marcos", "Bugatti"};
    Reach(kPetrolhead, state.garage.count);
    std::set<std::string> owned;
    for (const std::string& m : makes) if (europe.contains(m)) owned.insert(m);
    Reach(kEuroTrip, double(owned.size()));
    if (turboStage >= 4) Unlock(kBigTurbo);
    int licences = 0;
    for (const auto& licence : state.licences) licences += std::ranges::all_of(licence, [](const LicenceTestRecord& t) { return reinterpret_cast<const uint8_t*>(&t)[1] != 0; });
    Reach(kLicensed, licences);
    Save();
}
} // namespace gt2::career::feats

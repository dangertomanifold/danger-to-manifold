#pragma once
// The used-car adverts: a hundred private sellers with their mileage, wear, the last owner's modifications and their lies. Each
// advert stands for a few days and gives way to another, so that some are new every day; the same day always gives the same ones.
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "game/career/career_state.h"
#include "game/career/garage.h"
#include "gt2formats/car_wear.h"

namespace gt2::career {

struct AdvertCar { // what can turn up
    uint32_t id = 0;
    std::string name;
    int year = 0;
    int price = 0, used = 0; // new, a typical used one
    bool own = false;        // one of our own cars: they turn up more often
};

struct Advert {
    uint32_t number = 0; // of the advert, for good
    uint32_t carId = 0;
    std::string name, words;
    int year = 0, km = 0, price = 0, power = 0;
    int paint = 0;              // index in the car's paint list
    std::vector<int> parts;     // the shops' numbering, in the order they were fitted
    std::vector<int> backyard;  // what he did to it himself (backyard::Mod), only to a beater
    wear::Wear wear;            // the buyer sees it after an inspection
    double mapped = 0;          // the last owner's dyno map: its share of the way from the base map to the best one, 0 = none
    GarageCar car{};            // as it stands there, without its map
    int since = 0, realKm = 0;  // days in the paper; km that the clock has forgotten when it is more than `km`
    bool spares = false;        // spares or repair: the engine is dead (wear::NoStart)
    bool modded = false, tinkered = false; // parts or backyard mods; only the latter. Both known before `ready`
    bool honest = true, erased = false; // erased: he cleared the fault codes before you came
    int asked = 0;              // what the paper says; `price` is lower once he has given way
    bool firm = false;          // he has said his last word
    chassis::Wear chassis;      // its tyres and brakes: anybody can see them
    bool answer = false;        // to the player's own WANTED advert
    bool ready = false;         // Complete() has built the car: parts, backyard, words, power and car
};

inline constexpr int kAdverts = 100, kInspection = 200;

// The adverts of `day`, the newest first, without the ones already answered (AdvertSold). Quick: only what the list shows; the car behind an advert
// is built when it is looked at.
std::vector<Advert> AdvertsOn(uint32_t day, const std::vector<AdvertCar>& cars, const CareerData& data);
bool Complete(Advert& advert, const CareerData& data); // false when there is no such car
// The diagnostic socket of a car with an engine computer: before it the lamp blinks its codes; the makers' own early sockets (Nissan Consult, BMW's round
// plug, VAG's 2x2...) read codes too, but know no mileage; then the common OBD2 one. Year 0 (not known) counts as an early one.
enum class Socket { kBlink, kObd1, kObd2 };
Socket SocketOf(const std::string& name, int year, bool diesel);
const char* SocketName(Socket socket);
// What the buyer's own scanner says at the car, by the age of its electronics: a compression test, blink codes, OBD1 or OBD2. `level` 0 good, 1 odd, 2 bad, 3 not known.
struct ScanLine { std::string text; int level = 0; };
std::vector<ScanLine> ScanOf(const Advert& advert, const CareerData& data); // of a ready one
// Buys: 1 bought, -1 too little money, -2 garage full. Writes the car's history.
int BuyAdvert(GarageBlock& garage, const Advert& advert, uint32_t day, const CareerData& data);
bool AdvertSold(uint32_t number);

// What the player has said to the sellers and put into the paper himself: a text file, one line each, only ever appended. Without a path it lives in memory.
void SetMarketStore(const std::filesystem::path& path);

// Haggling over a ready advert. What the buyer has found out presses the price, above all a liar's; an insult ends it for good.
struct Reply {
    enum Kind { kDeal, kCounter, kNo, kInsulted } kind = kNo;
    std::string words;
};
// What a drive round the block shows: tyres, brakes, clutch, gearbox, suspension... The rest is for the scanner.
std::vector<std::string> FeltOf(const Advert& advert, const CareerData& data);
Reply Haggle(Advert& advert, int offer, bool scanned, bool inspected, const CareerData& data, bool driven = false); // changes the advert's price
bool HungUp(uint32_t number); // he does not talk to the player any more

// The player's own WANTED adverts: within a few days somebody has the car.
struct Wanted { uint32_t serial = 0, carId = 0, day = 0; };
inline constexpr int kWantedPrice = 250, kWantedDays = 14, kWantedAtOnce = 3;
std::vector<Wanted> WantedOn(uint32_t day); // those still in the paper
bool PlaceWanted(GarageBlock& garage, uint32_t carId, uint32_t day); // false: too little money, or too many of them

// A checked used car of a dealer: its first kilometres are under warranty (the arrival in its history says so). Tuning ends it.
inline constexpr int kWarrantyKm = 500;
inline constexpr const char* kWarrantyMark = "warranty";
struct Warranty { int left = 0; const char* lost = nullptr; }; // km; what the owner did to it
Warranty WarrantyOf(const GarageCar& car, const CareerData& data);
// For trying the smoke of a dying turbo: a tuned 330Ci with one is put into the garage and chosen, unless such a car stands there.
bool GiveWornTurbo(GarageBlock& garage, uint32_t day, const CareerData& data);

} // namespace gt2::career

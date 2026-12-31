#pragma once
// What a dealer sells new and what it sells used. The career is set in the days of GT4: the cars of the last four years are new,
// the ones of the two years before stand among the used ones, checked and with few km, each in the colour it wears. Every ten days there are others,
// as in GT2's own used-car lists (they were of a few old Japanese cars only and give way to these). What is older is sold by private people
// (career/adverts.h), and what those do not have, racing cars and collectors' pieces, stands among the dealer's specials.
#include <cstdint>
#include <vector>

#include "game/career/garage.h"
#include "gt2formats/gt_menu.h"

namespace gt2game {

inline constexpr int kNowYear = 2004, kNewYears = 4, kUsedYears = 5;
// GT2 has no year for the cars that were new in its own days, 1999: they are used by now.
constexpr bool SoldNew(int year) { return year > kNowYear - kNewYears; }

constexpr bool SoldUsed(int year) { return !SoldNew(year) && year >= kNowYear - kUsedYears; }

struct UsedOffer {
    bool here = true; // three of five are, at any time
    int km = 0;
    double wear = 0; // of the engine and the clutch
    double coils = 0, injectors = 0; // now and then something the dealer's man has missed: that is what the warranty is for
    int price = 0;
    uint32_t paint = 0; // to be taken modulo the car's paints
};
inline constexpr int kUsedLotDays = 10;

// The road cars GT2 has of the make, also those its dealer does not sell new, and the dealer's own list.
std::vector<uint32_t> DiscCarsOf(const gt2::MenuPages::Dealer& dealer, const gt2::career::CareerData& data, const gt2::MenuPages& pages);
// `price` new and `used` a typical used one; the same day, the same offer.
UsedOffer UsedOfferOf(uint32_t car, int price, int used, uint32_t day);

} // namespace gt2game

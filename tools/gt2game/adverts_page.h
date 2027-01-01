#pragma once
// The used-car adverts on a 1280 x 720 page, without a window (adverts_screen.cpp puts the 3D car into its cell).
#include <cstdint>
#include <functional>
#include <set>
#include <string>
#include <vector>

#include "car_sheet.h"
#include "game/career/adverts.h"
#include "gt2formats/gt_menu.h"

namespace gt2game {
namespace page { struct Canvas; }

// Whether private sellers have such a car; the others, racing cars and collectors' pieces, stand among the specials of their make. `gears` 0 = as on the disc.
bool ForAdverts(const gt2::career::CareerData& data, uint32_t car, const std::string& name, int gears);
std::vector<gt2::career::AdvertCar> AdvertCars(const gt2::career::CareerData& data, const gt2::MenuPages& pages); // what can turn up

class AdvertsPage {
public:
    using PartName = std::function<std::string(uint32_t car, int kind)>;
    AdvertsPage(gt2::career::GarageBlock& garage, uint32_t day, const gt2::career::CareerData& data, const gt2::MenuPages& pages, PartName partName);

    enum Sort { kNewest, kPrice, kYear, kKm, kSorts };
    enum Show { kAll, kBargains, kDream, kModded, kStock, kSpares, kShows }; // under $3,000, over $20,000
    static constexpr int kRows = 8;
    bool Move(int by);
    bool MoveMake(int by); // only one make; wraps
    void NextSort();
    void NextShow();
    void Left() const; // the page is closed
    void Accept();  // asks, then buys; once more gets into the new car
    void MoveOffer(int by); // left and right: below the price; Accept then says it to the seller
    int Offer() const { return offer_; } // 0 = the price itself
    // The player's own WANTED advert: a second list, of every car that can turn up. Up, down and the makes move there, Accept pays for the advert.
    void OpenWanted();
    bool CloseWanted(); // false: the page itself is left
    bool InWanted() const { return wantedOpen_; }
    uint32_t ShownCar() const; // the one in the 3D cell
    static constexpr int kCarH = 206; // the height of its cell, lower than the showroom's: the car's data stands below it
    void UseTexts(const CarTexts* texts) { texts_ = texts; } // the names of the engines
    int ShownPaint() const { return wantedOpen_ || !Current() ? 0 : Current()->paint; }
    void Inspect(); // the player's own scanner, free; once more the mechanic, for a fee: the car's real condition
    bool CanDrive(); // the test drive: no dead car, no offended seller; says why not
    void Driven(bool wholeWay); // back from it: what it showed (RunTestDrive)
    bool Refused() const { return bad_; }
    const gt2::career::Advert* Current() const { return list_.empty() ? nullptr : &adverts_[size_t(list_[size_t(selected_)])]; }
    size_t Listed() const { return list_.size(); }
    const std::vector<gt2::career::Advert>& Adverts() const { return adverts_; } // all; only the ones on the page are complete
    const std::string& Message() const { return message_; }
    std::vector<uint32_t> Draw() const;

private:
    void DrawWanted(page::Canvas& c) const;
    int Facts(page::Canvas& c, int y, uint32_t car, const std::string& name, int year) const; // what it is, from the factory; returns the y below
    void BuildWanted();
    void ReadPaper(); // the adverts of the day
    void Build(uint32_t keep); // the list, after a change of the order or of what is shown
    void Ready();              // builds the cars on the page
    int First() const;
    void Quiet() { message_.clear(), said_.clear(), offer_ = 0, asked_ = bad_ = worn_ = false; }
    gt2::career::GarageBlock& garage_;
    uint32_t day_;
    const gt2::career::CareerData& data_;
    PartName partName_;
    const CarTexts* texts_ = nullptr;
    std::vector<gt2::career::AdvertCar> cars_;
    std::vector<gt2::career::Advert> adverts_;
    std::vector<std::string> makes_; // the first is "All makes"
    std::vector<int> list_;
    int make_ = 0, sort_ = kNewest, show_ = kAll;
    std::set<uint32_t> bought_;
    std::set<uint32_t> seen_;   // scanned on this visit
    int selected_ = 0;
    bool wantedOpen_ = false;
    std::vector<std::string> wantedMakes_;
    std::vector<int> wantedList_; // of cars_
    int wantedMake_ = 0, wantedCar_ = 0, offer_ = 0;
    std::string message_, said_; // what the seller answered
    bool asked_ = false, bad_ = false, worn_ = false;
};

} // namespace gt2game

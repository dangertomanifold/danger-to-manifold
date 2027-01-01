#pragma once
// A showroom of the expansion's cars (the GT4 imports, or our own builds): makes, their cars, and the chosen car with its price.
// Input free of the window, so the checks can drive it; showroom_screen.cpp puts the 3D car into its cell.
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "game/career/garage.h"
#include "game/menu/menu_car.h"
#include "gt2formats/gt_menu.h"
#include "car_sheet.h"
#include "showroom_screen.h"
#include "used_lot.h"

namespace gt2 { class CarColorNames; }
namespace gt2game {

class Showroom {
public:
    enum Sort { kName, kYear, kPower, kPrice, kSorts };
    using Place = ShowroomPlace;
    struct Car {
        uint32_t id = 0;
        std::string name, shortName, make;
        bool gt4 = false; // wears the GT4 badge
        int year = 0, mass = 0, drive = 0, gears = 0, price = 0, power = 0;
        std::vector<uint8_t> paints;
        std::vector<std::string> paintNames;
        std::vector<uint16_t> chips; // the paints' sample colours, 15 bits
        int paint = -1, newPrice = 0; // of a used car: the one it wears
        int km = 0;                   // of a checked used one
        double wear = 0;
    };
    struct Make { std::string name; int cars = 0; };
    static constexpr int kCarX = 800, kCarY = 76, kCarW = 440, kCarH = 290; // the car's cell on the page
    struct Cell { int x = kCarX, y = kCarY, w = kCarW, h = kCarH; };
    // On the turntables of our own garage; its pictures are drawn for just these.
    static constexpr Cell kHallCell{20, 84, 860, 400}, kSalonCell{540, 114, 700, 340}, kSheetCell{kSheetX, kSheetY, kSheetW, kSheetH};

    Showroom(gt2::career::GarageBlock& garage, const gt2::career::CareerData& data, const gt2::MenuPages& pages, bool own, const gt2::MenuPages::Dealer* dealer, const gt2::CarColorNames* colours, const Place& place, uint32_t day = 0);

    bool MoveCar(int by);
    bool MoveMake(int by);  // wraps
    // Our own cars stand in the salons of their makes, behind a hall where the make is chosen.
    bool InHall() const { return inHall_; }
    bool MoveTile(int right, int down);
    void Enter() { inHall_ = false, Quiet(); }
    bool ShowNext(); // the hall's turntable takes the next car of the make
    bool OwnGarage() const { return hall_; }
    // The chosen car on a page of its own (car_sheet.h), where it is bought.
    void UseTexts(const CarTexts* texts) { texts_ = texts; }
    bool OpenSheet(); // false when there is no car
    bool InSheet() const { return sheet_; }
    Cell CarCell() const { return sheet_ ? kSheetCell : !hall_ ? Cell{} : inHall_ ? kHallCell : kSalonCell; }
    bool Leave(); // from the car's page to the list, from the list into the hall; false when it is the page that is left
    bool MovePaint(int by); // wraps; false when the car has one colour
    void NextSort();
    void NextDrive();
    void Accept(); // asks, then buys; once more gets into the new car
    bool Refused() const { return bad_; }
    bool Used() const { return used_; }
    bool Special() const { return special_; }
    // What the sign outside promised is not there today.
    void Instead(bool ofUsed) { message_ = std::string(ofUsed ? "No checked used cars of this make now. " : "No new cars of this make now. ") + (special_ ? "These are the specials." : used_ ? "These are the used ones." : "These are the new ones."); }
    void OfferOther(const char* what = "used cars") { other_ = what; } // the page can change to the dealer's other cars

    const Car* Current() const { return list_.empty() ? nullptr : &cars_[size_t(list_[size_t(car_)])]; }
    int Paint() const { return paint_; }
    size_t Listed() const { return list_.size(); }
    const std::vector<Make>& Makes() const { return makes_; }
    const Make& CurrentMake() const { return makes_[size_t(make_)]; }
    const std::string& Message() const { return message_; }
    Place Where() const;
    static int Rows();

    std::vector<uint32_t> Draw() const;

private:
    std::vector<uint32_t> DrawHall() const;
    std::vector<uint32_t> DrawSalon() const; // a make of our own garage
    std::vector<uint32_t> DrawSheet() const;
    int Owned(uint32_t id) const;
    void Paints(); // of the current car; a GT4 car's are only read when it is looked at
    void Build(uint32_t keep); // the list after a change of make, order or drive
    void Quiet() { message_.clear(), asked_ = bad_ = bought_ = false; }

    gt2::career::GarageBlock& garage_;
    const gt2::career::CareerData& data_;
    const gt2::CarColorNames* colours_;
    std::vector<Car> cars_;
    std::vector<Make> makes_; // "All cars", then the makers
    std::vector<int> list_;
    int make_ = 0, car_ = 0, paint_ = 0, sort_ = kName, drive_ = -1;
    std::string message_, title_;
    bool wide_ = false; // one make: the list takes the place of the makes
    bool dealer_ = false; // GT2's and GT4's cars together: the badge tells them apart
    bool hall_ = false, inHall_ = false;
    bool used_ = false, special_ = false, sheet_ = false, closed_ = false;
    std::string other_;
    const CarTexts* texts_ = nullptr;
    int days_ = 0; // until other used cars come
    uint32_t day_ = 0;
    bool asked_ = false, bad_ = false, bought_ = false;
};

namespace page { struct Canvas; }
void ShowroomStand(page::Canvas& c, int height = Showroom::kCarH); // the wall and the floor behind the 3D car

// How far the car turns in a field, 4096 = once round: about 14 seconds a turn, slow enough to look at it.
constexpr int kPreviewTurn = gt2::menu::MenuCarCamera::kYawStep;

// The 3D car's camera for the page's cell in a window of this shape.
gt2::menu::MenuCarProjection ShowroomView(double aspect, int yaw, const Showroom::Cell& cell = {});

} // namespace gt2game

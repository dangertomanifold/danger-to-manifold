#pragma once
// The expansion's wheel shop: GT4's 222 aftermarket rims by maker, style or finish, each in the sizes the car can take (gt2export/fitted_rims.h),
// and paint for them or for the car's own wheels (gt2export/rim_paint.h).
// Free of the window, so the checks can drive it; wheel_screen.cpp puts the 3D car on its stand and draws the rims for the shelves.
#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "game/career/garage.h"
#include "game/menu/menu_car.h"
#include "gt2export/rim_paint.h"

namespace gt2game {
namespace page { struct Canvas; }
namespace rims = gt2::rims;

class WheelShop {
public:
    static constexpr int kColumns = 4, kGridRows = 3, kPicture = 112, kPaintPrice = 200; // dollars a set, as in real life
    static constexpr int kStock = -1, kKept = -2; // Selected(): the car's own wheels; the ones it wears that are no longer sold
    static constexpr int kStageX = 40, kStageY = 78, kStageW = 652, kStageH = 352;
    enum Browse { kMaker, kStyle, kFinish, kBrowses };
    struct Group { std::string name; int wheels = 0; };
    using Pictures = std::function<const std::vector<uint32_t>*(int, uint32_t)>; // kPicture square of a rim in the list, in a paint; nullptr = not drawn yet
    struct Tone { uint32_t number = 0; std::string name; uint32_t rgb = 0; }; // rims::PaintNumber; 0 = as the wheel was made

    WheelShop(gt2::career::GarageBlock& garage, int slot, const gt2::career::CareerData& data, std::vector<gt2::rims::Entry> list, Pictures pictures, std::string car);

    bool Move(int dx, int dy);
    bool MoveGroup(int by); // wraps
    void NextBrowse();      // by maker, style, finish; stays at the chosen wheel
    bool Resize(int by);
    void Accept(); // asks, then buys and fits
    bool Refused() const { return bad_; }

    // The painter's corner: the grid shows the colours for the chosen wheel, Move goes through them.
    bool Painting() const { return painting_; }
    bool OpenPaint(); // false: these wheels take no paint
    void ClosePaint() { painting_ = false, Quiet(); }
    void Polish();    // gloss or matte
    const std::vector<Tone>& Tones() const { return tones_; } // the wheel's own colour, the car's, then the paints
    const Tone& CurrentTone() const { return tones_[size_t(tone_)]; }
    bool Matte() const { return matte_; }
    uint32_t Paint() const { return rims::PaintCode(CurrentTone().number, matte_); }

    uint32_t Word() const; // the wheel word to show on the car, with its dish code; the car's own wheels: as the catalogue has them
    int Inches() const { return inches_; }
    int StockInches() const { return stockInches_; }
    int Price() const;
    int Smallest() const { return smallest_; }
    int Largest() const { return largest_; }
    size_t Listed() const { return shown_.size(); }
    int Selected() const { return shown_[size_t(at_)]; } // in the pack's list, or kStock, kKept
    int Sold() const { return groups_[0].wheels; }
    Browse By() const { return browse_; }
    const std::vector<Group>& Groups() const { return groups_; }
    const Group& CurrentGroup() const { return groups_[size_t(group_)]; }
    const std::string& Message() const { return message_; }
    std::string Tyre(int axle, int inches) const; // "225/40 R18"

    std::vector<uint32_t> Draw(bool close = false) const; // close: the camera stands at the wheel

private:
    std::string GroupOf(int number) const;
    void Sort(int keep);  // the groups of the way to browse, open at this wheel
    void Build(int keep); // the shelves of the group
    int Row() const;
    bool Fitted() const; // the chosen wheel is on the car, in the chosen colour
    bool Worn(int number) const; // on the car in any size and colour
    bool SameWheels() const;     // on the car but for the colour
    void Wear(); // the colour: the one on the car, another wheel as it was made
    void Shelf(page::Canvas& c, int first) const;
    void Colours(page::Canvas& c, int first) const;
    std::string ToneName() const; // "Bronze, matte"
    void Quiet() { message_.clear(), asked_ = bad_ = false; }

    gt2::career::GarageBlock& garage_;
    int slot_;
    const gt2::career::CareerData& data_;
    std::vector<gt2::rims::Entry> list_; // the rims for sale: the head of the pack's list
    Pictures pictures_;
    std::string car_, message_, keptName_;
    std::vector<Group> groups_;
    std::vector<int> shown_;
    std::vector<Tone> tones_;
    int tone_ = 0;
    bool matte_ = false, painting_ = false;
    Browse browse_ = kMaker;
    int group_ = 0, at_ = 0, inches_ = 17, stockInches_ = 0, smallest_ = 0, largest_ = 0, stockRow_ = 0;
    uint32_t stockWord_ = 0;
    uint32_t keptWord_ = 0; // 0 = the car wears its own wheels or ones that are sold
    int widthMm_[2]{};
    double radius_[2]{}; // of the tyres, 1/4096 m
    bool asked_ = false, bad_ = false;
};

constexpr int kWheelYaw = 0x4A0; // the close-up: the front wheel, seen a little from ahead
// The camera of the stand. close 0..1: from the whole car to its front wheel; `axle` = where that stands (MenuCarView::Axle).
gt2::menu::MenuCarProjection WheelShopView(double aspect, int yaw, double close, std::array<float, 2> axle);

} // namespace gt2game

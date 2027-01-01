#pragma once
// The expansion's body shop: paint for the wheels (wheel_page.h; the wheels themselves have a shop of their own), a new colour
// for any car of the garage, the racing bodies and body kits of the cars that have them, each with its liveries, and the Styling
// parts (gt2formats/styling.h), which are for looks only.
// Free of the window, so the checks can drive it; body_screen.cpp puts the 3D car into its cell.
#include <map>
#include <cstdint>
#include <string>
#include <vector>

#include "game/career/garage.h"
#include "game/menu/menu_car.h"
#include "gt2formats/gt_menu.h"
#include "gt2formats/styling.h"

namespace gt2 { class CarColorNames; }
namespace gt2game {
namespace page { struct Canvas; }

class BodyShop {
public:
    enum Room { kDoors, kPaint, kColours, kBodies, kStyling };
    static constexpr int kRespray = 1500; // Cr
    static constexpr int kIconicRespray = 2500; // a famous colour, mixed for the one car
    struct Colour { uint8_t id = 0; uint32_t chip = 0; std::string name; uint32_t number = 0; }; // `number`: an iconic one (special_paint.h)
    struct Body { int stage = 0; uint32_t model = 0; std::string name; std::vector<Colour> colours; };

    // `names` has the body kits' names; `colours` may be null.
    BodyShop(gt2::career::GarageBlock& garage, int slot, const gt2::career::CareerData& data, const gt2::MenuPages& names, const gt2::CarColorNames* colours);

    Room Where() const { return room_; }
    const std::vector<Room>& Doors() const { return doors_; }
    bool Move(int dx, int dy);
    // On the doors: the room entered (kPaint has a page of its own, the shop stays at its doors). Else asks, then does the work.
    Room Accept();
    bool TurnTab(int by); // Colour Change: the factory colours | the iconic ones
    bool Leave(); // back to the doors; false when it is the shop that is left
    void Refresh(); // after another page changed the car
    bool Refused() const { return bad_; }
    void Refuse(std::string why) { asked_ = false, bad_ = true, message_ = std::move(why); }

    // What the 3D view shows.
    uint32_t Model() const { return Shown().model; }
    int Paint() const; // an index as CarInfoRecord::ShownPaint gives it
    bool Iconic() const { return room_ == kColours && iconic_; } // the tab of the iconic colours is open
    static const std::vector<Colour>& IconicColours(); // in the order of the shop
    void SetTakesIconic(uint32_t model, bool takes) { plain_[model] = !takes; } // what the 3D view found
    uint32_t Styling() const; // StylingBits, in the Styling room with the option under the cursor tried on
    // What the 3D view found on the model of a body (SceneAssets::StylingKinds): which Styling parts it takes.
    void SetStylingKinds(uint32_t model, uint32_t kinds);
    int Option() const { return option_; } // under the cursor; 0 = stock

    const std::vector<const gt2::styling::Part*>& Parts() const { return parts_; }
    const gt2::styling::Part& Part() const { return *parts_[size_t(part_)]; }

    const std::vector<Body>& Bodies() const { return bodies_; } // the car's own first
    const Body& Shown() const { return bodies_[size_t(room_ == kBodies ? body_ : fitted_)]; }
    int Fitted() const { return fitted_; }
    int Price() const;
    const std::string& Message() const { return message_; }

    std::vector<uint32_t> Draw() const;

private:
    uint32_t StylingOnCar() const;
    int PaintOnCar() const; // the index of its factory paint in the fitted body's colours
    uint32_t IconicOnCar() const; // the number of the iconic colour over that, or 0
    bool TakesIconic() const;
    bool SameColour() const; // what the cursor is on is what the car wears
    std::string ColourName() const;
    void Choose(int body);
    void Quiet() { message_.clear(), asked_ = bad_ = false; }

    gt2::career::GarageBlock& garage_;
    int slot_;
    const gt2::career::CareerData& data_;
    void DrawDoors(page::Canvas& c) const;
    void DrawStyling(page::Canvas& c) const;
    Room FitPart();

    std::string car_, message_, kitPicture_;
    std::vector<Room> doors_;
    std::vector<Body> bodies_;
    std::vector<const gt2::styling::Part*> parts_; // of the fitted body
    Room room_ = kDoors;
    int part_ = 0, option_ = 0;
    std::map<uint32_t, uint32_t> kinds_;
    std::map<uint32_t, bool> plain_; // bodies that take no iconic colour
    int door_ = 0, body_ = 0, fitted_ = 0, paint_ = 0;
    int famous_ = 0; // under the cursor among the iconic colours
    bool iconic_ = false, onTabs_ = false;
    bool kits_ = false; // body kits for the road, not racing bodies
    bool asked_ = false, bad_ = false;
};

gt2::menu::MenuCarProjection BodyShopView(double aspect, int yaw); // the showroom's camera a little further back: the whole car at any angle
gt2::menu::MenuCarProjection BodyShopNoseView(double aspect, int yaw); // close to the lamps

} // namespace gt2game

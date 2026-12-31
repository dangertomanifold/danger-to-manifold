#pragma once
// The Backyard Mods of a garage car (gt2formats/backyard_mods.h), 1280 x 720: apart from the Tuning Shop, on cardboard, and only for a beater.
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "game/career/career_state.h"
#include "game/career/garage.h"

namespace gt2game {
class BackyardPage {
public:
    BackyardPage(gt2::career::GarageBlock& garage, int slot, const gt2::career::CareerData& data, std::string carName, uint32_t day = 0, int events = 0); // events: backyard::EventLevel
    struct Item {
        int mod = 0;
        bool on = false, works = true; // works: no real part has made it useless
        int trouble = 0;               // backyard::Trouble the driver knows about
        int power = 0, torque = 0, kg = 0; // of the car with it, or without it while it is on
    };
    bool Welcome() const { return beater_; }
    const std::vector<Item>& Items() const { return items_; }
    int Selected() const { return selected_; }
    bool Move(int by);
    bool Accept(); // does it, or undoes it; true when the car changed
    // The window over the page (gt2formats/backyard_events.h): at most two choices. While it is open Accept() confirms and Back() is the way out.
    struct Window { std::string title, text, choices[2]; int count = 0, selected = 0; bool trouble = false; };
    bool Asking() const { return window_.count > 0; }
    const Window& Asked() const { return window_; }
    bool Turn(int by); // left and right in the window
    bool Back();       // false: there was no window
    const std::string& Message() const { return message_; }
    const std::string& Mot() const { return mot_; }
    bool Refused() const { return bad_; }
    std::vector<uint32_t> Draw() const;
    static const char* Name(int mod);
    static const char* PriceText(int mod);
    static int Price(int mod); // whole dollars: nobody gives change

private:
    static constexpr int kPartWorn = 100; // Item::mod: no mod but a set of tyres (gt2formats/chassis_wear.h)
    enum class Step { kNone, kEvent, kResult, kRepair };
    void Refresh();
    bool Fit(int charge); // the selected mod goes on or comes off
    void Ask(int event, int mod);
    bool Choose(int choice);
    void Tell(std::string title, std::string text, int trouble); // how it went
    bool PutRight(int mod);
    void SetTrouble(int mod, int trouble, bool known, int event = -1);
    gt2::career::GarageCar& Car() const { return gt2::career::GarageCarAt(garage_, slot_); }
    gt2::career::GarageBlock& garage_;
    int slot_;
    const gt2::career::CareerData& data_;
    std::string carName_, message_, mot_;
    std::vector<Item> items_;
    uint32_t day_ = 0;
    Window window_;
    Step step_ = Step::kNone;
    int events_ = 0, event_ = -1, eventMod_ = 0;
    int selected_ = 0, power_ = 0, torque_ = 0, kg_ = 0, luck_ = 0, used_ = 0;
    bool beater_ = false, bad_ = false, turbo_ = false, diesel_ = false;
};
} // namespace gt2game

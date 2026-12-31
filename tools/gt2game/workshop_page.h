#pragma once
// The Workshop, 1280 x 720: what races wear out and what breaks on the current car (gt2formats/car_wear.h), rebuilt cheaply or replaced.
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "game/career/adverts.h"
#include "game/career/career_state.h"
#include "game/career/garage.h"
#include "gt2formats/car_wear.h"
#include "gt2formats/garage_words.h"

namespace gt2game {
class WorkshopPage {
public:
    WorkshopPage(gt2::career::GarageBlock& garage, int slot, const gt2::career::CareerData& data, std::string carName, bool scanner = false, uint32_t day = 0); // scanner: plugged in at home, it reads and clears codes and repairs nothing
    struct Item {
        int kind = 0;
        double used = 0;             // 0 = like new, 1 = worn out
        int rebuild = 0, fresh = 0;  // the prices, 0 = not offered
        int powerRebuilt = 0, powerFresh = 0;
        bool covered = false; // the dealer's warranty pays for the new part
    };
    const std::vector<Item>& Items() const { return items_; }
    int Selected() const { return selected_; }
    int PowerNow() const { return power_; }
    bool Move(int by);
    bool Accept(bool fresh); // the first press asks, the second pays; true when the car changed
    const std::string& Message() const { return message_; }
    const std::string& Quote() const { return quote_; }
    bool Refused() const { return bad_; }
    std::vector<uint32_t> Draw() const;
    const gt2::career::Warranty& UnderWarranty() const { return warranty_; }
    static std::string Name(int kind, const gt2::dyno::Parts& parts);

private:
    std::vector<uint32_t> DrawScanner() const;
    bool Work(bool fresh);
    bool ClearCodes();
    bool MendChassis(int kind, bool fresh);
    int Top() const; // the first row on the screen
    int RowHeight() const { return items_.size() > 7 ? 44 : 62; }
    void Refresh();
    void Store(); // the changed car, with its figures
    gt2::career::GarageCar& Car() const { return gt2::career::GarageCarAt(garage_, slot_); }
    gt2::career::GarageBlock& garage_;
    int slot_;
    const gt2::career::CareerData& data_;
    const gt2::words::JobWords& WordsFor(int kind) const;
    static std::string Joke(const gt2::words::Say& list);
    void Remark(bool done = false); // what the mechanic thinks of the selected part
    std::string carName_, message_, quote_;
    std::map<int, std::string> said_; // by kind: he does not change his mind until the part is mended
    std::vector<Item> items_;
    std::vector<gt2::wear::Fault> faults_;
    gt2::chassis::Wear chassis_; // the tyres and brakes
    gt2::chassis::Kit kit_;
    uint32_t day_ = 0;
    gt2::dyno::Parts parts_;
    int selected_ = 0, power_ = 0, km_ = 0, asked_ = 0; // asked_: 1 a rebuild, 2 a new part
    bool bad_ = false, scanner_ = false;
    gt2::career::Warranty warranty_;
};
} // namespace gt2game

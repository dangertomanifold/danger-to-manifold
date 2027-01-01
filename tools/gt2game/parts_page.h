#pragma once
// The parts shop of our cars: every stage of one kind of part on a 1280 x 720 page, without a window.
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "game/career/career_state.h"
#include "game/career/garage.h"
#include "game/career/tuning.h"
#include "gt2formats/gt_menu.h"
#include "grip_test.h"

namespace gt2game {

namespace page { struct Canvas; }

struct PartPicture { // RGBA8 rows, empty when there is none
    int width = 0, height = 0;
    std::vector<uint32_t> px;
};

std::string CommonPartName(int kind); // of a car without its own part list

class PartsShop {
public:
    using Pictures = std::function<PartPicture(const std::string& name)>;
    // The shop of part `kind` for garage car `slot`, opened on that part. `names` has the car's part names.
    // kAll = the Tuning Shop: every part of the car in groups, with common names for a car without its own.
    // menu::MenuActions::kGauges, kFuel, kIgnition = the electronics (the ECU and the gauges among them), the fuel and the ignition parts.
    static constexpr int kAll = -1;
    // `grip` drives a car over the test pad; without it the pages show no grip.
    using Grip = std::function<GripFigures(const gt2::CarConfig&, bool tuned)>;
    PartsShop(gt2::career::GarageBlock& garage, int slot, int kind, const gt2::career::CareerData& data, const gt2::MenuPages& names, std::string carName, Pictures pictures, Grip grip = {});

    struct Part {
        int kind = 0, price = 0, powerAfter = -1;
        bool owned = false, fitted = false;
        const gt2::MenuPages::PartText* text = nullptr;
        int size = 0;                       // of a tyre width: steps from the size the tyres are sold in
        std::optional<gt2::career::PartGain> gain; // an engine part of the open list that is not on the car
        double worn = 0;                    // tyres on the car
        int stage = 0;                      // 1, 2... of the parts that take each other's place, 0 = one that is fitted with the others
        int dryPower = 0;                   // a big turbo without the fuel parts its gain counts with: PS, mapped
    };
    struct Group { std::string name; std::vector<Part> parts; };
    const std::vector<Group>& Groups() const { return groups_; } // the Tuning Shop's
    int CurrentGroup() const { return group_; }
    bool MoveGroup(int by); // wraps
    const std::vector<Part>& Parts() const { return parts_; }
    int Selected() const { return selected_; }
    int PowerNow() const { return powerNow_; }
    bool Move(int by);
    bool Resize(int by); // the width of the tyres, on its two lines
    // The chosen part on the pad: the car now, and with the part; on a perfect map when the part is of use only with one
    // (the second pair of PartGain). False = nothing to show.
    bool GripOf(const Part& part, GripFigures& now, GripFigures& after) const;
    // Buys the part on the second press and fits it; an owned part is fitted at once. True when the car changed.
    bool Accept();
    const std::string& Message() const { return message_; }
    bool Refused() const { return bad_; }

    std::string ShownName(const Part& part) const;
    std::string StageTag(const Part& part) const; // "Stage 2", empty for a part without one and when its name says it

    std::vector<uint32_t> Draw();

private:
    void Refresh();
    void Refresh(std::vector<Part>& parts);
    void Gains(); // of the open list: a perfect map takes a moment to find
    const gt2::MenuPages::PartText* TextOf(int kind) const;
    int StageOf(int kind) const;
    std::vector<uint32_t> DrawAll();
    void Fit(int kind);
    double TyreWear() const;
    bool SellsExtra(int kind) const;
    bool SellsManual() const;
    bool SellsLockout() const;
    bool NeedsManual(int kind) const; // a gearbox for a car that is still an automatic
    static std::string OnTheCar(const Part& p);
    std::string NameOf(int kind) const;
    bool NeedsFuel(int kind) const;
    std::string FuelHint(const Part& part) const;
    bool HasFactoryAbs(const Part& part) const;
    std::string OldMap(const gt2::career::GarageCar& car) const; // a warning, empty = the engine takes it // a big turbo on the stock pump and injectors
    std::string Described(const Part& part) const; // its text, and that carburettors pop
    void DrawFigures(page::Canvas& c, const Part& part, int x, int y, int width) const;
    void DrawGrip(page::Canvas& c, const Part& part, const GripFigures& now, const GripFigures& after, int x, int y, int width) const;
    std::string SizeText(int axle, int steps) const; // "205/55 R16"
    bool GripTuned(const Part& part) const;
    std::optional<gt2::CarConfig> With(const Part& part) const; // the car with the part on it

    gt2::career::GarageBlock& garage_;
    int slot_;
    const gt2::career::CareerData& data_;
    const gt2::MenuPages& names_;
    std::string carName_, title_, message_, none_; // none_: why the shop is empty
    int department_ = 2; // whose photograph lies behind the list
    Pictures pictures_;
    Grip grip_;
    std::map<std::string, PartPicture> loaded_;
    std::unique_ptr<gt2::career::TuneSheet> sheet_;
    std::vector<Part> parts_; // the open list
    std::vector<Group> groups_;
    int group_ = 0;
    int selected_ = 0, powerNow_ = 0, torqueNow_ = 0;
    bool asked_ = false, bad_ = false;
};

} // namespace gt2game

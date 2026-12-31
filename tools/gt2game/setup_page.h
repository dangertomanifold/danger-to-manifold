#pragma once
// The setup of a garage car (My Home, Garage, a car's page): the race menu's PARTS SETTING on a page of its own, beside the 3D car
// that shows what the springs and the wheels do. The same settings on the same tune sheet (game/career/tuning.h), written into
// the same garage car. Free of the window, so the checks can drive it; setup_screen.cpp puts the 3D car into its cell.
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "game/career/garage.h"
#include "game/career/tuning.h"
#include "game/menu/menu_car.h"
#include "grip_test.h"

namespace gt2game {
namespace page { struct Canvas; }

struct SetupFigures { // what the car does on the test pad
    GripFigures pad;
    double top = -1; // km/h
};

class CarSetupPage {
public:
    using Measured = std::function<SetupFigures(const gt2::CarConfig&)>;
    struct Row { // one slider, or a setting the car's parts do not allow (`needs`)
        int setting = 0, entry = 0;
        std::string name, side, value, needs;
        int at = 0, low = 0, high = 0, usual = 0;
        bool Locked() const { return !needs.empty(); }
        bool Fixed() const { return Locked() || low >= high; }
    };
    struct Tab { std::string name; std::vector<Row> rows; };
    struct Camera { double yaw = 0, pitch = 130, zoom = 1, up = 0; }; // angles 4096 to the turn; up: part of the cell's height
    static constexpr int kCarX = 540, kCarY = 122, kCarW = 710, kCarH = 290; // the car's cell on the page

    // `partName`: the shops' name of a part kind of this car. `measured` drives a car; without it the page shows no figures.
    CarSetupPage(gt2::career::GarageCar& car, const gt2::career::CareerData& data, std::string name, std::function<std::string(int kind)> partName, Measured measured = {});
    ~CarSetupPage();

    bool Move(int down);
    bool MoveTab(int right); // wraps
    bool Change(int steps);
    bool Default(); // of the chosen setting, front and rear
    void Measure(); // the figures of the car as it is set now; they stay as they are until the next call
    void Before(bool on) { before_ = on; } // the picture shows the car as it came
    void Commit(); // into the garage car, when anything changed

    const std::vector<Tab>& Tabs() const { return tabs_; }
    int CurrentTab() const { return tab_; }
    int CurrentRow() const { return row_; }
    const Row* Current() const;
    bool Changed() const;
    const SetupFigures& FiguresBefore() const { return then_; }
    const SetupFigures& FiguresNow() const { return now_; }
    gt2::CarStance Stance() const;
    Camera View() const; // where the chosen setting is seen best

    std::vector<uint32_t> Draw() const;

private:
    void Refresh();
    void DrawFigures(page::Canvas& c) const;

    gt2::career::GarageCar& car_;
    const gt2::career::CareerData& data_;
    std::string name_;
    std::function<std::string(int)> partName_;
    Measured measured_;
    SetupFigures then_, now_;
    std::unique_ptr<gt2::career::TuneSheet> sheet_;
    gt2::CarConfig came_{};
    std::vector<Tab> tabs_;
    int tab_ = 0, row_ = 0;
    bool before_ = false;
};

gt2::menu::MenuCarProjection SetupView(double aspect, const CarSetupPage::Camera& camera);

} // namespace gt2game

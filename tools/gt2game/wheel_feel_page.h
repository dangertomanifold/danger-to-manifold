#pragma once
// The racing wheel's page: every setting with one plain sentence on what it does, and the wheel itself live beside them.
// And the page that learns a wheel the game does not know. Pictures only; wheel_feel_screen.cpp runs them.
#include "page_canvas.h"
#include "platform/input/wheel.h"
#include <functional>
#include <string>
#include <vector>

namespace gt2game {
struct WheelLive { // what the right half shows
    std::string name, status;
    gt2::input::wheel::State state;
    std::vector<float> force; // shares of the motor's whole force, the newest last, 30 a second
    bool trying = false;
    bool operator==(const WheelLive& o) const;
};
class WheelFeelPage {
public:
    enum class Ask { None, Setup, Automatic, Buttons, Usual }; // what the screen has to do after a press
    explicit WheelFeelPage(gt2::input::wheel::Settings& s) : s_(s) { Build(); }
    void Move(int by);
    bool Change(int by); // a value; false when the row has none
    Ask Press();
    int Effect() const { return rows_[size_t(row_)].effect; } // the MixerSource {Y} plays, -1 = none
    void Build();
    void Say(std::string text) { said_ = std::move(text); }
    void Draw(page::Canvas& c, bool keyboard) const;
    static void Live(page::Canvas& c, const WheelLive& live, const gt2::input::wheel::Settings& s);
    int Rows() const { return int(rows_.size()); }
    const std::string& Name(int row) const { return rows_[size_t(row)].name; }
    const std::string& Help(int row) const { return rows_[size_t(row)].help; }
    bool Heading(int row) const { return rows_[size_t(row)].heading; }
private:
    struct Row {
        std::string name, help, more, less; // `more`, `less`: what a higher and a lower value bring
        bool heading = false;
        int from = 0, to = 0, by = 1, usual = -1;
        int* value = nullptr;
        bool* on = nullptr;
        std::function<std::string()> shown;
        std::function<void(int)> step;
        Ask ask = Ask::None;
        int effect = -1;
    };
    Row& Add(std::string name, std::string help);
    gt2::input::wheel::Settings& s_;
    std::vector<Row> rows_;
    int row_ = 1;
    std::string said_;
};
// A page of the quick setup.
void DrawWheelSetup(page::Canvas& c, const std::string& wheel, const gt2::input::wheel::QuickSetup& setup, bool offer, bool keyboard);
// The short line over the picture, kToastW x kToastH of the achievements' window.
std::vector<uint32_t> DrawWheelToast(const gt2::input::wheel::Notice& notice);
} // namespace gt2game

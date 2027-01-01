#pragma once
// The pause: what the D-pad sets, as the switches of a dashboard of the car's decade. The panel comes up in the middle of the screen, a little of the race shows through it; a cover plate sits where the car has no such thing.
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "trim_board.h"

namespace gt2game {

// The settings as they lie on the panel: the radio, along the buttons, then the lower row. What is not named here is not on the panel.
inline constexpr std::array kPanelOrder{int(kPanelVolume), int(kPanelSong), int(kTrimMap), int(kTrimValve), int(kTrimLights), int(kPanelGauges), int(kTrimColour), int(kTrimScanner), int(kTrimPops), int(kPanelLine), int(kTrimAntilag), int(kPanelSize), int(kTrimAbs), int(kTrimTcs), int(kTrimEsp)};

struct SwitchState {
    int decade = 4;                    // SwitchDecade
    std::array<bool, kPanelItems> has{};
    int item = kTrimLights;            // the chosen one
    int map = 1, antilag = 0;          // eco, normal, aggressive, advanced; off, light, rally
    double overrun = 0, tcs = 0, size = 0; // 0..1 of the knob's or slider's way
    bool abs = false, esp = false;      // at work
    int line = 0;                       // off, where to brake, all the way
    bool diesel = false, valve = false, lights = false, clearing = false;
    int colour = 0;
    double volume = 0;                 // 0..1 of the radio's knob
    std::string song, loud;            // in its window
    std::string says;                  // the line under the panel
    bool warning = false;
    bool direct = false;               // opened from the wheel: back to the race, not to the menu
    bool operator==(const SwitchState&) const = default;
};

int SwitchDecade(int periodStyle); // gt2view::period::Style -> the sheet
SwitchState SwitchStateOf(const TrimSetup& setup, const std::pair<gt2::dyno::Parts, gt2::dyno::Map>* tune, const gt2::dyno::Trim& trim, int item, int periodStyle);
bool OnPanel(const TrimSetup& setup, int item);
int NextOnPanel(const TrimSetup& setup, int item, int way); // way 0: the item itself, or the nearest there is

class SwitchPanel {
public:
    static constexpr int W = 1017, kRadioH = 126, H = 558 + kRadioH, kTabW = 236, kTabH = 60;
    // Once a field: the knobs turn and the slider runs to where they were set. True = the picture changed.
    bool Step(const SwitchState& state);
    const std::vector<uint32_t>& Picture() const { return picture_; }
    void Slide(bool out);                      // once a field
    double Shown() const { return shown_; }    // 0 in, 1 all the way out
    void Reset() { *this = {}; }
    static std::vector<uint32_t> Tab();        // what is seen of it while the pad is with the menu

private:
    void Paint();
    SwitchState state_;
    int sheet_ = -1;
    std::vector<float> sprites_, radio_, aids_, line_; // premultiplied, 4 a pixel
    double overrun_ = 0, tcs_ = 0, antilag_ = 0, size_ = 0, volume_ = 0, shown_ = 0;
    std::vector<uint32_t> picture_;
};

} // namespace gt2game

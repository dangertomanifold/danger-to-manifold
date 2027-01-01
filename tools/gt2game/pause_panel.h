#pragma once
// The menu of the pause and the tables after the finish as pictures of our own: the menus' letters and blue on near black, sharp at any
// size of the window (the disc's letters are 14 rows high). The rows and what they do stay those of gt2::raceui.
#include <cstdint>
#include <string>
#include <vector>

namespace gt2game {
enum class PauseIcon { kNone, kResume, kPhoto, kGauges, kMenu, kExit, kBack };
struct PausePanel {
    struct Row {
        std::string text, value; // a value is changed with left and right
        PauseIcon icon = PauseIcon::kNone;
        bool operator==(const Row&) const = default;
    };
    std::string title;
    std::vector<Row> rows;
    int selected = 0;
    bool operator==(const PausePanel&) const = default;
};
struct ResultPanel { // after the finish: the places with their times or points
    struct Row {
        std::string name, value;
        bool player = false;
        bool operator==(const Row&) const = default;
    };
    std::string title;
    int first = 1, of = 0; // the place of the first row; all the cars (the rows still to come leave their room)
    std::vector<Row> rows;
    bool operator==(const ResultPanel&) const = default;
};
struct PanelPicture { // straight alpha, 8 bits a channel
    int w = 0, h = 0;
    std::vector<uint32_t> px;
};
inline constexpr int kPanelScreen = 1250; // the rows of a whole screen in these pictures' pixels
PanelPicture DrawPausePanel(const PausePanel& p);
PanelPicture DrawResultPanel(const ResultPanel& p);
} // namespace gt2game

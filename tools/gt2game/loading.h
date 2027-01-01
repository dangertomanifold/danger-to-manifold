#pragma once
// While a race loads: a card, so that it does not look like a crash, and a line in saves/race-load.txt on where the time went.
#include <filesystem>
#include <string>

namespace gt2game {
class GameWindow;
void SetLoadingLog(const std::filesystem::path& path);
void ShowLoading(GameWindow& window, const std::string& title); // presents the card and starts the clock
void ShowMark(GameWindow& window);                              // the name of the game, inside a frame already begun: the wait before the title
void LoadingMark(const char* what);                             // what has just been loaded; nothing without a running clock
void LoadingDone();
} // namespace gt2game

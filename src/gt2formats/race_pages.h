#pragma once
// Our pages of the races to choose from (the GTF's leagues, cups, rallies and endurance races, the makes' own events), in place
// of the disc's: what each page is and where its items stand. tools/gt2game/race_board.cpp draws them. The disc's pages stay in
// its files (GT2_OLD_RACES=1 shows them).
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>
namespace gt2 {
struct MenuPage;
namespace race_page {
enum class Kind { kEntry, kDuel, kSeries, kEndurance, kMake, kIndex, kHome, kGenerator };
struct Page {
    uint32_t id;
    Kind kind;
    const char *title, *tag, *note; // the tag: the red one at the right edge
    uint32_t more = 0;              // the page with the rest of its races, shown on this one as well
};
const Page* Find(uint32_t id);
bool Old();
// The page's boxes in the picture's pixels (1280 x 720): the whole row or tile, for the race `index` of `count`.
struct Box { int x, y, w, h; };
Box RowBox(Kind kind, int index, int count);
inline constexpr int kWidth = 1280, kHeight = 720, kTop = 96, kBottom = 632;
int FrameX(double x); // picture -> menu pixels
int FrameY(double y);
// What stands on the placed page: the items' numbers.
struct Layout {
    const Page* page = nullptr;
    struct Row { std::string event; int go = -1, demo = -1; };
    std::vector<Row> rows;   // the races to start, from the top
    struct Tile { uint32_t target = 0; int item = -1; std::vector<std::string> events; };
    std::vector<Tile> tiles; // the pages to go to, with the races behind them
    struct Way { uint32_t target = 0; int item = -1; bool next = true; };
    std::vector<Way> ways;   // to the page before and the one after
};
// The races behind a page of the disc: its own, those of the pages that follow an index.
std::vector<std::string> EventsBehind(uint32_t id, const std::function<MenuPage(uint32_t)>& pageOf);
// Lays the page's items out anew; false (and nothing changed) when it is not the page we know. `more`: the page of Page::more.
bool Place(MenuPage& page, const MenuPage* more);
} // namespace race_page
} // namespace gt2

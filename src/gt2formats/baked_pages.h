#pragma once
// Our pictures of whole menu pages, shipped as data: carparam/pages/pages.txt names a page's picture (1920 x 1080), what is laid
// over it and its items' places in menu pixels. salons.txt, of the same form, goes before it: the makes' dealers without their TUNE,
// since the Tuning Shop on the map serves every car.. A page the list does not fit stays the disc's.
#include "gt2formats/city_map.h"
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>
namespace gt2 { class GtfsVolume; struct MenuPage; }
namespace gt2::baked_page {
inline constexpr int kNumber = 1000000; // + the page's id: MenuFrame::cityMap
inline constexpr uint32_t kGarageCar = 0x3A2; // the page with the board of the backyard mods, in menu pixels:
inline constexpr int kBoardX = 172, kBoardY = 353, kBoardW = 67, kBoardH = 48; // between the car's data and the round signs: the price needs its row
inline constexpr int kScanX = 368, kScanY = 59, kScanW = 102, kScanH = 28; // the scanner: the row of the Car Setup belongs to the price
inline constexpr int kBarDrop = 27;     // the bar's texts stand lower than on the disc's pages
struct Box { int16_t x0 = 0, y0 = 0, x1 = 0, y1 = 0; };
struct Place { size_t item = 0; uint16_t type = 0; uint32_t target = 0; Box at, light; }; // light: what shines under the arrow, empty = nothing
struct Lay { std::string piece; int x = 0, y = 0; bool placed = false; };       // disc_pages.h: one of our pieces, its middle at x, y or where it was drawn
struct Text { Box words, flag; int grow = 1; }; // ... the disc's words about a make, in its 512 x 480 picture
struct Photo { std::vector<uint32_t> back, own, sharp; int sharpW = 0, sharpH = 0; }; // the disc's picture of a page, 512 x 480: the ground, the page's own words, the ground from the HD pictures
struct Page { std::string picture; std::vector<std::string> over; std::vector<Place> places, gone; std::vector<Lay> lay; std::optional<Text> text; }; // gone: items the page loses with its picture
class Book {
public:
    static std::shared_ptr<const Book> Load(const GtfsVolume& vol); // without the pack's pictures: put together from the disc (disc_pages.h); null with GT2_OLD_PAGES
    static std::map<uint32_t, Page> Parse(const std::string& text); // throws on a malformed list
    const Page* Find(uint32_t id) const;
    // Moves the items to the picture's places; false when the page has others.
    bool Place(MenuPage& page) const;
    const city_map::Image& Picture(uint32_t id, const std::function<Photo()>& photo = {}) const; // the last one is kept, until the next call for another; empty when unreadable
private:
    std::map<uint32_t, Page> pages_;
    std::map<std::string, std::vector<uint8_t>> files_;
};
bool Old(); // GT2_OLD_PAGES
} // namespace gt2::baked_page

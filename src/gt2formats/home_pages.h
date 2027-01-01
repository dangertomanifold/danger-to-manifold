#pragma once
// Our pictures of My Home, its garage and the game's status, after the disc's own, in the style of licence_pages.h: written by
// make_home.py and embed_home.py. The disc's pages stay in its files (GT2_OLD_HOME=1 shows them).
#include <cstdint>
namespace gt2::city_map { struct Image; }
namespace gt2::home_page {
inline constexpr int kWidth = 1920, kHeight = 1080;
inline constexpr int kFirstPicture = 28; // city_map::Picture's numbers from here on are these pages, in this order
inline constexpr uint32_t kPages[] = {0x398, 0x397, 0x396};
inline constexpr uint32_t kHome = 0x398, kStatus = 0x396;
inline constexpr int kBarDrop = 27; // the bar's texts stand lower than on the disc's pages
// An item's place in menu pixels, found by its type, a button also by its target and its height: 0 the top row, 1 a sign, 2 the bar.
struct Place { uint32_t page; uint16_t type; uint32_t target; int row; int16_t x0, y0, x1, y1; };
inline constexpr Place kPlaces[] = {
    {0x398, 0x00, 0x0, 0, 8, 16, 33, 51},
    {0x398, 0x01, 0x398, 0, 38, 16, 63, 51},
    {0x398, 0x01, 0x33F, 0, 68, 16, 92, 51},
    {0x398, 0x00, 0x396, 0, 97, 16, 122, 51},
    {0x398, 0x00, 0x0, 2, 8, 436, 61, 473},
    {0x398, 0x00, 0x397, 1, 5, 213, 101, 407},
    {0x398, 0x00, 0x1FFD3, 1, 106, 213, 202, 407},
    {0x398, 0x00, 0x396, 1, 208, 213, 304, 407},
    {0x398, 0x00, 0x1FFD4, 1, 310, 213, 406, 407},
    {0x398, 0x00, 0x387, 1, 411, 213, 507, 407},
    {0x398, 0xC2, 0x0, 1, 3, 376, 50, 392},
    {0x398, 0xBC, 0x0, 1, 208, 376, 272, 392},
    {0x397, 0x00, 0x0, 0, 8, 16, 33, 51},
    {0x397, 0x01, 0x398, 0, 38, 16, 63, 51},
    {0x397, 0x01, 0x33F, 0, 68, 16, 92, 51},
    {0x397, 0x00, 0x396, 0, 97, 16, 122, 51},
    {0x397, 0x00, 0x398, 2, 8, 436, 61, 473},
    {0x397, 0x09, 0x0, 1, 36, 155, 473, 404},
    {0x396, 0x00, 0x398, 2, 8, 436, 61, 473},
    {0x396, 0xBC, 0x0, 1, 390, 116, 480, 144},
    {0x396, 0xBD, 0x0, 1, 403, 167, 493, 195},
    {0x396, 0xBE, 0x0, 1, 202, 213, 292, 241},
    {0x396, 0xBF, 0x0, 1, 202, 248, 292, 276},
    {0x396, 0xC0, 0x0, 1, 202, 283, 292, 311},
    {0x396, 0xC1, 0x0, 1, 202, 317, 292, 345},
    {0x396, 0xC2, 0x0, 1, 202, 352, 292, 380},
    {0x396, 0xC3, 0x0, 1, 202, 376, 292, 404},
    {0x396, 0xC8, 0x0, 1, 386, 301, 476, 329},
    {0x396, 0xC9, 0x0, 1, 386, 326, 476, 354},
    {0x396, 0xCA, 0x0, 1, 386, 352, 476, 380},
    {0x396, 0xCB, 0x0, 1, 386, 378, 476, 406},
    {0x396, 0xCC, 0x0, 1, 373, 213, 459, 307},
};
inline constexpr uint16_t kCars = 0xC2, kComplete = 0xBC, kLicence = 0xCC; // My Home shows the first two as well
inline constexpr int kBarX0 = 116, kBarY0 = 123, kBarX1 = 382, kBarY1 = 134; // the status: how much is complete, in menu pixels
// The licence held, on the status page: the sheet has them side by side, by licence (0 S .. 5 B), then none.
inline constexpr int kBadgeW = 316, kBadgeH = 216, kBadgeX = 1251, kBadgeY = 480;
bool Old(); // GT2_OLD_HOME
const city_map::Image& Badges();
} // namespace gt2::home_page

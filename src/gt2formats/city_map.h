#pragma once
// Our map of the GT-mode's first page, over the whole screen: the signs' places and the picture. Both are written by
// make_map.py and embed_map.py (the disc's map drawn again after its own streets and signs; the small logo is the disc's).
#include <cstdint>
#include <vector>
namespace gt2::city_map {
// The picture is 16:9: the menus' 512 x 480 frame (4:3) is its middle, the rest fills a wide screen's sides.
inline constexpr int kWidth = 2560, kHeight = 1440;
inline constexpr float kFrameLeft = -256.f / 3.f, kFrameRight = 512.f + 256.f / 3.f; // in frame pixels
// `ours`: a sign the disc's page has no item for; it is added with the picture.
struct Place { uint16_t type; uint32_t target; bool ours; int16_t x0, y0, x1, y1; }; // the item it belongs to, its icon in frame pixels
inline constexpr Place kPlaces[] = {
    {0, 0x869, false, 185, 30, 218, 77}, // north
    {0, 0xD39, false, 31, 151, 63, 198}, // west
    {0, 0x407, false, 441, 41, 474, 89}, // east
    {0, 0xB39, false, 339, 257, 372, 305}, // south
    {0, 0x398, false, 239, 139, 283, 203}, // home
    {0, 0x3A1, false, 162, 329, 195, 377}, // test
    {0xAE, 0x3B9, false, 361, 34, 394, 81}, // body
    {0xB0, 0x39F, false, 346, 145, 378, 193}, // license
    {0xAF, 0x33F, false, 136, 137, 174, 193}, // race
    {0x0B, 0, false, 446, 361, 497, 395}, // exit
    {0, 0x1FFFF, false, 433, 156, 466, 203}, // garage
    {0, 0x1FFFE, false, 234, 265, 267, 313}, // tuning
    {0, 0x1FFFD, false, 126, 253, 159, 300}, // circuits
    {0, 0x1FFFC, false, 33, 261, 65, 308}, // used
    {0, 0x1FFE8, true, 82, 329, 114, 377}, // workshop
    {0, 0x1FFDB, true, 27, 34, 60, 81}, // dyno
    {0xAE, 0x1FFDA, true, 283, 47, 316, 94}, // wheel
    {0, 0x1FFD9, true, 278, 336, 307, 378}, // save
    {0, 0x1FFD8, true, 324, 336, 353, 378}, // load
    {0, 0x1FFD5, true, 381, 336, 410, 378}, // menu
    {0, 0x1FFD2, true, 183, 243, 216, 290}, // two players
};
inline constexpr Place kDistrictPlaces[] = { // with the second districts
    {0, 0x869, false, 172, 30, 205, 77}, // north
    {0, 0xD39, false, 18, 151, 50, 198}, // west
    {0, 0x407, false, 428, 41, 461, 89}, // east
    {0, 0xB39, false, 326, 257, 359, 305}, // south
    {0, 0x398, false, 239, 139, 283, 203}, // home
    {0, 0x3A1, false, 162, 329, 195, 377}, // test
    {0xAE, 0x3B9, false, 361, 34, 394, 81}, // body
    {0xB0, 0x39F, false, 346, 145, 378, 193}, // license
    {0xAF, 0x33F, false, 136, 137, 174, 193}, // race
    {0x0B, 0, false, 446, 361, 497, 395}, // exit
    {0, 0x1FFFF, false, 433, 156, 466, 203}, // garage
    {0, 0x1FFFE, false, 234, 265, 267, 313}, // tuning
    {0, 0x1FFFD, false, 126, 253, 159, 300}, // circuits
    {0, 0x1FFFC, false, 33, 261, 65, 308}, // used
    {0, 0x1FFE8, true, 82, 329, 114, 377}, // workshop
    {0, 0x1FFDB, true, 27, 34, 60, 81}, // dyno
    {0xAE, 0x1FFDA, true, 283, 47, 316, 94}, // wheel
    {0, 0x1FFD9, true, 278, 336, 307, 378}, // save
    {0, 0x1FFD8, true, 324, 336, 353, 378}, // load
    {0, 0x1FFD5, true, 381, 336, 410, 378}, // menu
    {0, 0x1FFD2, true, 183, 243, 216, 290}, // two players
    {0, 0x1E000, true, 462, 53, 487, 89}, // east2
    {0, 0x1E001, true, 206, 41, 231, 77}, // north2
    {0, 0x1E002, true, 361, 269, 385, 305}, // south2
    {0, 0x1E003, true, 52, 162, 77, 198}, // west2
};
// The pictures by number: 1 this map, 2 the same with the second districts, from 3 on the cities (town_map.h).
struct Image { int width = 0, height = 0; std::vector<uint32_t> rgba; };
const Image& Picture(int number); // from licence_page::kFirstPicture on a page of the licence centre, without marks;
                                  // decoded once; of the cities the last one is kept, until the next call for another
// GT2_OLD_MAPS: "1" shows the disc's maps again, "cities" only those of the cities.
bool Old(bool cities);
// The split-screen race with a friend (tools/gt2game/two_players.h). This switch takes it out of the game: its sign, its place on
// the map and with them the only way in. GT2_NO_SPLIT=1 does the same without a new build.
inline constexpr bool kTwoPlayers = true;
bool TwoPlayers();
} // namespace gt2::city_map

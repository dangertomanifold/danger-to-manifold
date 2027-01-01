#pragma once
// The Body Shop's iconic colours: famous paints that any car can have, beside the ones its maker sold it in.
// GarageCar::paint keeps the letter of a factory paint in its low byte, as the original does, and beside it the number of the iconic
// colour over it. Whatever reads the letter alone (an older version of ours too) sees the factory paint.
// An INDEX of a paint, as the 3D views take it, is the index of the factory paint with the number in the same place.
// The numbers are SAVED: a new colour goes to the end of kSpecials, and takes a place in kShelf.
#include <array>
#include <cstddef>
#include <cstdint>

namespace gt2::special {
struct Colour {
    const char* name;
    uint32_t rgb; // red lowest
    bool metallic;
    const char* text;
};
constexpr uint32_t Hex(uint32_t hex) { return hex >> 16 | (hex & 0xFF00) | (hex & 0xFF) << 16; }
inline constexpr std::array<Colour, 36> kSpecials{{
    {"Nardo Grey", Hex(0x8A8D8F), false, "Named after the test track in the south of Italy. It looks like polished primer."},
    {"Lava Grey", Hex(0x46484C), true, "Dark as cooled lava, with a fine pearl in it."},
    {"KLM Blue", Hex(0x00A1DE), false, "The light blue of the Dutch airliners. A favourite of the Volkswagen scene."},
    {"Chalk", Hex(0xD6D5CC), false, "Between white and grey. It started a whole fashion for flat colours."},
    {"Riviera Blue", Hex(0x2593CF), false, "The bright blue of the last air-cooled cars from Stuttgart, 1994 to 1996."},
    {"Laguna Seca Blue", Hex(0x3A78C4), false, "Named after the American track. Made famous by the BMW M3 E46."},
    {"Gulf Blue", Hex(0x9DCBE2), false, "The pale blue that won at Le Mans in 1968 and 1969."},
    {"Moonstone Blue", Hex(0x8BA5C4), true, "The colour of the Sierra RS Cosworth."},
    {"Bayside Blue", Hex(0x174FB0), true, "The colour of the Skyline GT-R R34."},
    {"World Rally Blue", Hex(0x153F9E), true, "The blue of the Impreza. Gold wheels go with it."},
    {"Estoril Blue", Hex(0x1E4291), true, "Named after the track in Portugal. The BMW M3 E36 wore it."},
    {"Le Mans Blue", Hex(0x1A2C62), true, "The deep blue of the BMW M5 E39."},
    {"Mint Green", Hex(0x9AD8BE), false, "A pastel of the early nineties. Few had the courage to order it."},
    {"Viper Green", Hex(0x3CA43A), false, "A loud green of the seventies."},
    {"Verde Ithaca", Hex(0x8FCB2B), false, "Bright lime from Italy, made for cars with doors that open upwards."},
    {"Isle of Man Green", Hex(0x0F5A4B), true, "Named after the island of the motorcycle races."},
    {"British Racing Green", Hex(0x0F3B29), false, "The colour of British racing cars since the beginning of the sport."},
    {"Dakar Yellow", Hex(0xF2B80C), false, "The warm yellow of the BMW M3 E36."},
    {"Speed Yellow", Hex(0xFBD015), false, "The colour of a warning sign. Nobody overlooks it."},
    {"Phoenix Yellow", Hex(0xC7A93A), true, "A yellow that turns gold in the sun. From the BMW M3 E46."},
    {"Liquid Yellow", Hex(0xDDB91C), true, "The pearl yellow of the fastest Renaults."},
    {"Inka Orange", Hex(0xE8661C), false, "The colour of the BMW 2002 in the seventies."},
    {"Lava Orange", Hex(0xF2501E), false, "An orange that glows like its name."},
    {"Guards Red", Hex(0xD2151D), false, "The red of the eighties: big wing, wide arches."},
    {"Rosso Corsa", Hex(0xC80A10), false, "Italy's racing red."},
    {"Tornado Red", Hex(0xC4161F), false, "The red of the Golf GTI."},
    {"Imola Red", Hex(0xA81220), false, "Named after the track in Italy. A dark, serious red from BMW."},
    {"Soul Red", Hex(0x8E0F20), true, "Mazda's deep red, as if it was lit from inside."},
    {"Rubystone Red", Hex(0xC4145C), false, "They call it red. Everybody can see that it is pink."},
    {"Midnight Purple", Hex(0x35204F), true, "Black in the shade, purple in the sun. From the Skyline GT-R R33."},
    {"Techno Violet", Hex(0x40357F), true, "A violet of the nineties from the BMW M3 E36."},
    {"Plum Crazy", Hex(0x5E2A8C), true, "Purple of the American muscle cars, 1970."},
    {"Championship White", Hex(0xF1ECDA), false, "Honda's warm racing white. Every Type R should have it."},
    {"Alpine White", Hex(0xF3F5F5), false, "Clean, cold white from BMW."},
    {"Silver Birch", Hex(0xB9BBB2), true, "The silver of the most famous secret agent's car."},
    {"Brilliant Black", Hex(0x0C0C0E), false, "Plain black without a grain of metal. Keep a cloth at hand."}}};
// As they stand in the shop: the three everybody asks for first, then whites and blacks, then around the wheel.
inline constexpr std::array<uint8_t, kSpecials.size()> kShelf{1, 2, 3, 4, 35, 36, 33, 34, 7, 5, 6, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32};

constexpr uint32_t kMark = 0x5C000000; // no word of the original looks like it: those are a letter, at most with its sign spread
constexpr bool Valid(uint32_t number) { return number >= 1 && number <= kSpecials.size(); }
constexpr const Colour& Of(uint32_t number) { return kSpecials[number - 1]; }
// GarageCar::paint, and the paint of a replay's car
constexpr uint32_t NumberOf(uint32_t word) { return (word & 0xFF000000u) == kMark && Valid(word >> 8 & 0xFFFF) ? word >> 8 & 0xFFFF : 0; }
constexpr uint32_t With(uint32_t word, uint32_t number) { return Valid(number) ? kMark | number << 8 | (word & 0xFF) : NumberOf(word) ? word & 0xFF : word; }
// the index
constexpr uint32_t Index(uint32_t factory, uint32_t number) { return (factory & 0xFF) | number << 8; }
constexpr uint32_t FactoryIndex(uint32_t index) { return index & 0xFF; }
constexpr uint32_t IndexNumber(uint32_t index) { return Valid(index >> 8) ? index >> 8 : 0; }
constexpr uint16_t Chip(uint32_t rgb) { return uint16_t((rgb >> 3 & 31) | (rgb >> 11 & 31) << 5 | (rgb >> 19 & 31) << 10); } // 15 bits

static_assert([] {
    std::array<bool, kSpecials.size() + 1> seen{};
    for (const uint8_t n : kShelf) { if (!Valid(n) || seen[n]) return false; seen[n] = true; }
    return true;
}());
static_assert(NumberOf(With('b', 36)) == 36 && (With('b', 36) & 0xFF) == 'b' && With(With('b', 3), 0) == 'b' && !NumberOf(0xFFFFFFE2u));
} // namespace gt2::special

#pragma once
// The pictures of our own garage: the room behind the turntable, drawn for the game's menu camera,
// and a car for the card of each make. Own drawings.
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

#include "gt2formats/png_reader.h"

namespace gt2game::garage_room {
namespace data {
#include "garage_room.inc"
}

struct Car { int width = 0, height = 0; std::vector<uint32_t> pixels; }; // alpha in the top byte
enum Room { kHall, kSalon };

inline Car Decode(const uint64_t* words, size_t bytes, uint32_t opaque) {
    const auto png = gt2::DecodePng({reinterpret_cast<const uint8_t*>(words), bytes});
    Car out{png.width, png.height, std::vector<uint32_t>(png.rgba.size() / 4)};
    for (size_t i = 0; i < out.pixels.size(); i++) {
        const uint8_t* p = &png.rgba[i * 4];
        out.pixels[i] = uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24 | opaque;
    }
    return out;
}

// The whole page, 1280 x 720.
inline const std::vector<uint32_t>& Picture(Room room) {
    static const Car hall = Decode(data::kHallPng, data::kHallBytes, 0xFF000000u), salon = Decode(data::kSalonPng, data::kSalonBytes, 0xFF000000u);
    return room == kHall ? hall.pixels : salon.pixels;
}

// The car on the card of a make; null for one that has no picture yet.
inline const Car* CarOf(std::string_view make) {
    static const std::vector<Car> cars = [] {
        std::vector<Car> out;
        for (const auto& c : data::kCars) out.push_back(Decode(c.png, c.bytes, 0));
        return out;
    }();
    for (size_t i = 0; i < cars.size(); i++)
        if (data::kCars[i].make == make) return &cars[i];
    return nullptr;
}
} // namespace gt2game::garage_room

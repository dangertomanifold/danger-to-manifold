#pragma once
// The Body Shop's Styling parts: things that change the look of a car and nothing else.
// A PART is one row in kParts: a place on the car with its stock look and the options that can go there. A new option is one
// line; a new kind of thing also needs its shape (gt2view/car_looks.h changes the car's own model, styling_shapes.h adds to it).
// Which cars take a part: `cars` names their models, or, when it is empty, the model itself says so (SceneAssets::StylingKinds).
// The configuration keeps the option of each place as a number in its own bits (car_params.h, StylingBits). `shift`, `width` and an
// option's `value` are SAVED: they never change. Exhaust tips and calipers will not fit any more: they go beside the save, as the
// dyno's maps do. Parts that were withdrawn left their bits in old saves, StylingBits drops them: 4, 5 and 12 (window tint, mirrors taken off),
// 2, 3 (spoiler taken off), 9 to 11 (windscreen strip) and 13 (roof rails taken off).
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

#include "gt2formats/car_info.h"
#include "gt2formats/car_params.h"

namespace gt2::styling {
enum class Kind { kAngelEyes, kLampColour, kRearLamps, kCount };
struct Option {
    int value;
    const char* name;
    int price; // dollars, whatever the car
    const char* text;
};
struct Part {
    Kind kind;
    int shift, width;
    const char *name, *stock, *back; // the place; its stock look; what is said when that is back
    std::span<const Option> options;
    std::string_view cars; // models (bodies, kits included), separated by spaces
    int bought = 0; // the value of a part that was paid for and is off the car: it goes back on for nothing
};
inline constexpr Option kRings[] = {{3, "CCFL Angel Eyes", 150, "Projector headlights with four light rings. They glow by day and shine at night."}};
inline constexpr Option kColours[] = {
    {1, "Yellow, French style", 40, "Yellow bulbs, as every car in France had until 1993. The light on the road turns yellow."},
    {2, "Xenon, 6000 K", 180, "Cold white gas discharge lamps with a hint of blue."}};
inline constexpr Option kSmoked[] = {{1, "Smoked", 90, "Dark film on the rear lamps. The brake lights still shine through."}};
inline constexpr Part kParts[] = {
    {Kind::kAngelEyes, 0, 2, "Headlights", "Stock", "The stock headlights are back.", kRings, "zbe8n zbe8r zbf8n zbf8r zbm3n", 1},
    {Kind::kLampColour, 7, 2, "Headlight colour", "Stock", "The stock bulbs are back.", kColours, ""},
    {Kind::kRearLamps, 6, 1, "Rear lamps", "Stock", "The film is off.", kSmoked, ""},
};
constexpr const Part& PartOf(Kind kind) {
    for (const Part& p : kParts) if (p.kind == kind) return p;
    return kParts[0];
}

constexpr uint32_t Bit(Kind kind) { return 1u << int(kind); }
// The parts of a car; `kinds`: a Bit for each part its model can take.
inline std::vector<const Part*> PartsOf(uint32_t model, uint32_t kinds) {
    std::vector<const Part*> out;
    for (const Part& p : kParts)
        if (p.cars.empty() ? (kinds & Bit(p.kind)) != 0 : p.cars.find(UnpackCarId(model)) != std::string_view::npos) out.push_back(&p);
    return out;
}
constexpr int ValueOf(uint32_t bits, const Part& p) { return int(bits >> p.shift & ((1u << p.width) - 1)); }
constexpr int ValueOf(uint32_t bits, Kind kind) { return ValueOf(bits, PartOf(kind)); }
constexpr uint32_t With(uint32_t bits, const Part& p, int value) { return (bits & ~(((1u << p.width) - 1) << p.shift)) | uint32_t(value) << p.shift; }
// The option on the car, counted from 1; 0 = stock.
constexpr int Fitted(uint32_t bits, const Part& p) {
    for (size_t i = 0; i < p.options.size(); i++) if (p.options[i].value == ValueOf(bits, p)) return int(i) + 1;
    return 0;
}
constexpr uint32_t Fit(uint32_t bits, const Part& p, int option) { // 0 = back to stock
    return With(bits, p, option ? p.options[size_t(option - 1)].value : Fitted(bits, p) || ValueOf(bits, p) ? p.bought : 0);
}
constexpr int Price(uint32_t bits, const Part& p, int option) {
    return !option || option == Fitted(bits, p) || (p.bought && ValueOf(bits, p) == p.bought) ? 0 : p.options[size_t(option - 1)].price;
}
// What changes the car's own model: another set of these loads the car again (SceneAssets::UseCar, `look`).
constexpr uint32_t kModelBits = 0x01C0;
} // namespace gt2::styling

namespace gt2 {
// How a car is to be loaded: bit 0 the carbon bonnet, above it the Styling parts that change its model.
constexpr uint32_t kLookStyling = 1;
inline uint32_t LookOf(const CarParamTables& tables, const CarConfig& config) {
    return uint32_t(HasCarbonBonnet(tables, config)) | (StylingBits(config) & styling::kModelBits) << kLookStyling;
}
} // namespace gt2
static_assert(gt2::styling::kModelBits == (1u << 6 | 3u << 7));

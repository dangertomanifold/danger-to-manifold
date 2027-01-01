#pragma once
// The race HUD's own gauges: a rev counter with the gear and the speed, a boost gauge, and for the
// cars of the dyno a mixture gauge with a knock warning. The Tuning Shop sells digital ones. The faces are painted once into an atlas in the external
// texture store; a frame only places textured quads, in the HUD's 320 x 240 layout (right-anchored).
#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace gt2view {

struct GaugeFace { // what the painted faces depend on
    int thousands = 8;     // the end of the rev scale
    int redRpm = 7000;     // the red zone starts here
    int boostTop = 0;      // bar, 0 = no boost gauge
    bool mixture = false;  // a car with a dyno map
    bool diesel = false;   // runs much leaner: 14 to 24 instead of 10 to 16
    // In the style of the BMW E46: a speedometer and a rev counter side by side, the consumption's needle in the foot of the
    // rev counter and the board computer in amber dots below. Else the one rev counter with figures for the speed.
    bool e46 = false, metric = true;
    int speedTop = 260;                // the end of the speed scale
    int economyUnit = 0;               // of the consumption's scale: Consumption::unit
    bool digitalBoost = false, digitalMixture = false; // the Tuning Shop's gauges: figures in a ring of LEDs instead of a dial
    int period = 0; // period::Style: the gauges of the car's decade in the place of the E46's (`e46` is set as well)
    bool automatic = false; // the gearbox shifts: a cluster with a place for it shows P R N D
    bool psi = false; // the boost gauge: -15 to 30 or 45 psi instead of -1 to 2 or 3 bar
    bool fahrenheit = false; // the sign behind a cluster's oil temperature
    int surround = 1; // of one model's cluster: 0 = the dials alone, 1 = half of the road through what is round them, 2 = all of it solid
    bool operator==(const GaugeFace&) const = default;
};

struct Consumption { // the trip computer: what the engine burns now and since the start
    int unit = 0;                  // 0 = not shown, 1 = l/100 km, 2 = UK mpg, 3 = US mpg
    double now = -1, average = -1; // litres per 100 km, below 0 = nothing to say yet
    double hard = 50;              // litres per 100 km of a hard race in this car: what the colours are measured by
    double needle = -1;            // km per litre the needle stands at, gliding to `now`; below 0 = it stands at `now`
    double AtNeedle() const { return needle < 0 ? now : 100 / std::max(needle, .05); } // litres per 100 km
};

struct GaugeState { // one frame
    int rpm = 0, shiftRpm = 7000, gear = 1; // gear 0 = reverse, -1 = neutral
    int speed = 0;
    bool metric = true, clutch = true;
    double boost = 0, afr = 14.7; // bar, air-fuel ratio
    bool knock = false, slip = false; // slip: the clutch does not hold the engine's torque, the gear turns red
    int coolant = 0; // degrees C, 0 = not shown
    bool timed = false; // `delta`: seconds behind (+) or ahead of (-) the best lap
    double delta = 0;
    int engineLamp = 0; // 1 = CHECK ENGINE in orange, 2 = STOP ENGINE in red
    std::array<int, 3> aids{}; // the lamps of ABS, TC, ESP: 0 = not there, 1 = between two flashes, 2 = lit
    bool misfire = false; // COILS MISFIRE: too much boost for the stock coils
    int colour = 0; // of the digital gauges: 0 as made, 1 red, 2 green, 3 blue, 4 amber
    double litres = -1;   // in the tank, below 0 = not shown
    int fuelLow = 0;      // 1 = little left: orange, 2 = OUT OF FUEL
    Consumption consumption;
    int engineMap = 0;    // the ECU's map the engine is on, dyno::Mode + 1; 0 = not shown
    int fuelShort = 0;    // the engine runs lean: 1 = INJECTORS MAXED, 2 = FUEL PUMP MAXED
    double hours = 10.15; // the time of day, for the cheap hatchback's clock
    double tankShare = -1; // how full the tank is, below 0 = not known
    double odometer = -1;  // km on the clock, below 0 = not known
    bool tampered = false; // it was turned back once
    double size = 1;       // of the gauges in the right corner, from F10
};

struct GaugeQuad { // corners top left, top right, bottom right, bottom left
    std::array<float, 4> x{}, y{}, u{}, v{};
    std::array<uint8_t, 3> color{255, 255, 255};
    bool left = false; // stands at the left edge of a wide screen, not at the right one
};

constexpr int kCoolantWarm = 106, kCoolantHot = 114; // the coolant figure turns orange, red

constexpr int kGaugeAtlas = 1024, kGaugeAtlasH = kGaugeAtlas + 40 + 520 + 40; // texels; the names of the ECU's maps, the faces of period_gauges.h, the names of the faults

// The figure for `litres` per 100 km, "--" for none.
std::string ConsumptionText(double litres, int unit);
// Green, yellow, orange, red and what lies between: `low` and `high` are the shares of `hard` that are all green and all red.
std::array<uint8_t, 3> ConsumptionColour(double litres, double hard, double low, double high);

GaugeFace GaugeFaceOf(int revLimitRpm, int shiftRpm, int boostCap, bool mixture, bool diesel = false, bool digitalBoost = false, bool digitalMixture = false);
GaugeFace E46FaceOf(GaugeFace face, bool metric, double topKmh, const Consumption& consumption);
GaugeFace PeriodFaceOf(GaugeFace face, int style, bool metric, double topKmh, const Consumption& consumption); // style: period::Style, not kNone
std::vector<uint32_t> PaintGaugeAtlas(const GaugeFace& face); // RGBA8, straight alpha
std::vector<GaugeQuad> BuildGauges(const GaugeFace& face, const GaugeState& state, bool revs, bool turbo);

// A view of the split screen: the same gauges smaller, in the corners of the upper (0) or lower (1) half, from an atlas made smaller once.
constexpr int kHalfGaugeAtlas = 752, kHalfGaugeAtlasH = (kGaugeAtlasH * kHalfGaugeAtlas + kGaugeAtlas - 1) / kGaugeAtlas;
std::vector<uint32_t> HalfGaugeAtlas(const std::vector<uint32_t>& atlas);
double HalfGaugeSize(const GaugeFace& face); // how much larger than in the whole picture: the clusters of a decade have the room, one model's does not
std::vector<GaugeQuad> HalfGauges(std::vector<GaugeQuad> quads, int view); // BuildGauges' quads, moved and with the small atlas' texels

// The course from above in the bottom left corner: painted once a race, a frame places the picture and a dot per car.
constexpr int kMapTexelsW = 512, kMapTexelsH = 512; // the dots' cells in the last 64 rows
struct CourseMapPicture {
    std::vector<uint32_t> px;              // RGBA8, straight alpha
    double centreX = 0, centreZ = 0, scale = 0; // the metres in the middle, texels per metre
    double w = 0, h = 0;                   // the part in use, texels
};
struct MapDot { double x = 0, z = 0; bool player = false; }; // metres
CourseMapPicture PaintCourseMap(const std::vector<std::array<float, 2>>& line, bool ring, size_t mark = 0); // metres: x, z; `mark`: the point with the red line
std::vector<GaugeQuad> BuildCourseMap(const CourseMapPicture& map, const std::vector<MapDot>& dots, bool overGauges, bool overTag = false); // their u, v: of the picture
// The D-pad's sign (HudFrame::padTag) beside the left gauges, or in their corner.
constexpr int kPadTagW = 1024, kPadTagH = 128; // the most it takes: it is drawn as large as the screen shows it
constexpr double kPadTagUnits = 12.5;          // its height on the 320 x 240 screen
GaugeQuad PadTagQuad(int width, int height, bool besideGauges, bool besideDiscMap);
bool GaugesOnTheLeft(const GaugeFace& face, bool turbo); // the boost and the mixture gauge stand below the map

} // namespace gt2view

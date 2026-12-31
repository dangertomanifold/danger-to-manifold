#pragma once
// The gauges of the car's own decade: 60s chrome, 70s tubes, 80s early digital, 90s in two styles, each with its odometer on drums
// or in a display and the dot of a clock that was turned back. The faces and the moving parts are painted once into the atlas of
// race_gauges.h; a frame places quads. Own drawings, no badges.
#include <cstdint>
#include <vector>

namespace gt2view {
struct GaugeFace;
struct GaugeState;
struct GaugeQuad;

namespace period {
enum Style { kNone, k60s, k70s, k80s, k90s, k90sVag }; // GaugeFace::period; none = from 2000 on, or not known
Style StyleOf(int year, bool vag);
int Year(int year); // of the disc's tables: two digits

// The cluster is kW x kH of its own units, one texel each, in the rows of the atlas from kRow on; the moving parts take the place of the E46 dials.
constexpr int kW = 1000, kH = 520, kRow = 1064;
constexpr double kScale = .1905, kRight = 312, kBottom = 234; // in the HUD's layout before the cluster is drawn smaller
constexpr double X(double x) { return kRight - (kW - x) * kScale; }
constexpr double Y(double y) { return kBottom - (500 - y) * kScale; }
constexpr double kSpeedX = X(212), kTachX = X(788);

void Paint(const GaugeFace& face, std::vector<uint32_t>& atlas, int width);
void Build(std::vector<GaugeQuad>& quads, const GaugeFace& face, const GaugeState& state);
// The rev counter's place for the glow of the shift light, in the layout; radius 0 = none.
struct Round { double x = 0, y = 0, r = 0; };
Round Tach(const GaugeFace& face);
} // namespace period
} // namespace gt2view

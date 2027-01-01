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
enum Style { kNone, k60s, k70s, k80s, k90s, k90sVag, // GaugeFace::period; none = from 2000 on, or not known
             kAlfa, kLexus, // painted here; from kPorsche on the rows of model_gauges.inc, in this order
             kPorsche, kMini, kR34, kS2000, kS13, kFd, kMx5, kMx5Na, kR32, kR33, kNsx, kImpreza, kImpreza2, kGc8, kGc8Sti, kFc, kGolf4, kGolf4R, kS14, kE36, kE46, kAlfa156, kCivic, kCivicR, kCivicEg, kP106Y, kP106W, kP106D, kAe86D, kAe86, kEvo4, kEvo6, kEvoRed, kEvoWide, kEvo7, kSupra, kSupraRace, kSupraWhite, kIbiza, kGolf1, kGolf1P, kGolf1W, kGolf1G, kP205, kP205R, kC5, kGolf5, kZ31, kFdRed, kE39, kE39Day, kZ33, kZ33Sport, kZ33Blue, kZ33Net, kZ33White, kZ33Cyan, kBenz, kBenzNight, kBenzWhite, kBenzLime, kBenzWood, kBenzOld, kSlk, kSlkBlack, kSlkRed, kClk, kClkBlue, kClkWhite, kEKl, kEKlBlack, kEKlSport, kE30, kE30Night, kE30M, kE30Yellow, kE30Blue, kE34, kE34M, kE28, kE28Diesel, kE28M, kE38, kE38Day, kE38Amber,
    kT18, kT18White, kT20, kT20Red, kT20Night, kT20Blue, kT23, kT23Amber, kT23Blue, kT23Thin, kT23Red, kClio, kZ32, kZ32Cream, kMr2, kMr2Turbo, kMr2Chrome,
    kA70, kA70Sport, kA70Night, kJzx, kJzxRed, kJzxWhite, kJzxSport, kDc2, kDc2Silver, kDc2White, kDc2Red, kDc5, kDc5Red, kPre3, kPre3Night, kPre4, kPre5, kPre5Blue, kPre5Sky,
    kP206, kGalant, kLegacy, kCamaro, kCobra, kViper, kEscort, kEscortNight, kSierra, kGolf2, kAudi, kAudiWhite, kTt, kClio2, kP306, kFto, kRx8,
    kGto, kGtoNight, kGtoWhite, kGtoTurbo, kC4Digital, kC4, kC4White, kC4Red, kC4Amber, kStyles }; // the cluster of one model, only for the cars that had it: larger, the dials opaque, half of the road through the surround
Style StyleOf(int year, bool vag);
int Year(int year); // of the disc's tables: two digits

// The cluster is kW x kH of its own units, one texel each, in the rows of the atlas from kRow on; the moving parts take the place of the E46 dials.
constexpr int kW = 1000, kH = 520, kRow = 1064;
constexpr double kRight = 312, kBottom = 234; // in the HUD's layout before the cluster is drawn smaller
constexpr bool OfModel(int style) { return style >= kAlfa; }
constexpr double Scale(int style) { return OfModel(style) ? .2347 : .1905; }
constexpr double X(double x, int style) { return kRight - (kW - x) * Scale(style); }
double Y(double y, int style); // the body stands on kBottom, gauge_feet.inc
// The plates above the cluster (the ECU's map, the lamps; the time to the best lap): over the left and the right dial.
struct Place { double left, right, y, rightY; };
Place Plates(const GaugeFace& face);
// The end of the speed scale for a car that does `top` (km/h or miles): a real cluster keeps its own as long as that is enough.
int SpeedTop(int style, bool metric, double top);

bool HasSelector(int style); // a cluster with a place for P R N D
void Paint(const GaugeFace& face, std::vector<uint32_t>& atlas, int width);
void Build(std::vector<GaugeQuad>& quads, const GaugeFace& face, const GaugeState& state);
// The rev counter's place for the glow of the shift light, in the layout; radius 0 = none.
struct Round { double x = 0, y = 0, r = 0; };
Round Tach(const GaugeFace& face);
} // namespace period
} // namespace gt2view

// Part of period_gauges.cpp: the clusters of single models that stand on a drawn body (gauge_faces.inc) and share one painter. A row of
// kModels says where the scales, the needles and the figures are; a new cluster is a body, a row and a name in tools/gt2game/period_cars.h.
constexpr double kSansCap = .688, kGeoCap = .695, kWideCap = .75, kDinCap = .70; // a capital in parts of the letter's size
enum Face { kGeoFace, kWideFace, kSansFace, kDinFace, kItalFace };
constexpr double Cap(Face f) { return f == kGeoFace ? kGeoCap : f == kWideFace ? kWideCap : f == kDinFace ? kDinCap : kSansCap; }

struct Letters { double size = 0, r = 0, shift = 0; }; // on the radius r, further in by `shift` at the dial's sides; size 0 = as the others
struct Scale_ {
    double x = 0, y = 0, r = 0, a0 = 0, a1 = 0; // the dial, the angles of nothing and of the scale's end
    double top = 0, mph = 0;             // that end: km/h and miles, or thousands of revolutions
    double step = 0; int parts = 1, middle = 1; // of the figures; marks between two of them, every how many is of middle length
    double out = 0, big = 0, mid = 0, small = 0, wBig = 0, wMid = 0, wSmall = 0; // the marks' outer end, their inner ends, their widths
    Face face = kSansFace; Letters letters{}, wide{}, other{}; // `wide`: from 100 on, `other`: every second figure
    double lean = 0, stretch = 1, bold = 0; bool turned = false;
    double bendAt = 0, bendTo = 0;       // the scale runs evenly up to this value at this angle, and evenly from there on
};
struct RedZone { double r = 0, w = 0; Rgb c{}; int stripes = 0; bool ink = false, bare = false; }; // `ink`: the marks and figures are red too; `bare`: no small marks in it
struct Hand { double r = 0, back = 0, w = 0, hub = 0; Rgb c{}, light{}; bool chrome = false; }; // a needle; back below 0 = it starts beside the hub
enum Kind { kFuel, kTemp, kOil, kBoost, kStill };
struct Small { Kind kind = kStill; double x = 0, y = 0, a0 = 0, a1 = 0, r = 0, w = 0, hub = 0, back = 0; };
enum OdoKind { kFigures, kInk, kDrums, kSegments };
struct Odo { OdoKind kind = kFigures; double x = 0, y = 0, size = 0; Rgb c{}; DrumLook drum{}; }; // centred
struct Gear { double x = 0, y = 0, size = 0; Rgb c{}; };
struct Word { double x = 0, y = 0, size = 0; Face face = kSansFace; }; // km/h
struct Model {
    Scale_ speed, revs; RedZone red; Rgb ink; bool glow; Word unit; Hand hand, revHand; std::array<Small, 5> smalls; Odo odo; Gear gear; double top; Rgb trip; // trip: the colour of the computer added above the cluster; black = none
};
constexpr Rgb C(int r, int g, int b) { return {r / 255., g / 255., b / 255.}; }
constexpr Rgb kDarkHub = C(24, 24, 25), kNoTrip{};
constexpr DrumLook kBlackDrums{C(20, 20, 21), C(235, 235, 228), C(225, 222, 214), C(15, 15, 15)};
constexpr DrumLook kRedDrums{C(20, 20, 21), C(255, 96, 70), C(225, 222, 214), C(15, 15, 15)}, kLightDrums{C(226, 232, 226), C(20, 22, 22), C(226, 232, 226), C(20, 22, 22)};
constexpr Hand Red(double r, double back, double w, double hub, Rgb c, Rgb light) { return {r, back, w, hub, c, light}; }

constexpr Model kModels[] = {
    // porsche
    {{258, 258, 136, -138, 34.8, 320, 200, 50, 5, 9, 123, 107, 113, 113, 4.6, 2.2, 2.2, kWideFace, {13.5, 88}, {}, {}, 0, 1, .6}, {500, 240, 180, -104, 104, 8, 8, 1, 10, 5, 162, 139, 147, 150, 6, 2.6, 2.6, kWideFace, {23, 116}, {}, {}, 0, 1, 1},
     {0, 0, C(240, 48, 26), 0, true}, C(240, 240, 238), false, {258, 204, 8, kWideFace}, Red(116, 0, 7, 17, C(240, 48, 26), C(255, 140, 110)), Red(150, 0, 9, 22, C(240, 48, 26), C(255, 140, 110)),
     {{{kStill, 140, 288, -75.3, -75.3, 92, 6, 12}, {kOil, 860, 288, 132, 37, 92, 6, 12}, {kTemp, 738, 212, -42, 36, 58, 6, 13}, {kFuel, 776, 276, 132, 44, 80, 6, 13}, {}}}, {kFigures, 250, 357, 21, C(255, 104, 52)}, {560, 342, 66, C(255, 104, 52)}, 37, kNoTrip},
    // mini
    {{501, 222, 164, -130, 130, 200, 120, 20, 5, 9, 146, 137, 137, 137, 6, 2.6, 2.6, kDinFace, {30, 118}, {24, 118}, {}, 0, 1, 0, true}, {824, 225, 108, -147, 113, 8, 8, 1, 5, 9, 101, 87, 93, 93, 4.6, 2.2, 2.2, kDinFace, {24, 70}},
     {0, 0, C(236, 60, 34), 0, true}, C(238, 236, 226), false, {501, 265, 19, kDinFace}, {134, -20, 4.4, 22, C(238, 236, 226), C(255, 255, 250), true}, {92, -14, 3.6, 16, C(238, 236, 226), C(255, 255, 250), true},
     {{{kStill, 101, 214, 171, 171, 49, 3, 0, -20}, {kOil, 241, 137, 238, 122, 49, 3, 0, -20}, {kTemp, 240, 297, 238, 122, 49, 3, 0, -20}, {kFuel, 501, 304, 208, 152, 62, 3, 0, -34}, {}}}, {kDrums, 501, 181, 14.5, {}, kBlackDrums}, {530, 475, 26, C(22, 22, 22)}, 6, kNoTrip},
    // r34
    {{684, 226, 162, -125, 125, 320, 200, 20, 2, 9, 160, 139, 148, 148, 4.4, 2.2, 2.2, kGeoFace, {20, 114}, {}, {14, 122}}, {322, 226, 162, -126, 127.2, 11, 11, 1, 5, 9, 160, 138, 147, 147, 4.4, 2.2, 2.2, kGeoFace, {25, 119}, {}, {}, 0, 1, 0, false, 3, -84},
     {161, 17, C(204, 86, 44)}, C(74, 58, 54), false, {684, 280, 14, kWideFace}, Red(150, 42, 8, 24, C(238, 34, 44), C(255, 130, 130)), Red(150, 42, 8, 24, C(238, 34, 44), C(255, 130, 130)),
     {{{kTemp, 66, 348, 138, 42, 86, 6, 17, 22}, {kFuel, 934, 348, -138, -42, 84, 6, 17, 22}, {kOil, 322, 298, 232, 128, 66, 4, 0, -14}, {}, {}}}, {kInk, 700, 338, 17, C(34, 22, 36)}, {503, 373, 60, C(255, 70, 40)}, 37, C(232, 160, 255)},
    // s2000: FaceS2000
    {{0, 0, 0, 0, 0, 240, 160, 20}, {0, 0, 0, 0, 0, 9, 9, 1}, {}, C(238, 230, 222), false, {}, {}, {}, {}, {kSegments, 0, 0, 0, C(255, 240, 205)}, {}, 7, C(255, 140, 30)},
    // s13
    {{364.5, 250, 117, -108, 108, 180, 120, 20, 10, 5, 116, 101, 104, 108, 3, 1.5, 1.1, kWideFace, {12.8, 84}, {12.8, 81}, {}, 0, 1, .5}, {624.8, 250, 117, -107, 107, 9, 9, 1, 10, 5, 116, 101, 104, 108, 3, 1.5, 1.1, kWideFace, {15.5, 84}, {}, {}, 0, 1, .5},
     {114, 6.5, C(222, 44, 70), 0, true, true}, C(30, 30, 32), false, {364.5, 206, 11, kWideFace}, {107, 25, 8, 15, C(255, 255, 252), C(214, 220, 226)}, {107, 25, 8, 15, C(255, 255, 252), C(214, 220, 226)},
     {{{kFuel, 134.8, 258.6, 91, 28, 70, 8, 17}, {kTemp, 862.5, 262.6, -90, -32, 70, 8, 17}, {}, {}, {}}}, {kDrums, 316.7, 311.7, 12.6, {}, kBlackDrums}, {595.2, 316.1, 20, C(120, 240, 160)}, 91, C(120, 240, 160)},
    // fd
    {{829.6, 249, 144, -140, 140, 280, 180, 20, 4, 9, 136, 119, 127, 127, 4, 1.8, 1.8, kGeoFace, {16, 103}, {15, 100}}, {520, 210, 156, -180, 90, 9, 9, 1, 10, 5, 148, 130, 136, 139, 5, 2.4, 2.4, kWideFace, {28, 109}},
     {148, 30, C(236, 44, 30)}, C(238, 238, 234), false, {829.6, 205, 12, kWideFace}, Red(122, 32, 7, 20, C(240, 40, 30), C(255, 140, 120)), Red(140, 34, 8, 21, C(240, 40, 30), C(255, 140, 120)),
     {{{kFuel, 154.6, 304, -120, -64, 92, 5, 17}, {kOil, 302.8, 187, -120, -64, 92, 5, 17}, {kTemp, 320.8, 376, -120, -64, 92, 5, 17}, {}, {}}}, {kFigures, 829.6, 328, 20, C(255, 128, 34)}, {851.6, 349, 20, C(255, 128, 34)}, 9, C(255, 128, 34)},
    // mx5
    {{690.8, 273.8, 134, -127, 127, 240, 150, 20, 4, 2, 127, 112, 118, 121, 4, 2, 1.3, kItalFace, {17, 95}, {17, 92}}, {326.2, 272.7, 134, -127, 127, 8, 8, 1, 10, 5, 127, 112, 118, 120, 4, 2, 1.3, kItalFace, {24, 95}},
     {127, 15, C(232, 64, 40), 20, false, true}, C(52, 50, 50), false, {690.8, 323.8, 14, kItalFace}, Red(112, 48, 7, 25, C(236, 72, 46), C(255, 170, 140)), Red(112, 48, 7, 25, C(236, 72, 46), C(255, 170, 140)),
     {{{kOil, 510.6, 200.5, -60, 60, 54, 5, 17}, {kFuel, 135.4, 347.8, -60, 60, 54, 5, 17}, {kTemp, 871, 348.9, -60, 60, 54, 5, 17}, {}, {}}}, {kInk, 502.1, 375.8, 20, C(24, 30, 22)}, {509.7, 309.1, 48, C(150, 240, 150)}, 35, C(150, 240, 150)},
    // mx5na
    {{698, 269.8, 140, -126, 126, 220, 140, 20, 4, 9, 133, 115, 124, 124, 5, 2.2, 2.2, kSansFace, {18, 98}, {18, 94}}, {313.9, 269.8, 144, -126, 126, 8, 8, 1, 5, 9, 137, 118, 126, 126, 5, 2.2, 2.2, kSansFace, {25, 101}},
     {136, 9, C(240, 96, 36)}, C(236, 234, 226), false, {698, 353.8, 15, kSansFace}, Red(118, 50, 7, 25, C(226, 58, 62), C(255, 170, 165)), Red(122, 50, 7, 25, C(226, 58, 62), C(255, 170, 165)),
     {{{kOil, 508.5, 196.5, -56, 56, 54, 5, 16}, {kFuel, 94.6, 345.2, -56, 56, 54, 5, 16}, {kTemp, 905.5, 345.2, -56, 56, 54, 5, 16}, {}, {}}}, {kDrums, 698, 227.8, 15.4, {}, kBlackDrums}, {508.5, 363.1, 50, C(255, 150, 60)}, 30, C(255, 150, 60)},
    // r32
    {{362, 226, 132, -94, 142, 180, 120, 20, 4, 9, 127, 109, 116, 116, 5, 2.6, 2.6, kGeoFace, {20, 91}, {20, 88}}, {638, 226, 132, -104, 142, 9, 9, 1, 10, 5, 127, 108, 113, 116, 5, 3, 1.8, kGeoFace, {24, 90}},
     {127, 13, C(255, 40, 30), 0, false, true}, C(255, 58, 40), true, {286, 272, 14, kWideFace}, Red(118, 24, 6.5, 19, C(255, 74, 46), C(255, 190, 160)), Red(118, 24, 6.5, 19, C(255, 74, 46), C(255, 190, 160)),
     {{{kBoost, 197, 176, -96, -20, 66, 4.5, 15}, {kFuel, 139, 312, -96, -20, 66, 4.5, 15}, {kOil, 857, 176, -96, -20, 66, 4.5, 15}, {kTemp, 915, 312, -96, -20, 66, 4.5, 15}, {}}}, {kDrums, 362, 190, 15.8, {}, kRedDrums}, {656, 318, 28, C(44, 20, 6)}, 25, C(255, 96, 60)},
    // r33
    {{344.5, 214.1, 146, -90, 140.4, 320, 200, 20, 2, 9, 138, 120, 128, 128, 6, 3, 3, kWideFace, {12.6, 99}, {12.6, 97}, {8.2, 105}, 0, 1, .5}, {677.6, 213.2, 146, -180, 100.5, 11, 11, 1, 5, 9, 138, 118, 130, 130, 6, 2.6, 2.6, kWideFace, {18, 103}, {}, {}, 0, 1, .6},
     {138, 17, C(255, 116, 24), 27}, C(56, 250, 158), true, {276.5, 238.1, 10, kWideFace}, Red(126, 32, 7, 20, C(236, 34, 30), C(255, 130, 110)), Red(126, 32, 7, 20, C(236, 34, 30), C(255, 130, 110)),
     {{{kFuel, 230.1, 290.5, -130, -50, 50, 5, 13, 18}, {kTemp, 109.1, 290.5, -130, -50, 50, 5, 13, 18}, {kOil, 913.2, 279.4, -130, -50, 60, 5.5, 16, 20}, {}, {}}}, {kDrums, 348.5, 178, 17, {}, kLightDrums}, {753.6, 296.2, 23, C(56, 250, 158)}, 23, C(56, 250, 158)},
    // nsx
    {{652, 246, 138, -140, 112, 280, 180, 20, 4, 2, 133, 121, 125, 128, 3.4, 1.8, 1.1, kWideFace, {16, 108, 12}, {16, 108, 20}, {9, 112, 8}, 0, 1, .5, false, 40, -112}, {348, 246, 138, -139, 111.2, 9, 9, 1, 10, 5, 133, 120, 125, 127, 3.6, 2, 1.2, kWideFace, {20, 102}, {}, {}, 0, 1, .6},
     {133, 13, C(240, 40, 28), 0, false, true}, C(255, 150, 122), true, {652, 347, 11, kWideFace}, Red(122, 28, 10, 17, C(240, 40, 28), C(255, 120, 96)), Red(122, 28, 10, 17, C(240, 40, 28), C(255, 120, 96)),
     {{{kTemp, 128.9, 234.6, 135, 45, 56, 6, 11, 10}, {kOil, 73.4, 325.8, 135, 45, 56, 6, 11, 10}, {kFuel, 870.4, 235.4, -135, -45, 56, 6, 11, 10}, {kStill, 926.6, 327.3, -69.8, -69.8, 56, 6, 11, 10}, {}}}, {kDrums, 205.9, 368.4, 14, {}, kBlackDrums}, {367, 304, 24, C(255, 150, 122)}, 56, C(255, 150, 122)},
    // impreza
    {{759, 266, 124, -122, 122, 180, 120, 20, 4, 2, 116, 100, 105, 108, 4, 2, 2, kGeoFace, {17.5, 90, 4}, {17.5, 90, 9}, {}, .2}, {500, 204, 136, -123, 123, 9, 9, 1, 5, 9, 128, 110, 118, 118, 4.4, 2.2, 2.2, kGeoFace, {23, 95}, {}, {}, .2},
     {129, 15, C(236, 44, 30)}, C(226, 246, 228), true, {759, 224, 11, kGeoFace}, Red(105, 24, 6, 17, C(250, 190, 20), C(255, 236, 150)), Red(117, 26, 7, 17, C(250, 190, 20), C(255, 236, 150)),
     {{{kFuel, 165, 262, 127, 53, 64, 5, 12.5, 17}, {kTemp, 321, 262, -132, -48, 54, 5, 12.5, 17}, {}, {}, {}}}, {kInk, 763, 341, 18, C(14, 34, 16)}, {261, 338, 26, C(14, 34, 16)}, 21, C(190, 246, 200)},
    // impreza2
    {{759, 266, 126, -122, 122, 180, 120, 20, 10, 5, 109, 93, 98, 101, 4, 2, 1.2, kGeoFace, {17.5, 83, 4}, {17.5, 83, 9}, {}, .2}, {500, 204, 138, -123, 123, 9, 9, 1, 10, 5, 121, 104, 109, 112, 4.4, 2.2, 1.3, kGeoFace, {23, 88}, {}, {}, .2},
     {122, 3, C(255, 60, 44), 0, true}, C(150, 240, 130), true, {759, 224, 11, kGeoFace}, Red(98, 24, 6, 17, C(232, 34, 36), C(255, 130, 120)), Red(110, 26, 7, 17, C(232, 34, 36), C(255, 130, 120)),
     {{{kFuel, 165, 262, 127, 53, 64, 5, 12.5, 17}, {kTemp, 321, 262, -132, -48, 54, 5, 12.5, 17}, {}, {}, {}}}, {kInk, 763, 341, 18, C(14, 34, 16)}, {261, 338, 26, C(14, 34, 16)}, 21, C(150, 240, 130)},
    // gc8
    {{516.1, 227, 129, -130, 130, 180, 120, 20, 10, 5, 124, 110, 113, 117, 2.8, 1.8, 1.2, kSansFace, {17, 98, 5}, {17, 98, 12}, {}, 0, 1.18}, {771.6, 246.6, 112, -130, 130, 8, 8, 1, 10, 5, 107, 95, 98.5, 101, 2.8, 1.7, 1.2, kSansFace, {16.4, 83}, {}, {}, 0, 1.18},
     {107, 2.5, C(226, 40, 54), 0, true}, C(34, 36, 40), false, {516.1, 185, 9.5, kSansFace}, Red(116, 0, 7, 18, C(255, 84, 36), C(255, 178, 120)), Red(100.2, 0, 6, 15.6, C(255, 84, 36), C(255, 178, 120)),
     {{{kFuel, 190.2, 246, -86, -6, 50, 4.5, 14}, {kTemp, 295.2, 246, -86, -6, 50, 4.5, 14}, {}, {}, {}}}, {kInk, 518.1, 294, 16, C(24, 30, 22)}, {788, 330.8, 23, C(255, 150, 84)}, 35, C(255, 150, 84)},
    // gc8sti
    {{771.6, 246.6, 112, -130, 130, 180, 120, 20, 10, 5, 107, 95, 97.6, 101, 2.8, 1.8, 1.2, kSansFace, {14.7, 84.7, 4.3}, {14.7, 84.7, 10.4}, {}, 0, 1.18}, {516.1, 227, 129, -130, 130, 9, 9, 1, 10, 5, 124, 110, 114, 117, 2.8, 1.7, 1.2, kSansFace, {19, 96}, {}, {}, 0, 1.18},
     {124, 3, C(226, 40, 54), 0, true}, C(34, 36, 40), false, {771.6, 210.3, 8.2, kSansFace}, Red(100.2, 0, 6, 15.6, C(255, 84, 36), C(255, 178, 120)), Red(116, 0, 7, 18, C(255, 84, 36), C(255, 178, 120)),
     {{{kFuel, 190.2, 246, -86, -6, 50, 4.5, 14}, {kTemp, 295.2, 246, -86, -6, 50, 4.5, 14}, {}, {}, {}}}, {kInk, 773.3, 304.5, 13.7, C(24, 30, 22)}, {535.1, 324.5, 27, C(255, 150, 84)}, 35, C(255, 150, 84)},
    // fc
    {{821.8, 269.3, 145, -134, 134, 260, 160, 20, 4, 2, 139, 121, 128, 131, 5, 2.4, 2, kGeoFace, {17, 103}}, {514.9, 226.6, 157, -134, 134, 9, 9, 1, 10, 5, 149, 130, 136, 138, 6, 6, 2.2, kWideFace, {25, 112}},
     {149, 18, C(255, 138, 38), 24, false, true}, C(255, 138, 38), true, {821.8, 355.3, 14, kWideFace}, Red(126, 26, 6, 18, C(238, 226, 190), C(255, 250, 230)), Red(140, 26, 6, 19, C(238, 226, 190), C(255, 250, 230)),
     {{{kOil, 172.8, 175.6, -124, -56, 88, 4.5, 14}, {kFuel, 329, 176.6, -124, -56, 88, 4.5, 14}, {kStill, 161.6, 330, -74.7, -74.7, 88, 4.5, 14}, {kTemp, 321.6, 328.1, -124, -56, 88, 4.5, 14}, {}}}, {kDrums, 821.8, 225.3, 15.4, {}, kBlackDrums}, {447.9, 407, 22, C(255, 138, 38)}, 37, C(255, 138, 38)},
};
static_assert(std::size(kModels) == size_t(kStyles - kPorsche));
const Model& ModelOf(int style) { return kModels[style - kPorsche]; }

double At(const Scale_& s, double v, double top) { // the angle of a value on a scale that ends at `top`
    v = std::clamp(v, 0., top * 1.02);
    if (s.bendAt <= 0) return s.a0 + (s.a1 - s.a0) * v / top;
    return v < s.bendAt ? s.a0 + (s.bendTo - s.a0) * v / s.bendAt : s.bendTo + (s.a1 - s.bendTo) * (v - s.bendAt) / (top - s.bendAt);
}
double RevTop(const Model& m, double thousands) { return std::max(m.revs.top, thousands); } // a real cluster keeps its scale

Font& Of(Fonts& F, Face f) { return f == kGeoFace ? F.geo : f == kWideFace ? F.wide : f == kDinFace ? F.din : f == kItalFace ? F.ital : F.sans; }
void Write(Painter& p, Fonts& F, Face face, double x, double y, double size, const std::string& s, Rgb c, double lean = 0, double stretch = 1, double bold = 0) {
    p.lean = lean, p.stretch = stretch;
    if (bold > 0) p.Text(Of(F, face), x - bold / 2, y, size * Cap(face), s, c), p.Text(Of(F, face), x + bold / 2, y, size * Cap(face), s, c);
    else p.Text(Of(F, face), x, y, size * Cap(face), s, c);
    p.lean = 0, p.stretch = 1;
}

void DrawScale(Painter& p, Fonts& F, const Scale_& s, double top, Rgb ink, const RedZone* zone, double red) {
    double step = s.step; const double most = s.step > 1 ? s.top / s.step * 1.6 : 12;
    while (top / step > most) step *= 2;
    const int marks = int(std::floor(top / step * s.parts + 1e-6));
    if (zone && zone->w > 0 && red < top) {
        const double a = At(s, red, top), b = At(s, top, top);
        if (zone->stripes) for (int i = 0, n = std::max(2, int(std::lround((b - a) / (s.a1 - s.a0) * zone->stripes * 5))); i < n; i++) p.Spoke(s.x, s.y, a + (b - a) * (i + .5) / n, zone->r - zone->w, zone->r, 2.4, 2.4, zone->c);
        else p.Arc(s.x, s.y, zone->r - zone->w, zone->r, a, b, zone->c);
    }
    for (int i = 0; i <= marks; i++) {
        const double v = i * step / s.parts, a = At(s, v, top); const bool big = i % s.parts == 0, mid = i % s.middle == 0, hot = zone && v >= red - 1e-6;
        const Rgb c = hot && zone->ink ? zone->c : ink;
        if (big || !(hot && zone->bare)) p.Spoke(s.x, s.y, a, big ? s.big : mid ? s.mid : s.small, s.out, big ? s.wBig : mid ? s.wMid : s.wSmall, big ? s.wBig : mid ? s.wMid : s.wSmall, c);
        if (!big) continue;
        const int k = i / s.parts; const Letters& l = k % 2 && s.other.size > 0 ? s.other : v >= 100 && s.wide.size > 0 ? s.wide : s.letters;
        const std::string text = std::to_string(int(std::lround(v))); const double r = l.r - l.shift * std::abs(std::sin(a / kDeg));
        const double size = l.size * (top > s.top * 1.2 ? .84 : 1);
        if (s.turned) { if (k) p.Turned(Of(F, s.face), s.x, s.y, a, r, size * Cap(s.face), text, c); }
        else Write(p, F, s.face, s.x + std::sin(a / kDeg) * r, s.y - std::cos(a / kDeg) * r, size, text, c, s.lean, s.stretch, s.bold);
    }
}

// ---- the band of the roadster of 1999: uneven, as the real one ----
constexpr double kBandX = 500, kBandY = 799.2, kBandR = 715, kBandEnd = 35.6, kBandAt[] = {84, 84}; constexpr int kBandParts = 108;
constexpr Cell kBand{64, 170, 832, 174};
double BandTurn(double v, double top) { // thousands
    constexpr double kAt[] = {-34.1, -30.6, -24.2, -18.9, -13, -6.9, 0, 8.4, 18.3, 31.2};
    v = std::clamp(v * 9 / top, 0., 9.35); const int i = std::min(8, int(v)); return kAt[i] + (kAt[i + 1] - kAt[i]) * (v - i);
}
void PaintBand(Painter& p, double red, bool lit) {
    const double st = 2 * kBandEnd / kBandParts;
    for (int i = 0; i < kBandParts; i++) {
        const double a = -kBandEnd + st * i, g = .07 * std::cos(a * 2.4 / kDeg); const bool hot = a >= red - st / 2;
        const auto at = [&](double t, double r) { return std::array{kBandX + std::sin(t / kDeg) * r, kBandY - std::cos(t / kDeg) * r}; };
        const Rgb c = hot ? lit ? C(255, 50, 26) : C(120, 20, 14) : lit ? Rgb{1, .533 + g, .063 + g / 2} : C(44, 24, 8);
        p.Quad({at(a, kBandR - 50), at(a, kBandR), at(a + st - .07, kBandR), at(a + st - .07, kBandR - 50)}, c);
        if (hot && !lit && i % 2) p.Quad({at(a, kBandR - 66), at(a, kBandR - 56), at(a + st, kBandR - 56), at(a + st, kBandR - 66)}, C(170, 26, 18));
    }
}
constexpr double kBoxX = 378.5, kBoxY = 207.7, kBoxW = 231.9, kFootY = 319.3; // its lit windows
void FaceS2000(Painter& p, Fonts& F, double top, double red, bool metric) {
    const Rgb ink = ModelOf(kS2000).ink;
    constexpr double kFigureX[] = {157.8, 198.7, 248.3, 306.6, 363.6, 426.8, 497.5, 586.8, 687.2, 801.3}, kFigureY[] = {282.1, 262.2, 235, 211.4, 192.8, 182.9, 177.9, 182.9, 210.2, 261};
    PaintBand(p, BandTurn(red, top), false);
    for (int v = 0; v <= int(top); v++) {
        const double a = BandTurn(v, top); const bool hot = v >= red;
        if (!hot) p.Spoke(kBandX, kBandY, a, kBandR - 78, kBandR - 62, 4.2, 4.2, ink);
        const double as = v * 9 / top; const int i = std::min(8, int(as)); // where the photograph has them
        Write(p, F, kWideFace, kFigureX[i] + (kFigureX[i + 1] - kFigureX[i]) * (as - i), kFigureY[i] + (kFigureY[i + 1] - kFigureY[i]) * (as - i), top > 10 ? 17 : 21, std::to_string(v), ink, 0, 1, .6);
        if (const double h = BandTurn(v + .5, top); v + .5 < red) p.Ring(kBandX + std::sin(h / kDeg) * (kBandR - 68), kBandY - std::cos(h / kDeg) * (kBandR - 68), 0, 2.4, ink);
    }
    Write(p, F, kWideFace, 651.3, 275.9, 17, "mph", metric ? C(74, 16, 14) : C(255, 44, 24)), Write(p, F, kWideFace, 655, 303.2, 17, "km/h", metric ? C(255, 44, 24) : C(74, 16, 14));
}

// ---- the small computer put above the clusters that had none ----
constexpr int kTripW = 360, kTripH = 166; constexpr Cell TripCell(int style) { return {290, style == kS2000 ? 0 : 70, kTripW, kTripH}; }
constexpr double kTripSize = .84, kTripX = 984 - kTripW * kTripSize;
double TripY(const Model& m) { return m.top - 8 - kTripH * kTripSize; }
void PaintTrip(const Cell& at, Fonts& F, Rgb c, int unit, bool metric, std::vector<uint32_t>& atlas, int width) {
    Painter p(kTripW, kTripH);
    p.Box(0, 0, kTripW, kTripH, 16, C(10, 10, 11));
    for (int k = 5; k >= 0; k--) p.Box(9 - k, 9 - k, kTripW - 18 + 2 * k, kTripH - 18 + 2 * k, 12, Mul(C(44, 47, 50), 1.35 - .07 * (5 - k)));
    p.Box(9, 9, kTripW - 18, kTripH - 18, 12, C(44, 47, 50)), p.Box(25, 22, kTripW - 50, 106, 9, C(16, 17, 18)), p.Box(29, 27, kTripW - 58, 98, 7, C(4, 5, 7));
    p.Ring(180, 143, 0, 8, C(12, 12, 12)), p.Ring(180, 143, 0, 6.5, Mul(c, .33)), p.Ring(180, 143, 0, 4, Mul(c, .5)), p.Ring(178.6, 141.6, 0, 1.4, C(235, 235, 235));
    Painter lit(kTripW, kTripH);
    lit.Box(42, 87, 276, 1.6, 0, c), lit.Box(174, 38, 1.6, 50, 0, c);
    if (unit == 3) lit.Text(F.ital, 160, 71, 10, "gal", c); else lit.Text(F.din, 157, 71, 13, "l", c);
    if (unit == 1) lit.Text(F.din, 292, 57, 12, "l/100", c), lit.Text(F.din, 292, 75, 12, "km", c); else lit.Text(F.din, 292, 66, 13, "mpg", c);
    lit.Box(46, 97, 9, 15, 1, c), lit.Box(48, 99, 5, 4, 0, C(4, 5, 7)), lit.Box(57, 101, 1.8, 11, 0, c); // the pump
    lit.Text(F.din, 146, 106, 12, metric ? "km" : "mi", c);
    lit.Ring(192, 105, 5.2, 7, c), lit.Spoke(192, 105, 45, -11, 11, 1.6, 1.6, c); // the average
    lit.Text(F.din, 292, 106, 11, unit == 1 ? "l/100" : "mpg", c);
    lit.Bloom(5, .3), p.Put(lit, 0, 0); Store(p, atlas, width, at.x, at.y);
}

// ---- the body, the scales, and the moving parts ----
#include "gt2view/base64.inc"
struct Body { std::vector<uint8_t> colours, cover; };
const Body& BodyOf(int style) {
    static constexpr struct { const char *colours, *cover; } kFaces[] = {
#include "gt2view/gauge_faces.inc"
    };
    static_assert(std::size(kFaces) == std::size(kModels));
    static std::map<int, Body> known;
    auto [it, fresh] = known.try_emplace(style);
    if (fresh) { // RGBA8 both
        it->second.colours = gt2::DecodePng(Base64(kFaces[style - kPorsche].colours)).rgba;
        it->second.cover = gt2::DecodePng(Base64(kFaces[style - kPorsche].cover)).rgba;
    }
    return it->second;
}
double Cover(double a, int surround) { return surround == 0 ? std::max(0., 2 * a - 1) : surround == 1 ? a : std::min(1., 2 * a); } // the surround is painted at half

void FaceModel(Painter& p, Fonts& F, const GaugeFace& f) {
    const Model& m = ModelOf(f.period); const Body& body = BodyOf(f.period);
    for (size_t i = 0; i < p.px.size() && i * 4 + 3 < body.colours.size() && i * 4 < body.cover.size(); i++) {
        const float a = float(Cover(body.cover[i * 4] / 255., f.surround));
        for (size_t q = 0; q < 3; q++) p.px[i][q] = body.colours[i * 4 + q] / 255.f * a;
        p.px[i][3] = a;
    }
    const double top = RevTop(m, f.thousands), red = f.redRpm / 1000.;
    if (f.period == kS2000) return FaceS2000(p, F, top, red, f.metric);
    Painter lit(p.w, p.h);
    DrawScale(lit, F, m.speed, f.speedTop, m.ink, nullptr, 0);
    if (f.period == kR33 && red < top) { // a lighter piece before the red
        const double a = At(m.revs, red - .8, top), b = At(m.revs, red, top); for (int i = 0; i < 12; i++) lit.Spoke(m.revs.x, m.revs.y, a + (b - a) * (i + .5) / 12, 121, 138, 3, 3, C(255, 244, 196));
    }
    DrawScale(lit, F, m.revs, top, m.ink, &m.red, red);
    if (f.period == kGc8 || f.period == kGc8Sti) {
        const double z = m.speed.r / 129; lit.Box(m.unit.x - 17 * z, m.unit.y - 7 * z, 34 * z, 14 * z, 6.5 * z, m.ink);
        Write(lit, F, kSansFace, m.unit.x, m.unit.y, m.unit.size, f.metric ? "km/h" : "mph", C(238, 242, 246), 0, 1.08);
        if (f.period == kGc8Sti) for (double a = At(m.revs, red, top); a <= m.revs.a1; a += 1.9) lit.Spoke(m.revs.x, m.revs.y, a, 79, 86, 1.6, 1.6, m.red.c);
    } else Write(lit, F, m.unit.face, m.unit.x, m.unit.y, m.unit.size, f.metric ? "km/h" : "mph", m.ink, m.speed.lean);
    if (f.period == kMini) { // the neighbours' unit inside, and the mark of the red line
        const double other = f.metric ? 1 / kMilesPerKm : kMilesPerKm; const int step = f.metric ? 20 : 40;
        for (int v = step / 2; v * other <= f.speedTop; v += step / 4) {
            const double a = At(m.speed, v * other, f.speedTop), s = std::sin(a / kDeg), c = std::cos(a / kDeg);
            lit.Ring(m.speed.x + s * 86, m.speed.y - c * 86, 0, v % step ? 1.1 : 1.7, m.ink);
            if (v % step == 0) lit.Turned(F.din, m.speed.x, m.speed.y, a, 74, 15 * kDinCap, std::to_string(v), m.ink);
        }
        Write(lit, F, kDinFace, 501, 284, 12, f.metric ? "MPH" : "km/h", m.ink);
        lit.Spoke(m.revs.x, m.revs.y, At(m.revs, red, top), 16, 88, 4, 2, C(255, 120, 30));
    }
    if (f.period == kPorsche) {
        Write(lit, F, kDinFace, 462, 378, 14, f.metric ? "km/h" : "mph", m.gear.c);
        if (f.economyUnit) Write(lit, F, kDinFace, 776, 361, 11, f.economyUnit == 1 ? "l/100" : "mpg", m.gear.c);
    }
    if (m.glow) lit.Bloom(5, .3);
    p.Put(lit, 0, 0);
}

constexpr Cell HandCell(int i) { return {64 + i * 30, 0, 28, 230}; } // speed, revs, five small ones
constexpr double kHandPivot = 170;
constexpr Cell HubCell(int i) { return {290 + i * 68, 0, 66, 66}; }

void PaintHands(int style, const GaugeFace& f, Fonts& F, std::vector<uint32_t>& atlas, int width) {
    const Model& m = ModelOf(style);
    if (m.trip.r > 0 && f.economyUnit) PaintTrip(TripCell(style), F, m.trip, f.economyUnit, f.metric, atlas, width);
    if (style == kS2000) {
        Painter lit(kW, kH), p(kBand.w, kBand.h); PaintBand(lit, BandTurn(f.redRpm / 1000., RevTop(m, f.thousands)), true); lit.Bloom(5, .3);
        p.Put(lit, -int(kBandAt[0]), -int(kBandAt[1])); Store(p, atlas, width, kBand.x, kBand.y); return;
    }
    const auto hand = [&](int i, const Hand& h) {
        const Cell c = HandCell(i); Painter p(c.w, c.h); const double x = c.w / 2.;
        const auto spoke = [&](double from, double to, double w0, double w1, Rgb colour, double alpha = 1, double dx = 0) { p.Spoke(x + dx, kHandPivot, 0, from, to, w0, w1, colour, alpha); };
        spoke(std::max(0., -h.back), h.r - 2, h.w, h.w * .5, {0, 0, 0}, .4, 3);
        if (style == kS13) spoke(-h.back, h.r, h.w + 2.6, h.w * .45 + 2, C(92, 96, 102));
        spoke(-h.back, h.r - (style == kS13 ? 1.5 : 0), h.w, h.w * .42, h.c), spoke(std::max(0., -h.back), h.r - 4, h.w * .26, h.w * .2, h.light);
        if (style == kS13 && h.back > 0) spoke(-h.back, 0, h.w, h.w, C(30, 31, 34));
        Store(p, atlas, width, c.x, c.y);
    };
    const auto hub = [&](int i, const Hand& h) {
        const Cell c = HubCell(i); Painter p(c.w, c.h); const double x = c.w / 2.;
        if (h.hub > 0) p.Ring(x + 2, x + 3, 0, h.hub, Rgb{0, 0, 0}, .35);
        const Rgb hc = style == kPorsche ? C(46, 46, 48) : style == kMx5 ? C(62, 56, 56) : style == kMx5Na ? C(34, 32, 31) : style == kFc ? C(46, 42, 38) : kDarkHub;
        if (h.hub > 0) p.Ring(x, x, 0, h.hub, [&](double X, double Y) {
            if (h.chrome) { const double v = (168 + 70 * std::cos((std::atan2(X - x, x - Y) * 2) - 1)) / 255; return Rgb{v, v, v}; }
            const Rgb v = Mul(hc, 1.9 - .9 * std::hypot(X - x, Y - x) / h.hub); return Rgb{std::min(v.r, 1.), std::min(v.g, 1.), std::min(v.b, 1.)}; });
        Store(p, atlas, width, c.x, c.y);
    };
    hand(0, m.hand), hand(1, m.revHand), hub(0, m.hand), hub(1, m.revHand);
    for (size_t i = 0; i < m.smalls.size(); i++) if (m.smalls[i].r > 0) {
        const Small& s = m.smalls[i]; const Hand h{s.r, s.back, s.w, s.hub, m.hand.c, m.hand.light}; hand(2 + int(i), h); if (i == 0) hub(2, h);
    }
}

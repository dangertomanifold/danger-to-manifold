#pragma once
// Honda's DOHC VTEC: two cam profiles and the engine speed at which the ECU changes over. The torque curve of the tables is what the
// better profile gives at each speed. Running on past the ideal point the small cam cannot fill the engine; too early the big one blows its charge back.
#include <algorithm>
#include <cstdint>

namespace gt2::sim {

constexpr uint8_t kVtecMark = 0x5C;    // CarParams::reserved15E[13] when [11] holds the changeover (100 rpm) and [12] the ideal one (50 rpm)
constexpr uint8_t kPhaseMark = 0x5D;   // the same for an intake cam that only turns between two positions: a quarter of the effect
constexpr int32_t kVtecReturn = 200;   // rpm below the changeover at which the small cam comes back

// The share of the curve's torque that is left, 4096 = all of it.
constexpr int32_t CamShare(int32_t rpm, int32_t ideal, bool bigCam, bool soft = false) {
    const int64_t off = bigCam ? ideal - rpm : rpm - ideal;
    if (off <= 0) return 4096;
    const int64_t lost = bigCam ? off * 205 / 1000 + off * off * 123 / 1000000 : off * 287 / 1000 + off * off * 205 / 1000000;
    return 4096 - int32_t(std::min<int64_t>(lost, bigCam ? 1229 : 1843)) / (soft ? 4 : 1);
}
constexpr bool BigCam(bool now, int32_t rpm, int32_t changeover) { return rpm >= changeover - (now ? kVtecReturn : 0); }

} // namespace gt2::sim

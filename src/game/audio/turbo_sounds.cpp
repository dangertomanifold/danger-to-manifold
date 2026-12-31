#include "game/audio/turbo_sounds.h"

#include <algorithm>
#include <cmath>
#include <iterator>

#include "game/audio/engine_kits.h"
#include "gt2formats/backyard_mods.h"
#include "game/audio/sound_files.h"
#include "game/audio/turbo_recordings.h"

namespace gt2::audio {

static_assert(std::size(turbo_recordings::kTurbos) == kTurboSounds);

TurboFit TurboFitOf(const dyno::Parts& parts, const dyno::Map& map) {
    TurboFit fit;
    fit.fake = !parts.Turbo() && parts.backyard & backyard::Bit(backyard::kFake);
    if (!parts.Turbo()) return fit;
    const int stage = parts.turboStage;
    if (parts.diesel) fit.sound = stage <= 1 ? kSurgeSmall : stage == 2 ? kSurgeMedium : kSurgeBig;
    else if (stage) fit.sound = kValveSport + std::clamp(stage, 1, 4) - 1;
    else fit.sound = parts.antilagStage == 0 ? kValveRacingCar : kValveStock; // a racing car's own turbo
    // The small ones: a turbo of the factory's or the first kit, on a small engine (by its torque as sold: about 1.8 litres).
    const double stockNm = parts.clutchNm / dyno::kClutchHolds[size_t(std::clamp(parts.clutchStage, 0, 3))];
    if (!parts.diesel) {
        if (stage >= 3 || fit.sound == kValveRacingCar) fit.spool = TurboFit::kBig;
        else if (stage <= 1 && stockNm > 0 && stockNm <= (parts.factoryTurbo ? 280 : 175)) fit.spool = TurboFit::kSmall;
    }
    fit.bar = *std::max_element(map.boost10.begin(), map.boost10.end()) / 10.0;
    if (fit.bar <= 0) fit.bar = parts.boostCap10 > 0 ? parts.boostCap10 / 10.0 : parts.diesel ? 1.2 : .7; // usual ones
    return fit;
}

TurboShot TurboShotOf(const TurboFit& fit, double share) {
    share = std::clamp(share, 0.0, 1.0);
    const double bar = fit.bar * share;
    if (fit.sound < 0 || bar < std::min(.15, fit.bar / 2)) return {}; // a small kit without a map has 0.1 bar in all
    // The more pressure, the louder and the lower.
    const double least = fit.sound <= kSurgeBig ? .7 : .45; // a diesel is loud and seldom at full boost
    const double loud = (least + (1 - least) * std::min(1.0, bar / 1.5)) * (fit.sound == kValveStock ? .6 : 1);
    return {std::clamp(int(std::lround(1.5 * (1 - bar))), -1, 1), int32_t(0x4000 * loud)};
}

TurboRelease TurboReleaseOf(const TurboFit& fit) {
    // Over the engine for a moment: at 1 it was 4 dB under it and was not heard at all.
    const float loud = float(2.1 * (.6 + .4 * std::clamp(fit.bar / 1.5, 0.0, 1.0)));
    switch (fit.sound) {
        case kValveStock: return {"bov-supra", loud * .8f, 1.08};
        case kValveSport: return {"bov-supra", loud, 1.04};
        case kValveRace: return {"bov-supra", loud, .97};
        case kValveFlutter: case kValveRacingCar: return {"bov-r34", loud, 1};
        case kValveBig: return {"bov-r34", loud, .92};
        default: return {};
    }
}

TurboSpool TurboSpoolOf(TurboFit::Spool spool) {
    if (spool == TurboFit::kBig)
        if (const auto air = SoundFile("turbo-air.adpcm"); !air.empty()) return {air, 53};
    if (spool != TurboFit::kSmall) return {};
    const EngineKitData kit = EngineKitDataOf(EngineKit::kTjet);
    return {kit.whine, kit.whinePercent};
}

int TurboSteps(int sound) { return int(TurboData(sound).size() / 16 * 28 * 30 / 31183) + 1; }

std::span<const uint8_t> TurboData(int sound) {
    sound = std::clamp(sound, 0, kTurboSounds - 1);
    if (const auto file = SoundFile("turbo-" + std::to_string(sound) + ".adpcm"); file.size() >= 32 && file.size() % 16 == 0) return file;
    const auto& t = turbo_recordings::kTurbos[sound];
    return {t.data, t.size};
}

} // namespace gt2::audio

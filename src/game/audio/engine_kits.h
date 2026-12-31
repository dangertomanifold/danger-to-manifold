#pragma once
// Engines with a sound of their own, when there is a recording: a car plays them instead of its GT2 or
// GT4 banks, whatever the "Engine sound" setting. Only sound. The choice follows the engine and its turbo, so a bought turbo changes it.
#include <cstdint>
#include <optional>
#include <span>

namespace gt2::audio {

enum class EngineKit : int { kNone = -1, kJz, kRb, kBmw, kAe86, kBoxer, kB16, kDiesel, kM54, kTdi, kRotary, kXud, kEvo2, kB58, kAe86Street, kTjet, kGta, kTwin, kM54Turbo }; // Toyota 1JZ / 2JZ turbo, Nissan RB turbo, BMW six without a turbo, the AE86's 4A-GE, Subaru's flat four, Honda's B16, diesel six, BMW's M54, diesel four, Mazda's 13B turbo, Citroen's diesel four without a turbo, Mercedes 2.5-16, BMW's B58 turbo, a street AE86, Fiat's 1.4 T-Jet, a Weber-fed Alfa four, the Fiat 126p's two cylinders, BMW's M54 with a turbo added
constexpr int kEngineKits = 18;
// The name of its file, without .ack (recorded_engine.h).
const char* EngineKitName(EngineKit kit);

enum class EngineFamily { kOther, kJz, kRb, kBmwSix, kAe86, kSubaru, kB16, kDieselSix, kM54, kDieselFour, kRotary, kOldDieselFour, kEvo2, kB58, kAe86Street, kTjet, kPolonez, kFiat126 };
EngineFamily EngineFamilyOf(uint32_t carId);
// A BMW six with a turbo has the B58's; an M54 keeps its own, with a turbo's whine.
EngineKit EngineKitOf(uint32_t carId, bool turbo);

struct EngineKitData {
    std::span<const uint8_t> engine, exhaust; // ENGN files, 48 kHz (sound_bank.h ParseEngineBank)
    std::span<const uint8_t> whine;           // the turbo's, a looped ADPCM sample at 31183 Hz; empty = the game's own
    unsigned whinePercent = 100;              // its loudness: the recordings have less power at full scale than the game's
};
EngineKitData EngineKitDataOf(EngineKit kit);

} // namespace gt2::audio

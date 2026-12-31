#pragma once
// The turbo as the throttle closes, instead of the game's one blow-off sample: compressor surge (stu-tu-tu)
// in a diesel, a valve or, with a big turbo, surge in a petrol car. Only sound; when it comes is the simulation's (CarBody::blowOffState).
#include <algorithm>
#include <cstdint>
#include <span>

#include "gt2formats/dyno_tune.h"
#include "gt2formats/sound_bank.h"

namespace gt2::audio {

enum TurboSound : int { kSurgeSmall, kSurgeMedium, kSurgeBig, kValveStock, kValveSport, kValveRace, kValveFlutter, kValveBig, kValveRacingCar, kTurboSounds };

struct TurboFit { // what a car has
    int sound = -1; // -1: the game's own
    double bar = 0; // its boost at full pressure
    enum Spool { kAsItWas, kSmall, kBig } spool = kAsItWas; // what is heard as it builds up: a small one whistles, a big one rushes
    bool fake = false; // no turbo, a little speaker that sounds like one's valve (backyard_mods.h)
};
TurboFit TurboFitOf(const dyno::Parts& parts, const dyno::Map& map);

struct TurboShot { int tone = 0; int32_t volume = 0; }; // semitones; 0x4000 = 1.0, 0 = too little pressure to hear
// `share` = the part of the boost there is when the throttle closes, 0..1.
TurboShot TurboShotOf(const TurboFit& fit, double share);

constexpr int kFakeSound = kValveSport; // through a speaker the size of a coin: higher and thinner
constexpr TurboShot kFakeShot{7, 0x4000};

// A petrol turbo's own file among the recorded engines, without .ack: the pressure let out in several goes (recorded_engine.h).
struct TurboRelease { const char* file = nullptr; float gain = 1; double pitch = 1; }; // nullptr: TurboData plays
TurboRelease TurboReleaseOf(const TurboFit& fit);

// The recording of a small or a big turbo building up, a looped ADPCM sample at 31183 Hz, and its loudness (as EngineKitData's).
struct TurboSpool { std::span<const uint8_t> data; unsigned percent = 100; };
TurboSpool TurboSpoolOf(TurboFit::Spool spool);

int TurboSteps(int sound); // how long it lasts, in 30 Hz steps

// When a car's turbo may be heard: a gear change or a trembling pedal lets go several times in a second, and the sounds piled up.
class TurboTurn {
public:
    void Step() { if (since_ < kLong) since_++; }
    bool Free() const { return since_ >= std::min(length_, 30); } // the quiet end of a long one may be cut into
    bool Heard() const { return since_ < length_; }
    void Start(int steps) { since_ = 0, length_ = steps; }
private:
    static constexpr int kLong = 1000;
    int since_ = kLong, length_ = 0;
};

std::span<const uint8_t> TurboData(int sound); // ADPCM blocks, a one-shot; its bank entry is PopSample's

} // namespace gt2::audio

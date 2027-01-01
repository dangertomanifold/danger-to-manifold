#pragma once
// Pops and bangs of the exhaust: when they come, from the car's ecuFlags (car_body.h), and their sound,
// shots (exhaust_pop_recordings.h, a diesel's in turbo_recordings.h) packed as the SPU's ADPCM. They only add sound; the simulation does not read any of this.
#include <cstdint>
#include <vector>

#include "gt2formats/dyno_tune.h"
#include "gt2formats/sound_bank.h"

namespace gt2::audio {

constexpr int kExhaustShots = 5, kAntilagShots = 7; // recordings: of the exhaust, brightest first, and of an antilag
constexpr int kPopShots = kExhaustShots + kAntilagShots;
constexpr int kDieselShots = kExhaustShots; // a diesel's own, softest first: thumps of air, no antilag

// Carburettors pop by themselves: with the throttle shut the engine still draws fuel through the idle jets, too much of it or too
// little to burn in the cylinders, and it goes off in the exhaust. Nobody switches it on; it comes with the carburettors.
struct CarburettorFit { // what a car has
    double base = 0; // 0: no carburettors. Small ones with a silencer 2..15, big ones with an open exhaust 60 and more
    int limit = 6500; // the engine's red line
};
struct CarburettorPops { // and how it is set
    int strength = 0;  // 0 never .. 100
    bool lean = false; // it coughs through the carburettors when the throttle is thrown open
    bool big = false;  // one barrel for each cylinder and sharp cams: a cough now and then even when well set up
    int limit = 6500;
};
// `kit` = the stage of the NA Tune kit, `exhaustStage` 0 the factory's silencer .. 3 straight through.
CarburettorFit CarburettorFitOf(const dyno::Parts& parts, bool injected, bool racing, int kit, int exhaustStage, int redLine);
CarburettorPops CarburettorPopsOf(const CarburettorFit& fit, const dyno::Parts& parts, const dyno::Map& map);

struct PopInputs {
    uint8_t flags = 0;
    int rpm = 0, throttle = 0; // 0x1000 = full
    bool cutting = false, shifting = false;
    bool diesel = false; // lower revs all around
    bool surging = false; // the turbo is still heard letting go: the shots wait for it, only the rev limiter's do not
    CarburettorPops carburettors;
    bool flat = false; // the ECU cuts the ignition for the shift, the throttle stays open
    int overrun = -1; // the retard off the throttle, degrees, or a diesel's post-injection (dyno::Overrun); -1 = what the flags stand for
};
struct Pop {
    int sample = -1; // -1 none, else the shot, 0..kPopShots - 1
    int kind = 0;    // 0 crackle, 1 pop, 2 bang: its size
    int tone = 0;    // semitones
    int32_t volume = 0; // 0x4000 = 1.0
    bool fuel = false;  // carburettors: one of the car's own FuelShots, not of the recordings
    bool fire = true;   // may light up the exhaust: of those only the bang
};

class ExhaustPops { // one car
public:
    Pop Step(const PopInputs& in); // once per 30 Hz step
private:
    Pop Carburettors(const PopInputs& in);
    int Random(int n) { return int((seed_ = seed_ * 1103515245u + 12345u) >> 16) % n; }
    uint32_t seed_ = 330;
    int throttle_ = 0, frames_ = 0, wait_ = 0, last_ = -1;
    int cough_ = 0; // coughs still to come
    int coast_ = -1, shut_ = 0; // steps since the throttle was let go (-1: it was not), and since it was last shut
    bool cutting_ = false, shifting_ = false;
    int limited_ = 0; // steps since the limiter last cut, counted down
};

std::vector<int16_t> PopWave(int sample, bool diesel = false);  // 31183 Hz
std::vector<uint8_t> PopData(int sample, bool diesel = false);  // ADPCM blocks, a one-shot
std::vector<uint8_t> FuelShotData(const std::vector<float>& shot);
InstSample PopSample(uint32_t address);    // its bank entry once uploaded at `address`
std::vector<uint8_t> EncodeAdpcm(const std::vector<int16_t>& wave);

} // namespace gt2::audio

#pragma once
// A recorded engine played the way the sound designer of a racing game set it up, instead of through the
// original's two banks: several tracks at once (on and off the throttle, exhaust and intake), each a row of recordings that
// follow the engine speed and cross over in a narrow band, with their own curves over the speed and the throttle and their own
// equaliser. The files (*.ack) are the player's own and lie outside the program.
#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <span>
#include <vector>

#include "game/audio/exhaust_valve.h"
#include "game/audio/mixer.h"

namespace gt2::audio {

struct RecordedEngine {
    static constexpr size_t kSpeeds = 241, kThrottles = 33; // every 50 rpm, every 1/32
    struct Sample {
        double rate = 0;
        std::vector<float> pcm; // a loop, then three samples of its start for the interpolation
    };
    struct Region { // one recording along the engine speed
        size_t sample = 0;
        float root = 0; // rpm of the recording; 0 = it does not follow the engine speed
        std::array<float, kSpeeds> gain{};
    };
    struct Filter {
        enum Kind : uint32_t { kLowPass, kHighPass, kThreeBands, kPeak } kind = kLowPass;
        float hz[2] = {}; // the second: where the high band starts, or a peak's width in octaves
        std::array<std::array<float, kThrottles>, 3> gain{}; // three bands: over the throttle; a peak: dB
    };
    struct Track {
        bool cockpit = false;
        std::array<float, kThrottles> gain{};
        std::vector<Filter> filters;
        std::vector<Region> regions;
    };
    std::vector<Sample> samples;
    std::vector<Track> tracks;
};

// A blow-off as a layered one plays it: not one recording but several, each let go as the falling pressure passes
// its own mark, so that a full release is a run of them and a short lift only the first ones.
struct RecordedRelease {
    struct Shot {
        size_t sample = 0;
        float below = 0, gain = 0; // the part of the boost, 0..1
    };
    std::vector<RecordedEngine::Sample> samples;
    std::vector<Shot> shots;
};

// Both throw std::runtime_error on a malformed file.
RecordedEngine ParseRecordedEngine(std::span<const uint8_t> file);
RecordedRelease ParseRecordedRelease(std::span<const uint8_t> file);

// What the simulation says about one car, once per step.
struct RecordedEngineState {
    double rpm = 0, throttle = 0; // 0..1
    double pitch = 1;             // the doppler
    float left = 0, right = 0;    // 1 = the car's full volume
    bool cockpit = false;
    float boost = 0;     // the turbo's pressure, 0..1 of its most
    float engine = 1, blowOff = 1; // the volumes the player has set
    float valve = 1; // of the exhaust: 0 closed .. 1 open
    float cams = 0;  // a VTEC engine: -1 on the small cams, 1 on the big ones; 0 = any other, played as recorded
};

// The cars' engines as one source of the mixer.
class RecordedEngines final : public StreamSource {
public:
    void Clear();
    // The engine must be complete; a car without one stays silent here.
    void Add(size_t car, std::shared_ptr<const RecordedEngine> engine);
    // `gain` and `pitch` on top of the file's. For a car with or without a recorded engine.
    void AddRelease(size_t car, std::shared_ptr<const RecordedRelease> release, float gain, double pitch);
    bool HasRelease(size_t car) const { return car < voices_.size() && voices_[car].release; }
    bool Has(size_t car) const { return car < voices_.size() && voices_[car].engine; }
    void Set(size_t car, const RecordedEngineState& state); // game thread
    void MixStream(float* output, size_t frames) override;  // device thread

private:
    struct Biquad {
        float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    };
    struct Memory {
        float z1 = 0, z2 = 0;
    };
    struct TrackVoice {
        std::vector<double> phase;                    // per region
        std::vector<std::array<Biquad, 2>> filters;   // the bands use both
        std::vector<std::array<Memory, 2>> memory;
        bool silent = true;
    };
    struct ShotVoice {
        size_t shot = 0;
        double phase = 0;
        bool active = false;
    };
    struct Voice {
        std::shared_ptr<const RecordedEngine> engine;
        std::shared_ptr<const RecordedRelease> release;
        float releaseGain = 1, pressure = 0; // `pressure` follows the boost
        double releasePitch = 1;
        std::array<ShotVoice, 16> shots{};
        std::vector<TrackVoice> tracks;
        RecordedEngineState target, now; // `now` glides to `target`: a step of the simulation is not heard
        float cockpit = 0;               // the glide between the two views
        ExhaustValve muffler;
        float camLow = 0; // the low half of a VTEC engine's sound
        float limiter = 1;
        bool started = false;
    };
    static Biquad Design(bool high, double hz);
    static Biquad Peak(double hz, double octaves, double decibels);
    static void MixRelease(Voice& v, float* sum, size_t frames);
    void MixBlock(Voice& v, float* output, size_t frames);

    std::vector<Voice> voices_;
    std::mutex mutex_;
};

// Where the files are: GT2_ENGINE_SOUNDS, else `silniki` in the current folder.
std::filesystem::path RecordedEngineFolder();
bool AnyRecordedEngine(); // one *.ack at least: an engine missing there is computed instead of the disc's own

} // namespace gt2::audio

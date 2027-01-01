#pragma once
// The computed engines (computed_engine.h) of a race's cars as one source of the mixer.
#include <memory>
#include <mutex>
#include <utility>
#include <vector>

#include "game/audio/computed_engine.h"
#include "game/audio/mixer.h"

namespace gt2::audio {

struct ComputedEngineState { // once per step of the simulation
    double rpm = 0, throttle = 0; // 0..1
    bool fuel = true;             // false: the rev limiter cuts
    double pitch = 1;             // the doppler
    float left = 0, right = 0;    // 1 = the car's full volume
    bool cockpit = false;
    bool lifted = false;          // the throttle closes: the valve opens now, not when it is shut
    float engine = 1, spool = 1, blowOff = 1; // the volumes the player has set
    float valve = 1; // of the exhaust: 0 closed .. 1 open
    float bigCam = 0; // a VTEC engine's
    bool hardCut = false; // the tuner's limiter
    bool limited = false; // it is the limiter that cuts, not a misfire
};

class ComputedEngines final : public StreamSource {
public:
    void Clear();
    void Add(size_t car, const computed::Description& description);
    bool Has(size_t car) const { return car < voices_.size() && voices_[car].engine; }
    bool Empty() const { return voices_.empty(); }
    void Set(size_t car, const ComputedEngineState& state); // game thread
    void Shoot(size_t car, int kind, float volume); // game thread
    void MixStream(float* output, size_t frames) override;  // device thread

private:
    struct Voice {
        std::unique_ptr<computed::Engine> engine;
        ComputedEngineState target, now;
        std::vector<std::pair<int, float>> shots; // asked for, not fired yet
        float cockpit = 0, limiter = 1;
        bool started = false;
    };
    void MixBlock(Voice& v, const ComputedEngineState& target, float* output, size_t frames);
    std::vector<Voice> voices_;
    std::mutex mutex_, states_; // the engines; their targets, so that the game never waits for a block being computed
};

} // namespace gt2::audio

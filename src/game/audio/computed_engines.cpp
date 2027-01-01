#include "game/audio/computed_engines.h"

#include <algorithm>
#include <array>
#include <cmath>
#if defined(__SSE2__) || defined(_M_X64)
#include <xmmintrin.h>
#endif

namespace gt2::audio {
namespace {

constexpr size_t kBlock = 64;
constexpr double kGlide = 0.025;    // seconds, as the recorded engines
constexpr float kLoudest = 1.2f;
constexpr float kInaudible = 0.0002f;

// The echoes in the pipes fade into numbers too small for the processor to be quick with.
struct QuickNumbers {
#if defined(__SSE2__) || defined(_M_X64)
    unsigned kept = _mm_getcsr();
    QuickNumbers() { _mm_setcsr(kept | 0x8040); }
    ~QuickNumbers() { _mm_setcsr(kept); }
#endif
};

} // namespace

void ComputedEngines::Clear() {
    const std::scoped_lock lock(mutex_, states_);
    voices_.clear();
}

void ComputedEngines::Add(size_t car, const computed::Description& description) {
    Voice v;
    {
        const QuickNumbers quick;
        v.engine = std::make_unique<computed::Engine>(description);
        v.engine->Level();
    }
    const std::scoped_lock lock(mutex_, states_);
    if (voices_.size() <= car) voices_.resize(car + 1);
    voices_[car] = std::move(v);
}

void ComputedEngines::Set(size_t car, const ComputedEngineState& state) {
    const std::lock_guard lock(states_);
    if (car < voices_.size()) voices_[car].target = state;
}

void ComputedEngines::Shoot(size_t car, int kind, float volume) {
    const std::lock_guard lock(states_);
    if (car < voices_.size() && voices_[car].shots.size() < 8) voices_[car].shots.emplace_back(kind, volume);
}

void ComputedEngines::MixStream(float* output, size_t frames) {
    const std::lock_guard lock(mutex_);
    const QuickNumbers quick;
    for (Voice& v : voices_) {
        if (!v.engine) continue;
        ComputedEngineState target;
        {
            const std::lock_guard states(states_);
            target = v.target;
            for (const auto& [kind, volume] : v.shots) v.engine->Shoot(kind, volume);
            v.shots.clear();
        }
        for (size_t at = 0; at < frames; at += kBlock) MixBlock(v, target, output + at * 2, std::min(kBlock, frames - at));
    }
}

void ComputedEngines::MixBlock(Voice& v, const ComputedEngineState& target, float* output, size_t frames) {
    const double k = v.started ? 1 - std::exp(-double(frames) / kSampleRate / kGlide) : 1;
    const ComputedEngineState from = v.now;
    const auto glide = [&](auto& a, auto b) { a += std::remove_reference_t<decltype(a)>((b - a) * k); };
    glide(v.now.rpm, target.rpm), glide(v.now.throttle, target.throttle), glide(v.now.pitch, target.pitch);
    glide(v.now.left, target.left), glide(v.now.right, target.right), glide(v.cockpit, target.cockpit ? 1.0f : 0.0f);
    glide(v.now.engine, target.engine), glide(v.now.spool, target.spool), glide(v.now.blowOff, target.blowOff);
    v.now.bigCam = v.started ? v.now.bigCam + (target.bigCam - v.now.bigCam) * float(1 - std::exp(-double(frames) / kSampleRate / .012)) : target.bigCam; // the pins lock at once
    v.now.valve = ExhaustValve::Glide(v.now.valve, target.valve, k);
    const float leftFrom = v.started ? from.left : v.now.left, rightFrom = v.started ? from.right : v.now.right;
    if (std::max({leftFrom, rightFrom, v.now.left, v.now.right}) < kInaudible) return; // too far away: not computed at all
    v.started = true;
    std::array<float, kBlock> sound;
    v.engine->pitch = v.now.pitch, v.engine->cockpit = v.cockpit, v.engine->lifted = target.lifted, v.engine->limited = target.limited, v.engine->hardCut = target.hardCut;
    v.engine->engineLevel = v.now.engine, v.engine->spoolLevel = v.now.spool, v.engine->blowOffLevel = v.now.blowOff, v.engine->valve = v.now.valve;
    v.engine->bigCam = v.now.bigCam;
    v.engine->Render(v.now.rpm, v.now.throttle, target.fuel, sound.data(), frames);
    const float release = float(std::exp(-1.0 / (kSampleRate * 0.15)));
    for (size_t f = 0; f < frames; f++) {
        const float level = std::abs(sound[f]);
        v.limiter = 1 - (1 - v.limiter) * release;
        if (level * v.limiter > kLoudest) v.limiter = kLoudest / level;
        const float u = float(f + 1) / float(frames), s = sound[f] * v.limiter;
        output[f * 2] += s * (leftFrom + (v.now.left - leftFrom) * u);
        output[f * 2 + 1] += s * (rightFrom + (v.now.right - rightFrom) * u);
    }
}

} // namespace gt2::audio

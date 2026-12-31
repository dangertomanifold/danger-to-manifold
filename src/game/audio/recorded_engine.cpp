#include "game/audio/recorded_engine.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <stdexcept>

namespace gt2::audio {
namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr size_t kBlock = 32;          // the glide's step
constexpr double kGlide = 0.025;       // seconds: most of a 30 Hz step
constexpr float kLoudest = 0.8f;       // one engine alone never drives the mix into clipping
constexpr float kInaudible = 0.0001f;
constexpr double kSpeedStep = 50;
constexpr double kPressureRises = 0.1, kPressureFalls = 0.17; // seconds; the fall is the recorded Skyline's own turbo.ini (LAG_DN)

class Reader {
public:
    explicit Reader(std::span<const uint8_t> file) : file_(file) {}
    template <typename T>
    T Get() {
        T v;
        std::memcpy(&v, Take(sizeof v).data(), sizeof v);
        return v;
    }
    float Finite() {
        const float v = Get<float>();
        if (!std::isfinite(v)) throw std::runtime_error("recorded engine: not a number");
        return v;
    }
    template <size_t N>
    void Table(std::array<float, N>& t) {
        for (float& v : t) v = Finite();
    }
    std::span<const uint8_t> Take(size_t n) {
        if (n > file_.size() - at_) throw std::runtime_error("recorded engine: truncated");
        at_ += n;
        return file_.subspan(at_ - n, n);
    }

private:
    std::span<const uint8_t> file_;
    size_t at_ = 0;
};

std::vector<float> Decode(std::span<const uint8_t> adpcm, size_t frames, float peak) { // the console's blocks of 28
    static constexpr int kPositive[5] = {0, 60, 115, 98, 122}, kNegative[5] = {0, 0, -52, -55, -60};
    std::vector<float> out;
    out.reserve(frames + 3);
    int old = 0, older = 0;
    for (size_t block = 0; out.size() < frames; block++) {
        if ((block + 1) * 16 > adpcm.size()) throw std::runtime_error("recorded engine: a short recording");
        const uint8_t* b = adpcm.data() + block * 16;
        const int shift = b[0] & 15, filter = std::min(b[0] >> 4, 4);
        for (int i = 0; i < 28 && out.size() < frames; i++) {
            const int nibble = (b[2 + i / 2] >> (i % 2 * 4)) & 15;
            const int v = std::clamp((int(int16_t(uint16_t(nibble << 12))) >> shift) + ((old * kPositive[filter] + older * kNegative[filter] + 32) >> 6), -32768, 32767);
            older = old, old = v;
            out.push_back(float(v) / 32768.0f * peak);
        }
    }
    for (size_t i = 0; i < 3; i++) out.push_back(out[i]);
    return out;
}

template <size_t N>
float At(const std::array<float, N>& t, double x) {
    x = std::clamp(x, 0.0, double(N - 1));
    const size_t i = std::min(size_t(x), N - 2);
    return t[i] + (t[i + 1] - t[i]) * float(x - double(i));
}

RecordedEngine::Sample ReadSample(Reader& r, std::span<const uint8_t> blob) {
    RecordedEngine::Sample s;
    s.rate = r.Finite();
    const float peak = r.Finite();
    const uint32_t offset = r.Get<uint32_t>(), frames = r.Get<uint32_t>();
    if (s.rate < 4000 || s.rate > 192000 || offset > blob.size() || frames < 64 || frames > 10'000'000) throw std::runtime_error("recorded engine: a bad recording");
    s.pcm = Decode(blob.subspan(offset), frames, peak);
    return s;
}

} // namespace

RecordedRelease ParseRecordedRelease(std::span<const uint8_t> file) {
    Reader r(file);
    if (std::memcmp(r.Take(4).data(), "ACB1", 4) != 0) throw std::runtime_error("recorded blow-off: not an ACB1 file");
    const uint32_t shots = r.Get<uint32_t>(), data = r.Get<uint32_t>(), size = r.Get<uint32_t>();
    if (shots == 0 || shots > 32 || data > file.size() || size > file.size() - data) throw std::runtime_error("recorded blow-off: bad sizes");
    RecordedRelease e;
    for (uint32_t i = 0; i < shots; i++) {
        RecordedRelease::Shot shot;
        shot.sample = i, shot.below = r.Finite(), shot.gain = r.Finite();
        e.samples.push_back(ReadSample(r, file.subspan(data, size)));
        e.shots.push_back(shot);
    }
    return e;
}

RecordedEngine ParseRecordedEngine(std::span<const uint8_t> file) {
    Reader r(file);
    if (std::memcmp(r.Take(4).data(), "ACK1", 4) != 0) throw std::runtime_error("recorded engine: not an ACK1 file");
    const uint32_t samples = r.Get<uint32_t>(), tracks = r.Get<uint32_t>(), data = r.Get<uint32_t>(), size = r.Get<uint32_t>();
    if (samples > 256 || tracks > 64 || data > file.size() || size > file.size() - data) throw std::runtime_error("recorded engine: bad sizes");
    const auto blob = file.subspan(data, size);
    RecordedEngine e;
    for (uint32_t i = 0; i < samples; i++) e.samples.push_back(ReadSample(r, blob));
    for (uint32_t i = 0; i < tracks; i++) {
        RecordedEngine::Track t;
        t.cockpit = r.Get<uint32_t>() != 0;
        const uint32_t filters = r.Get<uint32_t>(), regions = r.Get<uint32_t>();
        if (filters > 8 || regions > 64) throw std::runtime_error("recorded engine: a bad track");
        r.Table(t.gain);
        for (uint32_t k = 0; k < filters; k++) {
            RecordedEngine::Filter f;
            const uint32_t kind = r.Get<uint32_t>();
            if (kind > RecordedEngine::Filter::kPeak) throw std::runtime_error("recorded engine: an unknown filter");
            f.kind = RecordedEngine::Filter::Kind(kind);
            for (float& hz : f.hz) hz = r.Finite();
            for (auto& band : f.gain) r.Table(band);
            t.filters.push_back(f);
        }
        for (uint32_t k = 0; k < regions; k++) {
            RecordedEngine::Region g;
            g.sample = r.Get<uint32_t>();
            g.root = r.Finite();
            if (g.sample >= e.samples.size() || (g.root != 0 && g.root < 100)) throw std::runtime_error("recorded engine: a bad region");
            r.Table(g.gain);
            t.regions.push_back(g);
        }
        e.tracks.push_back(std::move(t));
    }
    return e;
}

RecordedEngines::Biquad RecordedEngines::Design(bool high, double hz) { // Butterworth, 12 dB per octave
    const double w = 2 * kPi * std::clamp(hz, 10.0, 20000.0) / kSampleRate, c = std::cos(w), alpha = std::sin(w) / std::sqrt(2.0), a0 = 1 + alpha;
    const double edge = (high ? 1 + c : 1 - c) / 2 / a0;
    return {float(edge), float(high ? -2 * edge : 2 * edge), float(edge), float(-2 * c / a0), float((1 - alpha) / a0)};
}

RecordedEngines::Biquad RecordedEngines::Peak(double hz, double octaves, double decibels) {
    const double w = 2 * kPi * std::clamp(hz, 10.0, 20000.0) / kSampleRate, s = std::sin(w), c = std::cos(w), gain = std::pow(10.0, decibels / 40);
    const double alpha = s * std::sinh(std::log(2.0) / 2 * std::clamp(octaves, 0.05, 8.0) * w / s), a0 = 1 + alpha / gain;
    return {float((1 + alpha * gain) / a0), float(-2 * c / a0), float((1 - alpha * gain) / a0), float(-2 * c / a0), float((1 - alpha / gain) / a0)};
}

void RecordedEngines::Clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    voices_.clear();
}

void RecordedEngines::Add(size_t car, std::shared_ptr<const RecordedEngine> engine) {
    Voice v;
    v.engine = std::move(engine);
    for (const auto& track : v.engine->tracks) {
        TrackVoice t;
        t.phase.assign(track.regions.size(), 0.0);
        for (const auto& f : track.filters) {
            using Filter = RecordedEngine::Filter;
            t.filters.push_back({f.kind == Filter::kPeak ? Peak(f.hz[0], f.hz[1], f.gain[0][0]) : Design(f.kind == Filter::kHighPass, f.hz[0]), Design(true, f.hz[1])});
        }
        t.memory.assign(track.filters.size(), {});
        v.tracks.push_back(std::move(t));
    }
    std::lock_guard<std::mutex> lock(mutex_);
    if (voices_.size() <= car) voices_.resize(car + 1);
    voices_[car] = std::move(v);
}

void RecordedEngines::AddRelease(size_t car, std::shared_ptr<const RecordedRelease> release, float gain, double pitch) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (voices_.size() <= car) voices_.resize(car + 1);
    voices_[car].release = std::move(release), voices_[car].releaseGain = gain, voices_[car].releasePitch = pitch;
}

void RecordedEngines::Set(size_t car, const RecordedEngineState& state) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (car < voices_.size()) voices_[car].target = state;
}

void RecordedEngines::MixStream(float* output, size_t frames) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (Voice& v : voices_) {
        if (!v.engine && !v.release) continue;
        for (size_t at = 0; at < frames; at += kBlock) MixBlock(v, output + at * 2, std::min(kBlock, frames - at));
    }
}

void RecordedEngines::MixRelease(Voice& v, float* sum, size_t frames) {
    const float before = v.pressure, wanted = std::clamp(v.target.boost, 0.0f, 1.0f);
    v.pressure += (wanted - before) * float(1 - std::exp(-double(frames) / kSampleRate / (wanted > before ? kPressureRises : kPressureFalls)));
    if (wanted < before * 0.85f) // let out, not only sagging towards the red line
        for (size_t i = 0; i < v.release->shots.size(); i++) {
            const float below = v.release->shots[i].below;
            if (before < below || v.pressure >= below) continue;
            const auto slot = std::find_if(v.shots.begin(), v.shots.end(), [](const ShotVoice& s) { return !s.active; });
            if (slot != v.shots.end()) *slot = {i, 0.0, true};
        }
    for (ShotVoice& voice : v.shots) {
        if (!voice.active) continue;
        const auto& shot = v.release->shots[voice.shot];
        const auto& sample = v.release->samples[shot.sample];
        const double step = sample.rate / kSampleRate * v.releasePitch * v.now.pitch, last = double(sample.pcm.size() - 4); // the three samples of a loop's start are not its
        const float gain = shot.gain * v.releaseGain * v.now.blowOff;
        for (size_t f = 0; f < frames; f++) {
            if (voice.phase >= last) { voice.active = false; break; }
            const size_t p = size_t(voice.phase);
            const float d = float(voice.phase - double(p));
            sum[f] += (sample.pcm[p] + (sample.pcm[p + 1] - sample.pcm[p]) * d) * gain;
            voice.phase += step;
        }
    }
}

void RecordedEngines::MixBlock(Voice& v, float* output, size_t frames) {
    const RecordedEngineState from = v.now;
    const float viewFrom = v.cockpit;
    const double k = v.started ? 1 - std::exp(-double(frames) / kSampleRate / kGlide) : 1;
    const auto glide = [&](auto& a, auto b) { a += std::remove_reference_t<decltype(a)>((b - a) * k); };
    glide(v.now.rpm, v.target.rpm), glide(v.now.throttle, v.target.throttle), glide(v.now.pitch, v.target.pitch);
    glide(v.now.left, v.target.left), glide(v.now.right, v.target.right), glide(v.cockpit, v.target.cockpit ? 1.0f : 0.0f);
    glide(v.now.engine, v.target.engine), glide(v.now.blowOff, v.target.blowOff);
    v.now.valve = ExhaustValve::Glide(v.now.valve, v.target.valve, k);
    v.now.cams = v.started ? v.now.cams + (v.target.cams - v.now.cams) * float(1 - std::exp(-double(frames) / kSampleRate / .012)) : v.target.cams; // the pins lock at once
    const RecordedEngineState a = v.started ? from : v.now, b = v.now;
    const float viewA = v.started ? viewFrom : v.cockpit;
    v.started = true;
    if (std::max({a.left, a.right, b.left, b.right}) < kInaudible) return;

    std::array<float, kBlock> sum{};
    const float step = 1.0f / float(frames);
    for (size_t i = 0; i < v.tracks.size(); i++) {
        const auto& track = v.engine->tracks[i];
        TrackVoice& t = v.tracks[i];
        const auto gainAt = [&](const RecordedEngineState& s, float view) {
            return At(track.gain, s.throttle * double(RecordedEngine::kThrottles - 1)) * (track.cockpit ? view : 1 - view);
        };
        const float gainA = gainAt(a, viewA), gainB = gainAt(b, v.cockpit);
        const bool silent = std::max(gainA, gainB) < kInaudible;
        std::array<float, kBlock> x{};
        for (size_t n = 0; n < track.regions.size(); n++) {
            const auto& region = track.regions[n];
            const auto& sample = v.engine->samples[region.sample];
            const double length = double(sample.pcm.size() - 3), base = sample.rate / kSampleRate;
            const auto speed = [&](const RecordedEngineState& s) { return std::clamp(s.pitch * base * (region.root > 0 ? s.rpm / region.root : 1), 0.0, 16.0); };
            const double stepA = speed(a), stepB = speed(b);
            const float levelA = At(region.gain, a.rpm / kSpeedStep), levelB = At(region.gain, b.rpm / kSpeedStep);
            double phase = t.phase[n];
            if (silent || std::max(levelA, levelB) < kInaudible) { // it runs on unheard, so that the tracks stay together
                t.phase[n] = std::fmod(phase + (stepA + stepB) / 2 * double(frames), length);
                continue;
            }
            const float* pcm = sample.pcm.data();
            for (size_t f = 0; f < frames; f++) {
                const float u = (float(f) + 1) * step;
                const size_t p = size_t(phase);
                const float d = float(phase - double(p)), y0 = pcm[p], y1 = pcm[p + 1], y2 = pcm[p + 2], y3 = pcm[p + 3];
                // Hermite between the two middle samples.
                const float c1 = (y2 - y0) * .5f, c2 = y0 - 2.5f * y1 + 2 * y2 - .5f * y3, c3 = (y3 - y0) * .5f + 1.5f * (y1 - y2);
                x[f] += (((c3 * d + c2) * d + c1) * d + y1) * (levelA + (levelB - levelA) * u);
                phase += stepA + (stepB - stepA) * double(u);
                while (phase >= length) phase -= length;
            }
            t.phase[n] = phase;
        }
        if (silent) {
            if (!t.silent) std::fill(t.memory.begin(), t.memory.end(), std::array<Memory, 2>{});
            t.silent = true;
            continue;
        }
        t.silent = false;
        const auto run = [](const Biquad& q, Memory& m, float in) {
            const float out = q.b0 * in + m.z1;
            m.z1 = q.b1 * in - q.a1 * out + m.z2;
            m.z2 = q.b2 * in - q.a2 * out;
            return out;
        };
        for (size_t n = 0; n < track.filters.size(); n++) {
            const auto& filter = track.filters[n];
            auto& [first, second] = t.memory[n];
            if (filter.kind != RecordedEngine::Filter::kThreeBands) {
                for (size_t f = 0; f < frames; f++) x[f] = run(t.filters[n][0], first, x[f]);
                continue;
            }
            const double throttle = b.throttle * double(RecordedEngine::kThrottles - 1);
            const float low = At(filter.gain[0], throttle), middle = At(filter.gain[1], throttle), high = At(filter.gain[2], throttle);
            for (size_t f = 0; f < frames; f++) {
                const float l = run(t.filters[n][0], first, x[f]), h = run(t.filters[n][1], second, x[f]);
                x[f] = l * low + (x[f] - l - h) * middle + h * high;
            }
        }
        for (size_t f = 0; f < frames; f++) sum[f] += x[f] * (gainA + (gainB - gainA) * float(f + 1) * step) * (a.engine + (b.engine - a.engine) * float(f + 1) * step);
    }
    if (v.target.cams != 0) { // the small cams choke the top of it, the big ones let it out
        const float cut = 1 - std::exp(-6.2832f * 1100 / float(kSampleRate)), open = float(.4 + .6 * b.throttle);
        for (size_t f = 0; f < frames; f++) {
            const float cams = (a.cams + (b.cams - a.cams) * float(f + 1) * step) * open;
            v.camLow += (sum[f] - v.camLow) * cut;
            sum[f] = v.camLow * (1 + .10f * cams) + (sum[f] - v.camLow) * (1 + (cams > 0 ? .55f : .40f) * cams);
        }
    }
    if (b.valve < 1 || a.valve < 1) { // the engine only, not the turbo's valve
        const float cut = ExhaustValve::Cut(b.valve, float(kSampleRate));
        for (size_t f = 0; f < frames; f++) sum[f] = v.muffler(sum[f], a.valve + (b.valve - a.valve) * float(f + 1) * step, cut);
    }
    if (v.release) MixRelease(v, sum.data(), frames);
    const float release = float(std::exp(-1.0 / (kSampleRate * 0.15)));
    for (size_t f = 0; f < frames; f++) {
        const float u = float(f + 1) * step, level = std::abs(sum[f]) * v.limiter;
        v.limiter = level > kLoudest ? kLoudest / std::abs(sum[f]) : 1 - (1 - v.limiter) * release;
        const float s = sum[f] * v.limiter;
        output[f * 2] += s * (a.left + (b.left - a.left) * u);
        output[f * 2 + 1] += s * (a.right + (b.right - a.right) * u);
    }
}

std::filesystem::path RecordedEngineFolder() {
    const char* path = std::getenv("GT2_ENGINE_SOUNDS");
    return path && *path ? path : "silniki";
}

bool AnyRecordedEngine() {
    std::error_code none;
    for (std::filesystem::directory_iterator at(RecordedEngineFolder(), none), end; !none && at != end; at.increment(none))
        if (at->path().extension() == ".ack") return true;
    return false;
}

} // namespace gt2::audio

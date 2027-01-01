#include "game/audio/exhaust_pops.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iterator>

#include "game/audio/computed_engine.h"
#include "game/audio/exhaust_pop_recordings.h"
#include "game/audio/sound_files.h"
#include "game/audio/turbo_recordings.h"
#include "game/sim/car_body.h"

namespace gt2::audio {

static_assert(pop_recordings::kPops == kExhaustShots && pop_recordings::kAntilag == kAntilagShots && std::size(pop_recordings::kShots) == kPopShots);
static_assert(std::size(turbo_recordings::kDieselShots) == kDieselShots);

CarburettorFit CarburettorFitOf(const dyno::Parts& parts, bool injected, bool racing, int kit, int exhaustStage, int redLine) {
    CarburettorFit fit;
    fit.limit = std::max(redLine, 2000);
    if (!parts.carburettor || parts.diesel || (injected && (parts.original || !parts.cams))) return fit;
    // As sold: one small carburettor for an engine that stops at 4500, one for each cylinder on those that go past 7500.
    double base = racing ? 45 : std::clamp((fit.limit - 4500) / 100.0, 5.0, 30.0);
    if (parts.cams) base = std::max(base, 22.0) + 7 * std::clamp(kit, 1, 3); // big carburettors, and cams that let fuel straight through
    static constexpr double kExhaust[] = {.6, .85, 1.05, 1.25};
    fit.base = base * kExhaust[std::clamp(exhaustStage, 0, 3)];
    return fit;
}

CarburettorPops CarburettorPopsOf(const CarburettorFit& fit, const dyno::Parts& parts, const dyno::Map& map) {
    CarburettorPops pops;
    pops.limit = fit.limit, pops.big = parts.cams;
    if (fit.base <= 0) return pops;
    // Well set up it only crackles now and then. Rich jets leave fuel over, lean ones miss a beat, a late spark is still burning on its way out.
    const double afr = dyno::Read(parts, map, parts.ZoneRpm(2), 1).afr;
    const double rich = std::clamp(12.4 - afr, 0.0, 2.0), lean = std::clamp(afr - 13.1, 0.0, 2.0);
    pops.lean = lean > .1;
    pops.strength = int(std::lround(std::clamp(fit.base * (.8 + .4 * rich + .5 * lean + .04 * std::clamp(-map.distributor, 0, 12)), 2.0, 100.0)));
    return pops;
}

// The shots are those of computed_engine.h (FuelShots), of the car's own engine.
Pop ExhaustPops::Carburettors(const PopInputs& in) {
    using namespace computed;
    const CarburettorPops& c = in.carburettors;
    const double revs = double(in.rpm) / c.limit;
    const bool closed = in.throttle < 0x200;
    if (in.throttle >= 0x900) throttle_ = in.throttle;
    else if (closed && throttle_) throttle_ = 0, coast_ = 0, wait_ = 5 + Random(8); // the fuel has to gather in the exhaust first
    if (!closed) coast_ = -1;
    else if (coast_ >= 0) coast_++;
    const bool opened = shut_ > 8 && in.throttle >= 0xC00;
    const int coasted = shut_;
    shut_ = closed ? shut_ + 1 : in.throttle >= 0xC00 ? 0 : std::max(shut_ - 2, 0); // a foot that takes its time makes no cough
    shifting_ = in.shifting, cutting_ = in.cutting;
    if (wait_ > 0) wait_--;
    Pop p;
    p.fuel = true, p.fire = false;
    const auto play = [&](int first, int count, int percent) {
        p.sample = first + Random(count);
        if (p.sample == last_ && count > 1) p.sample = first + (p.sample - first + 1) % count;
        last_ = p.sample, p.tone = Random(4) - 2;
        p.volume = 0x4000 * (percent * (100 - Random(45)) / 100) / 100;
    };
    constexpr int kBang = kMutters + kThuds, kSpit = kBang + 1;
    // The throttle thrown open at low revs: the air is there before the fuel, the charge burns so slowly that it lights the next one
    // through the intake valve. Big carburettors do it now and then, lean ones most of the time, small ones hardly ever.
    const int cough = revs > .55 || revs < .1 ? 0 : (c.big ? 16 : 2) + (c.lean ? c.big ? 50 : 25 : 0);
    if (opened && Random(100) < cough) {
        play(kSpit, kSpits, c.big ? 75 : 45), p.kind = 1, wait_ = 6;
        cough_ = c.lean && c.big ? 1 + Random(2) : 0; // often not just once
    } else if (cough_ > 0 && wait_ == 0) {
        if (in.throttle >= 0xC00 && revs < .55) play(kSpit, kSpits, 55), p.kind = 0, wait_ = 5 + Random(8);
        cough_--;
    } else if (opened && coasted > 45 && !c.lean && c.strength >= 40 && Random(100) < c.strength / 6) {
        play(kBang, 1, 80), p.kind = 2, p.fire = true; // a rich one after a long way downhill: all that gathered goes at once
    } else if (coast_ > 0 && wait_ == 0 && revs > .22) {
        // It mutters as long as the car pushes the engine, most while the exhaust is hot. Single shots stand out of it only here and there.
        const double hot = std::max(.35, 1 - coast_ / 110.0), rate = (10 + c.strength * .9) * std::min(1.0, (revs - .1) / .5) * hot;
        if (Random(1000) < int(rate * 2.2)) {
            const int size = Random(100), thud = 4 + c.strength / 5;
            if (size < c.strength / 25 && coast_ > 12) play(kBang, 1, 70), p.kind = 2, p.fire = true;
            else if (size < thud) play(kMutters, kThuds, 28 + c.strength * 3 / 10), p.kind = 1;
            else play(0, kMutters, 16 + c.strength / 4), p.kind = 0;
            wait_ = 5 + Random(p.kind ? 26 : 16);
        }
    }
    return p;
}

Pop ExhaustPops::Step(const PopInputs& in) {
    if (in.carburettors.strength > 0) return Carburettors(in); // no ECU, so no map of its own
    const int pops = sim::EcuPops(in.flags), degrees = in.overrun > 0 && pops ? in.overrun : dyno::Overrun(pops, 0);
    // The recordings' two settings, light and strong, are 10 and 25 degrees; the others lie on the line through them.
    const auto along = [&](int light, int strong) { return light + int(std::lround((strong - light) * double(degrees - dyno::kLightOverrun) / (dyno::kStrongOverrun - dyno::kLightOverrun))); };
    const int antilag = sim::EcuAntilag(in.flags);
    const int rpm = in.diesel ? in.rpm * 8 / 5 : in.rpm; // 4500 rpm is a diesel's 7200
    const bool closed = in.throttle < 0x200, lifted = closed && throttle_ >= 0x900;
    const bool cut = in.cutting && !cutting_, shift = in.shifting && !shifting_;
    // The pedal's fall may take a few steps: remember that it was down.
    if (in.throttle >= 0x900) throttle_ = in.throttle;
    else if (closed) throttle_ = 0;
    cutting_ = in.cutting, shifting_ = in.shifting;
    if (lifted) frames_ = pops ? std::max(along(12, 34), 4) + Random(along(8, 16)) : 0; // the unburnt fuel lasts for a while
    if (!closed) frames_ = 0;
    if (frames_ > 0 && !in.surging) frames_--;
    if (wait_ > 0) wait_--;
    Pop p;
    auto play = [&](int kind, int volumePercent, int wait, bool lag = false) { // never the same shot twice in a row, each its own loudness
        const int first = lag ? kExhaustShots : kind, count = lag ? kAntilagShots : 3; // the bigger the pop, the fuller the recording
        p.sample = first + Random(count), p.kind = kind;
        if (p.sample == last_) p.sample = first + (p.sample - first + 1) % count;
        last_ = p.sample, p.tone = Random(3) - 1, p.volume = 0x4000 * (volumePercent * (100 - Random(kind == 2 ? 35 : 50)) / 100) / 100;
        wait_ = wait;
    };
    // Bursts with breaks: an even beat sounds like a drum.
    auto gap = [&](int longest) { const int r = Random(10); return r < 6 ? 2 + Random(2) : r < 9 ? 4 + Random(longest) : 7 + Random(longest * 2); };
    const bool limiting = limited_ > 0;
    limited_ = in.cutting && (in.flags & sim::kEcuHardCut) ? 12 : in.throttle < 0x900 ? 0 : std::max(limited_ - 1, 0);
    if (limited_ == 12 && cut && !limiting) { // the first cut lights the charge in the exhaust
        play(pops == 2 ? 2 : 1, pops ? 95 : 70, 3);
    } else if (limited_ > 0) { // then now and then, short ones: a shot at every cut is a drum
        if (wait_ == 0 && Random(100) < (pops ? 40 : 28)) play(Random(4) == 0 ? 1 : 0, pops ? 80 : 60, 2 + Random(5));
    } else if (in.surging) { // one sound at a time
    } else if (shift && (pops || in.flat) && in.throttle >= 0x900 && rpm > 4000) {
        play(pops == 2 ? 2 : 1, std::min(along(60, 90), 100), 3);
    } else if (wait_ == 0 && closed && antilag && in.rpm > sim::kAntilagRpm) {
        play(antilag == 2 || Random(3) == 0 ? 2 : 1, antilag == 2 ? 100 : 75, gap(antilag == 2 ? 3 : 7), true);
    } else if (wait_ == 0 && frames_ > 0 && rpm > along(2800, 2300) && Random(100) < along(45, 62)) {
        const int kind = Random(10);
        play(kind < along(0, 3) ? 2 : kind < along(3, 7) ? 1 : 0, std::min(along(60, 90), 100), gap(std::max(along(4, 3), 2)));
    }
    return p;
}

std::vector<int16_t> PopWave(int sample, bool diesel) {
    sample = std::clamp(sample, 0, (diesel ? kDieselShots : kPopShots) - 1);
    if (const auto file = SoundFile((diesel ? "diesel-shot-" : "pop-") + std::to_string(sample) + ".pcm"); file.size() >= 2) {
        std::vector<int16_t> wave(file.size() / 2);
        std::memcpy(wave.data(), file.data(), wave.size() * 2);
        return wave;
    }
    if (diesel) {
        const auto& shot = turbo_recordings::kDieselShots[std::clamp(sample, 0, kDieselShots - 1)];
        return {shot.data, shot.data + shot.size};
    }
    const auto& shot = pop_recordings::kShots[std::clamp(sample, 0, kPopShots - 1)];
    return {shot.data, shot.data + shot.size};
}

std::vector<uint8_t> EncodeAdpcm(const std::vector<int16_t>& wave) {
    static constexpr int kPositive[5] = {0, 60, 115, 98, 122}, kNegative[5] = {0, 0, -52, -55, -60};
    std::vector<uint8_t> out;
    int old = 0, older = 0;
    const size_t blocks = (wave.size() + 27) / 28;
    for (size_t b = 0; b < blocks; b++) {
        double best = 1e30;
        uint8_t block[16]{}, tried[16];
        int keepOld = 0, keepOlder = 0;
        for (int filter = 0; filter < 5; filter++)
            for (int shift = 0; shift <= 12; shift++) {
                int o = old, oo = older;
                double error = 0;
                std::fill(tried, tried + 16, uint8_t(0));
                tried[0] = uint8_t(filter << 4 | shift);
                for (size_t i = 0; i < 28 && error < best; i++) {
                    const size_t at = b * 28 + i;
                    const int want = at < wave.size() ? wave[at] : 0;
                    const int guess = (o * kPositive[filter] + oo * kNegative[filter] + 32) >> 6;
                    const int step = 1 << (12 - shift);
                    const int n = std::clamp(int(std::lround(double(want - guess) / step)), -8, 7);
                    const int got = std::clamp(guess + n * step, -32768, 32767);
                    error += double(want - got) * (want - got);
                    oo = o, o = got;
                    tried[2 + i / 2] = uint8_t(tried[2 + i / 2] | (n & 15) << (i % 2 * 4));
                }
                if (error < best) best = error, std::copy(tried, tried + 16, block), keepOld = o, keepOlder = oo;
            }
        old = keepOld, older = keepOlder;
        block[1] = b + 1 == blocks ? 1 : 0; // the end, without a loop
        out.insert(out.end(), block, block + 16);
    }
    return out;
}

std::vector<uint8_t> FuelShotData(const std::vector<float>& shot) { // 44100 Hz to the recordings' rate
    std::vector<int16_t> wave;
    constexpr double kStep = 44100 / 31183.0;
    for (double at = 0; at + 2 < double(shot.size()); at += kStep) {
        const size_t i = size_t(at);
        const float u = float(at - double(i));
        wave.push_back(int16_t(std::lround(std::clamp(shot[i] * (1 - u) + shot[i + 1] * u, -1.0f, 1.0f) * 30000)));
    }
    return EncodeAdpcm(wave);
}

std::vector<uint8_t> PopData(int sample, bool diesel) { return EncodeAdpcm(PopWave(sample, diesel)); }

InstSample PopSample(uint32_t address) {
    InstSample s{};
    s.address = uint16_t(address >> 3);
    s.volume = 0x4000;
    s.baseNote = 72 << 8, s.note = 66; // six semitones down: 31183 Hz
    s.priority = 20;
    s.flags = 1; // reverb
    s.adsr1 = 0x000F, s.adsr2 = 0x0003;
    return s;
}

} // namespace gt2::audio

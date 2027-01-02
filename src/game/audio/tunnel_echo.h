#pragma once
// Ours: the echo of a tunnel over the race's own sounds (engines, tyres, turbos, bangs; never the music). Early bounces off the
// walls, then a dense tail of eight crossed delays that loses its treble first, as concrete does. Silent, and free, in the open.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

namespace gt2::audio {

class TunnelEcho {
public:
    // 0 in the open .. 1 deep in a long tunnel (above 1: the player asked for more). Called once per step of the race.
    void Set(float amount) { target_ = std::clamp(amount, 0.f, 2.f); }
    bool Silent() const { return target_ <= 0 && send_ < 1e-4f && wet_ < 1e-4f; }

    // Adds the echo of what is already in the buffer, `frames` stereo frames at 44.1 kHz.
    void Mix(float* io, size_t frames) {
        if (Silent()) {
            if (!clean_) *this = TunnelEcho{}; // the next tunnel starts without the tail of this one
            return;
        }
        clean_ = false;
        if (early_.empty()) {
            early_.assign(kEarly * 2, 0.f);
            for (size_t i = 0; i < kLines; i++) lines_[i].assign(kDelay[i], 0.f), loss_[i] = std::pow(10.f, -3.f * float(kDelay[i]) / (kRate * kSeconds));
        }
        for (size_t f = 0; f < frames; f++) {
            send_ += (target_ - send_) * kSendStep;
            wet_ += (target_ - wet_) * (target_ > wet_ ? kSendStep : kLeaveStep); // out of the mouth it stays behind
            float in[2];
            for (size_t c = 0; c < 2; c++) {
                const float x = io[f * 2 + c];
                low_[c] += (x - low_[c]) * kRumble; // the deepest rumble would only boom
                in[c] = (x - low_[c]) * std::min(send_, 1.f);
                early_[at_ * 2 + c] = in[c];
            }
            float out[2] = {0, 0};
            for (const auto& tap : kTaps) {
                const size_t from = (at_ + kEarly - tap.delay) % kEarly;
                out[0] += early_[from * 2] * tap.same + early_[from * 2 + 1] * tap.cross;
                out[1] += early_[from * 2 + 1] * tap.same + early_[from * 2] * tap.cross;
            }
            at_ = (at_ + 1) % kEarly;

            std::array<float, kLines> v;
            float sum = 0;
            for (size_t i = 0; i < kLines; i++) {
                dull_[i] += (lines_[i][place_[i]] * loss_[i] - dull_[i]) * kTreble;
                if (std::fabs(dull_[i]) < 1e-15f) dull_[i] = 0; // numbers the processor is slow with
                v[i] = dull_[i], sum += v[i];
            }
            sum *= 2.f / float(kLines);
            for (size_t i = 0; i < kLines; i++) {
                lines_[i][place_[i]] = in[i & 1] + v[i] - sum;
                place_[i] = (place_[i] + 1) % kDelay[i];
                out[i & 1] += (i & 2 ? -v[i] : v[i]) * kTail;
            }
            // The echo takes only the room the sound itself leaves, or a loud exhaust would crackle.
            room_ += (1 - room_) * kRoomStep;
            for (size_t c = 0; c < 2; c++) {
                out[c] *= wet_ * kLevel;
                const float left = std::max(kLoudest - std::fabs(io[f * 2 + c]), 0.f);
                if (std::fabs(out[c]) * room_ > left) room_ = left / std::fabs(out[c]);
            }
            for (size_t c = 0; c < 2; c++) io[f * 2 + c] += out[c] * room_;
        }
    }

private:
    struct Tap { size_t delay; float same, cross; };
    static constexpr float kRate = 44100, kSeconds = 1.9f; // until the tail is 60 dB down
    static constexpr size_t kLines = 8, kEarly = 4096;
    static constexpr std::array<size_t, kLines> kDelay{1051, 1259, 1453, 1693, 1907, 2153, 2417, 2693}; // 24..61 ms, primes
    static constexpr Tap kTaps[] = {{571, .10f, .50f}, {853, .45f, .10f}, {1289, .08f, .38f}, {1801, .32f, .06f}, {2539, .05f, .25f}, {3571, .18f, .05f}};
    static constexpr float kSendStep = 1.f / (.05f * kRate), kLeaveStep = 1.f / (.35f * kRate);
    static constexpr float kRumble = .0135f, kTreble = .47f; // 95 Hz, about 4.5 kHz at every pass
    static constexpr float kTail = .42f, kLevel = .33f, kLoudest = .9f, kRoomStep = 1.f / (.25f * kRate);

    float target_ = 0, send_ = 0, wet_ = 0, room_ = 1;
    bool clean_ = true;
    std::array<float, 2> low_{};
    std::vector<float> early_;
    size_t at_ = 0;
    std::array<std::vector<float>, kLines> lines_;
    std::array<size_t, kLines> place_{};
    std::array<float, kLines> loss_{}, dull_{};
};

} // namespace gt2::audio

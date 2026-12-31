#pragma once
#include <cstdint>
#include <unordered_map>

#include "game/audio/car_sound.h"

namespace gt2::audio {

// A voice driver that scales the volumes of chosen voices and one-shot samples by a percentage (100 = unchanged)
// before they reach the wrapped driver. A persistent voice is chosen by its handle (the caller's int8_t voice slot),
// a fire-and-forget one-shot (null handle) by its sample address; everything unbound passes through untouched.
// The bound set is the switch: RaceAudio binds the player's car for a live race and drops it (Reset) for replays and
// the sound captures, so a replay never carries the scale, not even a stale one.
class VoiceGainDriver final : public VoiceDriver {
public:
    explicit VoiceGainDriver(VoiceDriver& inner) : inner_(inner) {}

    void BindVoice(const int8_t* handle, unsigned gainPercent) { voiceGains_[handle] = uint16_t(gainPercent); }
    void BindSample(uint16_t address, unsigned gainPercent) { sampleGains_[address] = uint16_t(gainPercent); }
    void Reset() { voiceGains_.clear(); sampleGains_.clear(); }
    // The volumes the player has set (F10), on top of the gains and kept through Reset; the caller drops them with ResetLevels.
    void LevelVoice(const int8_t* handle, unsigned percent) { voiceLevels_[handle] = uint16_t(percent); }
    void LevelSample(uint16_t address, unsigned percent) { sampleLevels_[address] = uint16_t(percent); }
    void ResetLevels() { voiceLevels_.clear(); sampleLevels_.clear(); }

    void Play(int8_t* handle, const VoiceRequest& request) override {
        const unsigned gain = handle ? GainOfVoice(handle) : GainOfSample(request.address);
        const unsigned level = handle ? Of(voiceLevels_, handle) : Of(sampleLevels_, request.address);
        if (gain == 100 && level == 100) {
            inner_.Play(handle, request);
            return;
        }
        VoiceRequest scaled = request;
        scaled.volumeLeft = Scale(request.volumeLeft, gain, level);
        scaled.volumeRight = Scale(request.volumeRight, gain, level);
        inner_.Play(handle, scaled);
    }
    void SetPriority(int8_t* handle, uint8_t priority) override { inner_.SetPriority(handle, priority); }
    void SetPitch(int8_t* handle, uint16_t pitch) override { inner_.SetPitch(handle, pitch); }
    void SetVolume(int8_t* handle, uint16_t left, uint16_t right) override {
        const unsigned gain = GainOfVoice(handle), level = Of(voiceLevels_, handle);
        if (gain == 100 && level == 100) {
            inner_.SetVolume(handle, left, right);
            return;
        }
        inner_.SetVolume(handle, Scale(left, gain, level), Scale(right, gain, level));
    }
    void Release(int8_t* handle) override { inner_.Release(handle); }
    void Detach(int8_t* handle) override { inner_.Detach(handle); }

private:
    template <typename Map, typename Key>
    static unsigned Of(const Map& map, Key key) {
        const auto it = map.find(key);
        return it == map.end() ? 100 : it->second;
    }
    unsigned GainOfVoice(const int8_t* handle) const { return Of(voiceGains_, handle); }
    unsigned GainOfSample(uint16_t address) const { return Of(sampleGains_, address); }
    static uint16_t Scale(uint16_t volume, unsigned gainPercent, unsigned levelPercent) {
        const uint64_t scaled = uint64_t(volume) * gainPercent * levelPercent / 10000;
        return uint16_t(scaled > 0x3FFF ? 0x3FFF : scaled);
    }

    VoiceDriver& inner_;
    std::unordered_map<const int8_t*, uint16_t> voiceGains_;
    std::unordered_map<uint16_t, uint16_t> sampleGains_;
    std::unordered_map<const int8_t*, uint16_t> voiceLevels_;
    std::unordered_map<uint16_t, uint16_t> sampleLevels_;
};

} // namespace gt2::audio

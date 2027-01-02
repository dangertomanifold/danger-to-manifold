#pragma once
#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "game/audio/audio_device.h"
#include "game/audio/car_sound.h"
#include "game/audio/computed_engines.h"
#include "game/audio/engine_kits.h"
#include "game/audio/exhaust_pops.h"
#include "game/audio/mixer.h"
#include "game/audio/recorded_engine.h"
#include "game/audio/turbo_sounds.h"
#include "game/audio/voice_gain.h"
#include "game/sim/race_sim.h"
#include "gt2formats/overlay_data.h"
#include "gt2formats/sound_bank.h"
#include "gt2vfs/gtfs.h"

// The race's sound as the product runs it: the banks of the cars from the disc (gt2formats/sound_bank.h), the
// executable's pitch / pan tables, the overlay's sample indices, one CarSound per car driven by the ported logic
// (car_sound.h) on the simulation's bodies, the native mixer and the Windows device. Everything is optional
// (--no-sound / no device): the simulation never depends on it.
namespace gt2::audio {

struct CarSoundSetup {
    int32_t controlClass = 0;  // 2 = player (intake + exhaust banks of the car), else AI (the shared exhaust bank)
    uint32_t soundId = 0;      // CarConfig::engineWord (EngineRow::word0A): the engine sound set number
    uint8_t exhaustByte = 0;   // CarConfig::exhaustByte: muffler stage, + 4 with a turbo kit
    bool turbo = false;        // CarConfig::flags bit 1: the AI cars pick engine/ene_t.es instead of ene_n.es
    bool diesel = false;       // ours: a player's car has a diesel's pops
    CarburettorFit carburettors; // ours: a player's car pops by itself, as its jets are set
    CarburettorPops carburettorPops;
    TurboFit turboFit;         // ours: what a player's car sounds like off the throttle
    EngineKit kit = EngineKit::kNone; // ours: a recorded engine instead of the game's banks
    computed::Car computed;    // ours: what a computed engine is made from
};

// The listener (the original's camera block, race task + 0xC4) in metres / metres per simulation frame.
struct Listener {
    float position[3] = {0, 0, 0};
    float velocity[3] = {0, 0, 0};   // per 30 Hz frame
    float axisSide[3] = {0, 0, 1};   // camera + 0xEC (stored, unused by the mix)
    float axisRight[3] = {1, 0, 0};  // camera + 0xF4: pans the car (positive = right)
    bool inCarView = false;          // camera + 0x10B == 0: the player's car at a fixed volume, no pan / doppler
    bool inCarViewAlt = false;       // camera + 0x10A != 0
    int focusedCar = 0;              // camera + 0x10C
    // The camera object's own fields, exact (cameraMotion true; StepTwoPlayer): + 0xB8 position (16.16 m), + 0xE4 direction of
    // motion (4096 = 1) and + 0xFC speed (16.16 m per frame) for the doppler, + 0xEC / + 0xF4 axes. Without them the values are
    // derived from the float fields above.
    bool cameraMotion = false;
    int32_t cameraSpeed = 0;
    int16_t cameraDirection[3] = {0, 0, 0};
    int32_t cameraPosition[3] = {0, 0, 0};
    int16_t cameraAxisSide[3] = {0, 0, 0};
    int16_t cameraAxisRight[3] = {0, 0, 0};
};

// The reverb unit as the game's boot programs it (preset 4 from the executable's table, depth 0x0FFF).
ReverbSettings GameReverb(const GuestImage& exe);

class RaceAudio {
public:
    RaceAudio();
    ~RaceAudio();

    // Loads the banks and tables for these cars. Throws std::runtime_error when a file is missing / malformed.
    void Load(const GtfsVolume& vol, const GuestImage& exe, const GuestImage& overlay, std::span<const CarSoundSetup> cars,
              std::span<const std::string> ids = {});
    // 0 GT2, 1 GT4, 2 both, 3 computed: no recordings of engines, turbos and their valves (computed_engine.h).
    static constexpr int kComputedEngines = 3;
    void SetEngineMode(int mode);
    // The player's own volumes (F10), in percent, whatever the engine mode: every car's engine with its exhaust's pops, the turbos'
    // spool and their blow-offs. 100 leaves everything as it is.
    struct Levels {
        int engine = 100, spool = 100, blowOff = 100;
        bool operator==(const Levels&) const = default;
    };
    void SetLevels(const Levels& levels);
    // The valve of a sports exhaust: closed, the engine and its pops are quieter and duller. Open is the sound as it is.
    void SetExhaustValve(size_t car, bool open);
    void SetCarburettors(size_t car, const dyno::Parts& parts, const dyno::Map& map) { if (car < carburettors_.size()) carburettorPops_[car] = CarburettorPopsOf(carburettors_[car], parts, map); } // likewise
    void SetChangeover(size_t car, int rpm) { if (car < computedCars_.size() && computedCars_[car].vtec) computedCars_[car].vtec = rpm; } // set on the dyno
    void SetOverrun(size_t car, int degrees) { overrunCar_ = int(car), overrun_ = degrees; } // the player's: how far the ignition is retarded off the throttle
    void SetMisfire(bool on) { misfire_ = on; } // the player's engine has no spark right now
    void SetGrinding(bool on) { grinding_ = on; } // the player's worn gearbox goes into gear right now
    void SetStalled(int car); // this car's engine has run dry or died and is silent, the others' as they were; -1 = none any more
    // Opens the sound device (false with `error`: the game keeps running silently).
    bool OpenDevice(std::string& error);
    // Dev aid (gt2game --record-audio): the device output is also written to a WAV (call before OpenDevice).
    bool RecordTo(const std::string& path) { return device_.Record(path); }
    void SetMasterVolume(uint8_t volume) { context_.masterVolume = volume; } // 0x801C9994 (0..255, 0xC0 in the dump)
    // The player's car volume gains (engine / exhaust + 30%, turbo / blow-off + 20%, tyres + 10%; game feel over the
    // original mix). Off by default: the live race turns them on; replays and the sound captures never bind them, so
    // the volumes the ported routines compute are what they play.
    void SetPlayerGainEnabled(bool enabled);
    // The SPU reverb of the EON voices (on after Load; --no-reverb turns it off).
    void SetReverbEnabled(bool enabled) { mixer_.SetReverbEnabled(enabled); }
    void SetTunnel(float amount) { mixer_.SetTunnel(amount); } // ours: 0 in the open .. 1 deep in a tunnel
    // The CD input of the mix: the race music (music_player.h); null detaches.
    void AttachMusic(StreamSource* music) { mixer_.SetStream(music); }
    void SetPaused(bool paused) { mixer_.SetPaused(paused); }
    void SetDriving(bool driving) { mixer_.SetVoicesPaused(!driving); }

    // Once per simulation frame, after RaceSim::Step: every car's sound from its body and the listener (0x80014E6C).
    void Step(const sim::RaceSim& race, const Listener& listener, bool attract);
    // The 2 player Battle's sound (game mode 0), once per simulation frame after RaceSim::Step and the frame's camera update:
    // `cameras` = the two camera objects (view + 0xC4 + i * 0x110) after it, `split` = the view flag the frame draws with (view +
    // 0x2EA). The original's sound pass (Sim 0x80015DF4) runs after the camera update but BEFORE the frame's draw: it reads the
    // car records' view values (car + 0x868 of 0x800133F0, car + 0x80C / + 0x808 / + 0x804 of 0x800140A4) and the split flag
    // (0x800292A0) the previous frame's draw left - split, 0x80014ED0: the two players' cars, car i with rank 0 against camera i
    // (0x800297F4 saves car 0's vector / volume around player 2's view pass, Sim 0x80029888..0x800298DC); else 0x80014E6C: every
    // car against camera 1.
    void StepTwoPlayer(const sim::RaceSim& race, const std::array<Listener, 2>& cameras, bool split, bool attract);
    // The state of the race setup for StepTwoPlayer: no view drawn yet (car + 0x80C / + 0x808 zero: the first sound pass hears
    // nothing), car + 0x85C = the cars' positions, `split` = the view flag of the setup.
    void PrimeTwoPlayer(const sim::RaceSim& race, bool split);
    // car + 0x85C at the race setup (0x800133F0 runs there once): the cars' positions the first frame's velocities are taken
    // from. Without it the first Step / StepTwoPlayer takes that frame's own positions.
    void Prime(const sim::RaceSim& race);
    // The dyno's sound: the first loaded car on the rollers, once per 30 Hz step. `load` 0..1 = the throttle.
    void StepBench(int rpm, double load, double spool, bool cutting, uint8_t ecuFlags);

    // The start signal (race_shell.h ShellHooks::sound 0x800189C4): stage 0 = a red light, 1 = the green light.
    void StartLight(int32_t stage);

    const CarSound& Sound(size_t car) const { return cars_[car]; }
    // The pop a player's car made in the last step (sample -1: none), for the fire at its exhaust.
    Pop LastPop(size_t car) const { return car < lastPops_.size() ? lastPops_[car] : Pop{}; }
    size_t CarCount() const { return cars_.size(); }
    int ActiveVoices() const { return mixer_.ActiveVoices(); }
    static constexpr int32_t kSpeedOfSound = 0x5AAAA; // 0x800AF22C in the dump: 340 m/s in 16.16 m per 1/60 s

private:
    // What a drawn frame leaves in a car's record for the next sound pass.
    struct CarView {
        int32_t relative[3] = {0, 0, 0}; // car + 0x80C
        int32_t distance = 0;            // car + 0x804
        int32_t volume = 0;              // car + 0x808
        int32_t velocity[3] = {0, 0, 0}; // car + 0x868
    };
    void ViewCar(const sim::RaceSim& race, size_t car, const Listener& camera, bool attract);
    void MixCar(const sim::RaceSim& race, size_t car, const CarView& view, const Listener& listener, int32_t rank, bool attract);
    void CarVelocity(const sim::RaceSim& race, size_t car, int32_t out[3]);
    // UpdateCarSound with what a player's car adds: the rev limiter heard as the cuts it makes, and the exhaust's pops.
    void Sound(size_t car, CarSoundInputs in, const sim::CarBody& body);
    void PlayFakeValve(size_t car);
    void PlayTurbo(size_t car, double pressure); // 0..1 of its boost, as the throttle closes
    void BindLevels();
    void BindWhines(); // the loudness of the engine kits' turbos, in every mode
    unsigned WhinePercent(size_t car) const;
    int LoadWhine(std::span<const uint8_t> data); // its index in effects_.samples
    void BindPlayerGains(); // the player's voices / blow-off sample of the loaded cars (SetPlayerGainEnabled)
    struct Bank { EngineBank bank; uint32_t address = 0; }; // address = where the data sits in the mixer's sample RAM
    uint32_t Upload(std::span<const uint8_t> data);
    int LoadEngineBank(const GtfsVolume& vol, const std::string& path);
    int LoadExtendedBank(std::span<const uint8_t> file); // an ENGN file at 48 kHz, in the memory beyond the original's
    std::shared_ptr<const RecordedEngine> RecordingOf(EngineKit kit); // null: no file, so the banks inside the program
    bool LoadKit(CarSound& sound, const CarSoundSetup& car, const uint32_t effectTokens[4]); // false: the game's banks
    static const EngineLayer* LayersOf(void* user, uint32_t token);
    static const InstSample* SampleOf(void* user, uint32_t token);
    static const InstSample* EffectOf(void* user, uint32_t index);

    Mixer mixer_;
    MixerVoiceDriver mixerDriver_{mixer_};
    VoiceGainDriver driver_{mixerDriver_};
    AudioDevice device_;
    CarSoundContext context_;
    std::vector<int16_t> sinTable_;
    std::vector<uint16_t> pitchTable_, panTable_;
    std::vector<Bank> banks_;
    InstBank effects_;
    uint32_t nextAddress_ = 0x1000;
    uint32_t nextExtended_ = kSampleRamSize;
    std::array<std::array<int, 2>, kEngineKits> kitBanks_{}; // engine, exhaust; -1 = not loaded
    std::array<std::shared_ptr<const RecordedEngine>, kEngineKits> recordings_; // stay loaded between races
    std::optional<double> benchBoost_;                       // on the dynamometer: its turbo's pressure, 0..1
    std::vector<uint8_t> whine_;                             // per car: a petrol turbo runs down instead of stopping dead
    struct Pedal { // a petrol turbo's valve answers the foot, not the pressure that follows it
        std::array<int16_t, 3> last{}; // the throttle of the last steps
        uint8_t steps = 0;             // left of a lift that holds the valve open
        bool Lifted(int16_t throttle);
    };
    std::vector<Pedal> pedal_;
    std::vector<uint8_t> gearRelease_; // steps left of a gear change letting the boost out, + 0x80 while the throttle is shut for it
    RecordedEngines engines_;                                // by car
    ComputedEngines computed_;                               // by car, from the first time they are asked for
    std::vector<computed::Car> computedCars_;
    struct VoiceSources final : StreamSource {
        RecordedEngines* recorded = nullptr;
        ComputedEngines* computed = nullptr;
        void MixStream(float* output, size_t frames) override { recorded->MixStream(output, frames), computed->MixStream(output, frames); }
    } sources_;
    struct BankLayers { uint8_t engine = 0, exhaust = 0; };
    std::vector<BankLayers> silenced_; // the layers of the cars' banks while the computed engines play
    void SetComputed(bool on);
    std::vector<uint8_t> computedOnly_; // by car: it has an engine of its own and the recordings are here, but not that one
    bool Computed(size_t car) const { return engineMode_ == kComputedEngines || (car < computedOnly_.size() && computedOnly_[car]); }
    void LoadAlternatives(const GtfsVolume& vol, std::span<const CarSoundSetup> cars, std::span<const std::string> ids); // the GT4 banks
    std::array<int, 3> spoolWhine_{};                       // by TurboFit::Spool, as kitWhine_
    std::array<int, kEngineKits> kitWhine_{};                // index in effects_.samples; -1 = none
    std::vector<CarSound> cars_;
    struct EnginePair {
        EngineSound engine, exhaust;
        bool replacement;
    };
    std::vector<EnginePair> alternatives_;
    int engineMode_ = 0;
    Levels levels_;
    int shutCar_ = -1; // the car with its valve closed
    uint32_t stalled_ = 0; // 1 << car
    bool misfire_ = false;
    bool grinding_ = false, ground_ = false; // now and at the last step
    std::array<std::optional<InstSample>, 2> grindSamples_; // of a small car and of a big one
    int overrunCar_ = -1, overrun_ = 0;
    std::vector<int32_t> controlClass_;
    std::vector<std::array<int32_t, 3>> previousPosition_; // car + 0x85C: 16.16 m, for the car velocity (car + 0x868)
    std::vector<uint8_t> primed_;
    std::vector<ExhaustPops> pops_;
    std::vector<Pop> lastPops_;
    std::vector<CarburettorFit> carburettors_;
    std::vector<CarburettorPops> carburettorPops_;
    std::vector<bool> diesel_;
    std::vector<uint8_t> bigCam_; // per car: a VTEC engine is on its big cams
    std::vector<TurboFit> turboFit_;
    std::vector<uint8_t> speakerArmed_; // the fake valve: the pedal has been down
    std::vector<TurboTurn> turboTurn_;
    std::array<std::optional<InstSample>, kTurboSounds> turboSamples_{}; // only what the players' cars need
    double benchLoad_ = 0; // StepBench: the last step's throttle
    std::array<std::array<InstSample, kPopShots>, 2> popSamples_{}; // of petrol engines and of diesels
    std::array<int, 2> loadedPops_{};
    std::vector<std::vector<InstSample>> fuelShots_; // per car: those of a player's carburettors (computed::FuelShots)
    std::vector<CarView> view_;          // StepTwoPlayer: the previous frame's draw
    bool lastSplit_ = false, twoPlayerPrimed_ = false;
    bool gainEnabled_ = false;
    bool loaded_ = false;
};

} // namespace gt2::audio

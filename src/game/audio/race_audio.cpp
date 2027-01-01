#include "game/sim/vtec.h"
#include "game/audio/race_audio.h"
#include "game/audio/gear_grind.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <map>
#include <optional>
#include "gt2formats/model_set.h"
#include <cstring>
#include <stdexcept>

#include "game/camera/race_camera.h"
#include "game/sim/drivetrain.h"
#include "game/sim/trig.h"

namespace gt2::audio {
namespace {

constexpr int kGearReleaseSteps = 10; // 1/3 s
constexpr int kPedalLift = 0x340; // a fifth of the pedal's way within three steps lets the boost out
constexpr double kOriginalValve = 0x1180; // the game's blow-off at a computed engine: the state of a full release
constexpr uint32_t kPitchTableAddress = 0x8008FDB8u; // 384 x u16 (0x8007A52C)
constexpr uint32_t kPanTableAddress = 0x800901B8u;   // 128 x u16 (0x8007A170)
constexpr uint32_t kEffectSamplesAddress = 0x8002F528u; // overlay: 6 sample indices (FUN_80018760, 0x80018138)
constexpr uint32_t kLightSamplesAddress = 0x8002F530u;  // overlay: 4 sample indices (0x800189C4)
constexpr uint32_t kAiBankToken = 0x80000000u;
// The player's car volume gains (game feel over the original mix): engine and exhaust + 30%, turbo and blow-off
// + 20%, tyres + 10%. They ride the voice driver (the ported routines in car_sound.cpp stay bit exact) and only the
// live race binds them (RaceAudio::SetPlayerGainEnabled): replays and the sound captures play the original mix.
constexpr unsigned kPlayerBankGainPercent = 130;
constexpr unsigned kPlayerTurboGainPercent = 120;
constexpr unsigned kPlayerTyreGainPercent = 110;
// The reverb the boot code (EXE 0x80010E14) sets up: 0x80079EF8(4) copies preset 4 of the table 0x80092EA4 (0x40 bytes =
// the 32 registers 0x1F801DC0..) and mBASE from 0x80092E90 + 4 * 2; 0x8007A0E0(1) sets SPU control bit 7; 0x8007A104
// (0x0FFF, 0x0FFF) the output volumes 0x1F801D84 / 0x1F801D86 (immediates of the call at 0x80010EA8).
constexpr uint32_t kReverbPresetTable = 0x80092EA4u, kReverbBaseTable = 0x80092E90u, kReverbPreset = 4;
constexpr int16_t kReverbDepth = 0x0FFF;

int32_t ToFixed16(float metres) { return int32_t(std::lround(double(metres) * 65536.0)); }

// 0x80081164: the unit vector (4096 = 1.0, s16) and the length (16.16) of a 16.16 vector (the GTE normalisation, ported in
// the camera library).
int32_t Normalise(const int32_t v[3], int32_t out[3]) {
    int16_t direction[3];
    const int32_t length = camera::VectorLength(direction, v);
    for (int i = 0; i < 3; i++) out[i] = direction[i];
    return length;
}

// 0x80081500: GTE MVMVA (sf = 1, lm = 0) of two s16 vectors - IR1 = (a . b) >> 12 saturated to s16.
int32_t Dot(const int32_t a[3], const int32_t b[3]) {
    const int64_t mac = (int64_t(a[0]) * b[0] + int64_t(a[1]) * b[1] + int64_t(a[2]) * b[2]) >> 12;
    return int32_t(std::clamp<int64_t>(mac, -0x8000, 0x7FFF));
}

void UnitOf(const float v[3], int32_t out[3]) {
    const double l = std::sqrt(double(v[0]) * v[0] + double(v[1]) * v[1] + double(v[2]) * v[2]);
    for (int i = 0; i < 3; i++) out[i] = l < 1e-6 ? 0 : int32_t(std::lround(v[i] / l * 4096.0));
}

} // namespace

RaceAudio::RaceAudio() {
    context_.driver = &driver_;
    context_.user = this;
    context_.layers = &RaceAudio::LayersOf;
    context_.sample = &RaceAudio::SampleOf;
    context_.effect = &RaceAudio::EffectOf;
}

RaceAudio::~RaceAudio() { device_.Close(); }

uint32_t RaceAudio::Upload(std::span<const uint8_t> data) {
    const uint32_t address = nextAddress_;
    if (!mixer_.Upload(address, data)) throw std::runtime_error("sound: the banks do not fit the 512 KB sample RAM");
    nextAddress_ = (address + uint32_t(data.size()) + 15) & ~15u;
    return address;
}

int RaceAudio::LoadEngineBank(const GtfsVolume& vol, const std::string& path) {
    Bank b;
    b.bank = ParseEngineBank(vol.Read(path));
    b.address = Upload(b.bank.data);
    for (EngineLayer& l : b.bank.layers) l.sampleAddress += b.address; // 0x80079078: the data's SPU address is added
    banks_.push_back(std::move(b));
    return int(banks_.size() - 1);
}

int RaceAudio::LoadExtendedBank(std::span<const uint8_t> file) {
    Bank b;
    b.bank = ParseEngineBank(std::vector<uint8_t>(file.begin(), file.end()));
    if (b.bank.layers.empty() || b.bank.data.empty() || b.bank.data.size() % 16 || !(b.bank.data[b.bank.data.size() - 15] & 1)) throw std::runtime_error("invalid ENGN data");
    for (auto& layer : b.bank.layers) {
        if (layer.rpmPitch <= 0 || !layer.pitch || layer.pitch > 16384) throw std::runtime_error("invalid ENGN pitch");
        layer.pitch = (layer.pitch * 48000 + kSampleRate / 2) / kSampleRate;
        layer.sampleAddress += nextExtended_;
    }
    b.address = nextExtended_;
    if (!mixer_.UploadExtended(nextExtended_, b.bank.data)) throw std::runtime_error("GT4 audio capacity exceeded");
    nextExtended_ += uint32_t(b.bank.data.size());
    banks_.push_back(std::move(b));
    return int(banks_.size() - 1);
}

std::shared_ptr<const RecordedEngine> RaceAudio::RecordingOf(EngineKit kit) {
    auto& engine = recordings_[size_t(kit)];
    if (engine) return engine;
    const auto path = RecordedEngineFolder() / (std::string(EngineKitName(kit)) + ".ack");
    std::error_code none;
    if (!std::filesystem::is_regular_file(path, none)) return nullptr;
    try {
        std::ifstream in(path, std::ios::binary);
        const std::vector<uint8_t> file((std::istreambuf_iterator<char>(in)), {});
        engine = std::make_shared<const RecordedEngine>(ParseRecordedEngine(file));
    } catch (const std::exception& e) {
        std::printf("sound: %s: %s\n", path.string().c_str(), e.what());
    }
    return engine;
}

int RaceAudio::LoadWhine(std::span<const uint8_t> data) {
    effects_.samples.push_back(PopSample(Upload(data)));
    effects_.samples.back().baseNote = 73 << 8 | 0x66; // full spool = 0.9 of the recording's speed
    return int(effects_.samples.size() - 1);
}

bool RaceAudio::LoadKit(CarSound& sound, const CarSoundSetup& car, const uint32_t effectTokens[4]) {
    if (car.kit == EngineKit::kNone) return false;
    const bool player = car.controlClass >= 2;
    const size_t kit = size_t(car.kit);
    const auto recording = RecordingOf(car.kit);
    try {
        const EngineKitData data = EngineKitDataOf(car.kit);
        if (!recording && data.exhaust.empty()) return false; // no recording: the game's own engine, or the computed one
        auto& [engine, exhaust] = kitBanks_[kit];
        if (player && engine < 0 && !recording) engine = LoadExtendedBank(data.engine);
        if (exhaust < 0 && !recording) exhaust = LoadExtendedBank(data.exhaust);
        auto layers = [&](int bank) { return uint8_t(banks_[size_t(bank)].bank.layers.size()); };
        if (recording) InitCarSound(context_, sound, player ? 0 : 1, 0, 0, 0, 0, effectTokens), engines_.Add(cars_.size(), recording); // its banks have no layers
        else if (player) InitCarSound(context_, sound, 0, uint32_t(engine), layers(engine), uint32_t(exhaust), layers(exhaust), effectTokens);
        else InitCarSound(context_, sound, 1, uint32_t(exhaust), layers(exhaust), 0, 0, effectTokens);
        if (player && !data.whine.empty() && TurboSpoolOf(car.turboFit.spool).data.empty()) { // or the turbo's own, by its size (Load)
            if (kitWhine_[kit] < 0) kitWhine_[kit] = LoadWhine(data.whine);
            sound.voices[0].sample = uint32_t(kitWhine_[kit]);
        }
        return true;
    } catch (const std::exception& e) {
        std::printf("sound: the game's own engine (%s)\n", e.what());
        return false;
    }
}

const EngineLayer* RaceAudio::LayersOf(void* user, uint32_t token) {
    RaceAudio& self = *static_cast<RaceAudio*>(user);
    return (token & 0xFFFF) < self.banks_.size() ? self.banks_[token & 0xFFFF].bank.layers.data() : nullptr;
}

const InstSample* RaceAudio::SampleOf(void* user, uint32_t token) {
    RaceAudio& self = *static_cast<RaceAudio*>(user);
    return &self.effects_.samples[token];
}

const InstSample* RaceAudio::EffectOf(void* user, uint32_t index) {
    RaceAudio& self = *static_cast<RaceAudio*>(user);
    return index < self.effects_.samples.size() ? &self.effects_.samples[index] : nullptr;
}

void RaceAudio::Load(const GtfsVolume& vol, const GuestImage& exe, const GuestImage& overlay, std::span<const CarSoundSetup> cars,
                     std::span<const std::string> ids) {
    engineMode_ = 0;
    alternatives_.assign(cars.size(), EnginePair{});
    banks_.clear();
    cars_.clear();
    driver_.Reset(); // the bound voices are fields of the old cars_ storage
    controlClass_.clear();
    previousPosition_.clear();
    primed_.clear();
    view_.clear();
    pops_.clear();
    lastPops_.clear();
    loadedPops_ = {};
    diesel_.clear();
    carburettors_.clear(), carburettorPops_.clear(), fuelShots_.clear();
    bigCam_.assign(cars.size(), 0);
    turboFit_.clear();
    speakerArmed_.assign(cars.size(), 0);
    turboTurn_.clear();
    turboSamples_ = {}, grindSamples_ = {}, grinding_ = ground_ = false;
    benchLoad_ = 0;
    twoPlayerPrimed_ = false;
    nextAddress_ = 0x1000;
    nextExtended_ = kSampleRamSize;
    kitBanks_.fill({-1, -1});
    kitWhine_.fill(-1);
    spoolWhine_.fill(-1);
    engines_.Clear();
    computed_.Clear();
    computedCars_.clear();
    computedOnly_.clear();
    silenced_.clear();
    sources_.recorded = &engines_, sources_.computed = &computed_;
    mixer_.SetVoiceSource(&sources_);
    // Tables of the executable and the race overlay.
    sinTable_.assign(sim::SinTable().begin(), sim::SinTable().end());
    pitchTable_.resize(384);
    const uint32_t pitchTable = exe.Sim(kPitchTableAddress), panTable = exe.Sim(kPanTableAddress); // this build's tables (exe_profile.h)
    for (uint32_t i = 0; i < 384; i++) pitchTable_[i] = exe.Get<uint16_t>(pitchTable + i * 2);
    panTable_.resize(128);
    for (uint32_t i = 0; i < 128; i++) panTable_[i] = exe.Get<uint16_t>(panTable + i * 2);
    context_.sinTable = sinTable_.data();
    context_.pitchTable = pitchTable_.data();
    context_.panTable = panTable_.data();
    const uint32_t effectSamples = overlay.Sim(kEffectSamplesAddress), lightSamples = overlay.Sim(kLightSamplesAddress);
    for (uint32_t i = 0; i < 6; i++) context_.effectSamples[i] = overlay.Get<uint8_t>(effectSamples + i);
    for (uint32_t i = 0; i < 4; i++) context_.lightSamples[i] = overlay.Get<uint8_t>(lightSamples + i);
    mixer_.SetReverb(GameReverb(exe));
    // The race effect bank (0x8017D894 -> sound/se01.ins).
    effects_ = ParseInstBank(vol.Read("sound/se01.ins"));
    const uint32_t effectAddress = Upload(effects_.data);
    for (InstSample& s : effects_.samples) s.address = uint16_t(s.address + (effectAddress >> 3)); // 0x80078974
    for (uint8_t index : context_.effectSamples)
        if (index >= effects_.samples.size()) throw std::runtime_error("sound: effect sample index outside sound/se01.ins");
    // The cars' banks (0x8001882C: the players' intake + exhaust sets, the AI's shared exhaust set).
    int aiBank[2] = {-1, -1};
    const uint32_t effectTokens[4] = {context_.effectSamples[0], context_.effectSamples[1], context_.effectSamples[2], context_.effectSamples[3]};
    for (const CarSoundSetup& car : cars) {
        CarSound sound{};
        if (LoadKit(sound, car, effectTokens)) {
        } else if (car.controlClass >= 2) {
            const int engine = LoadEngineBank(vol, EngineSoundPath(car.soundId));
            const int exhaust = LoadEngineBank(vol, ExhaustSoundPath(car.soundId, car.exhaustByte));
            InitCarSound(context_, sound, 0, uint32_t(engine), uint8_t(banks_[size_t(engine)].bank.layers.size()), uint32_t(exhaust),
                         uint8_t(banks_[size_t(exhaust)].bank.layers.size()), effectTokens);
        } else {
            int& bank = aiBank[car.turbo ? 1 : 0];
            if (bank < 0) bank = LoadEngineBank(vol, AiExhaustSoundPath(car.turbo));
            InitCarSound(context_, sound, 1, uint32_t(bank), uint8_t(banks_[size_t(bank)].bank.layers.size()), 0, 0, effectTokens);
        }
        if (const auto spool = TurboSpoolOf(car.turboFit.spool); car.controlClass >= 2 && !spool.data.empty()) {
            int& whine = spoolWhine_[size_t(car.turboFit.spool)];
            try {
                if (whine < 0) whine = LoadWhine(spool.data);
                sound.voices[0].sample = uint32_t(whine);
            } catch (const std::exception& e) {
                std::printf("sound: the turbo keeps its own (%s)\n", e.what());
            }
        }
        cars_.push_back(sound);
        controlClass_.push_back(car.controlClass);
        diesel_.push_back(car.diesel);
        carburettors_.push_back(car.carburettors), carburettorPops_.push_back(car.carburettorPops);
        computedCars_.push_back(car.computed);
        computedOnly_.push_back(car.kit != EngineKit::kNone && !RecordingOf(car.kit) && AnyRecordedEngine());
        turboFit_.push_back(car.turboFit);
        turboTurn_.emplace_back();
        previousPosition_.push_back({0, 0, 0});
        primed_.push_back(0);
        view_.push_back(CarView{});
        pops_.emplace_back();
        lastPops_.emplace_back();
    }
    // The player's car (control class >= 2) voices take the gains; the blow-off one-shot only fires for the player's
    // cars (CarSound mode 0), so its sample is bound outright. Only a live race asks for them (SetPlayerGainEnabled):
    // replays and the sound captures leave the driver with no bindings, so they hear the original mix.
    loaded_ = true;
    try { // a turbo without its sound keeps the game's
        for (const CarSoundSetup& c : cars)
            if (const int s = c.turboFit.fake ? kFakeSound : c.turboFit.sound; c.controlClass >= 2 && s >= 0 && !turboSamples_[size_t(s)]) turboSamples_[size_t(s)] = PopSample(uint32_t(Upload(TurboData(s))));
    } catch (const std::exception& e) {
        std::printf("sound: the game's own blow-off (%s)\n", e.what());
    }
    for (size_t i = 0; i < cars.size() && i < cars_.size(); i++) {
        const TurboRelease release = cars[i].controlClass >= 2 ? TurboReleaseOf(cars[i].turboFit) : TurboRelease{};
        if (!release.file) continue;
        const auto path = RecordedEngineFolder() / (std::string(release.file) + ".ack");
        std::error_code none;
        if (!std::filesystem::is_regular_file(path, none)) continue; // without it the one sample plays
        try {
            std::ifstream in(path, std::ios::binary);
            const std::vector<uint8_t> file((std::istreambuf_iterator<char>(in)), {});
            engines_.AddRelease(i, std::make_shared<const RecordedRelease>(ParseRecordedRelease(file)), release.gain, release.pitch);
        } catch (const std::exception& e) {
            std::printf("sound: %s: %s\n", path.string().c_str(), e.what());
        }
    }
    whine_.assign(cars_.size(), 0);
    gearRelease_.assign(cars_.size(), 0);
    pedal_.assign(cars_.size(), {});
    BindWhines();
    if (gainEnabled_) BindPlayerGains();
    BindLevels();
    try { // our own samples last: a race whose banks fill the memory makes do with fewer
        if (std::any_of(cars.begin(), cars.end(), [](const CarSoundSetup& c) { return c.controlClass >= 2; })) for (size_t i = 0; i < grindSamples_.size(); i++) grindSamples_[i] = PopSample(uint32_t(Upload(FuelShotData(GearGrind(kGrindKinds[i])))));
        fuelShots_.assign(cars_.size(), {});
        for (size_t i = 0; i < cars.size() && i < cars_.size(); i++)
            if (cars[i].controlClass >= 2 && cars[i].carburettors.base > 0)
                for (const auto& shot : computed::FuelShots(computed::DescriptionOf(cars[i].computed))) fuelShots_[i].push_back(PopSample(uint32_t(Upload(FuelShotData(shot)))));
        for (const bool diesel : {false, true}) { // a diesel's are duller; only what the players' cars need
            const bool wanted = std::any_of(cars.begin(), cars.end(), [&](const CarSoundSetup& c) { return c.controlClass >= 2 && c.diesel == diesel && c.carburettors.base <= 0; });
            for (int& n = loadedPops_[diesel]; wanted && n < (diesel ? kDieselShots : kPopShots); n++) popSamples_[diesel][size_t(n)] = PopSample(uint32_t(Upload(PopData(n, diesel))));
        }
    } catch (const std::exception& e) {
        std::printf("sound: only %d exhaust pops (%s)\n", loadedPops_[0] + loadedPops_[1], e.what());
    }
    BindLevels(); // the pops have their places now
    LoadAlternatives(vol, cars, ids);
    SetComputed(true); // the engines that are computed whatever the setting
}

void RaceAudio::LoadAlternatives(const GtfsVolume& vol, std::span<const CarSoundSetup> cars, std::span<const std::string> ids) {
    if (ids.empty() || gt4ModelSetRoot.empty()) return;
    const auto root = gt4ModelSetRoot / "audio";
    try {
        if (!std::filesystem::is_regular_file(root / "index.json")) return;
        const auto index = json::ReadFile((root / "index.json").string());
        std::map<std::filesystem::path, uint32_t> cache;
        auto load = [&](EngineSound& dst, const std::filesystem::path& path) {
            auto found = cache.find(path);
            if (found == cache.end()) {
                const auto bytes = std::filesystem::file_size(path);
                if (bytes < 48 || bytes > 262144) throw std::runtime_error("invalid ENGN size");
                std::vector<uint8_t> raw(static_cast<size_t>(bytes));
                std::ifstream file(path, std::ios::binary);
                if (!file.read(reinterpret_cast<char*>(raw.data()), std::streamsize(bytes)))
                    throw std::runtime_error("short ENGN read");
                found = cache.emplace(path, uint32_t(LoadExtendedBank(raw))).first;
            }
            InitEngineSound(dst, found->second, uint8_t(banks_[found->second].bank.layers.size()), 0);
        };
        const bool replacements = gt4ModelSetEnabled && Gt4ModelSetInstalled();
        for (size_t i = 0; i < std::min(ids.size(), cars.size()); ++i) {
            const auto* row = index.Get(EngineSoundCarId(ids[i]));
            if (!row || engines_.Has(i) || banks_[cars_[i].exhaust.layerTable].address >= kSampleRamSize) continue; // none, or an engine kit's already
            try {
                const auto number = row->IntAt("number"), variant = row->IntAt("variant");
                if (number < 0 || number > 65535 || variant < 0 || variant > 7) continue;
                const auto name = std::to_string(100000 + number).substr(1);
                auto folder = std::string(variant >= 4 ? "turbo" : "normal") + std::to_string(variant % 4);
                EnginePair pair{};
                pair.replacement = replacements || vol.IsExpansionAsset("carobj/" + ids[i] + ".cdo");
                if (cars[i].controlClass >= 2) load(pair.engine, root / "engine" / name);
                load(pair.exhaust, root / folder / name);
                alternatives_[i] = pair;
            } catch (const std::exception& e) {
                std::fprintf(stderr, "GT4 audio %s: %s, using GT2\n", ids[i].c_str(), e.what());
            }
        }
    } catch (const std::exception& e) {
        std::fprintf(stderr, "GT4 audio: %s\n", e.what());
    }
}

void RaceAudio::SetEngineMode(int mode) {
    if (mode == engineMode_) return;
    SetComputed(false);
    for (size_t i = 0; i < alternatives_.size(); ++i) {
        auto& other = alternatives_[i];
        auto enabled = [&](int m) { return m == 1 || (m == 2 && other.replacement); };
        if (!other.exhaust.layerCount || enabled(mode) == enabled(engineMode_)) continue;
        auto change = [&](EngineSound& active, EngineSound& spare) {
            for (auto& slot : active.slots) {
                driver_.Release(&slot.handle);
                driver_.Detach(&slot.handle);
            }
            InitEngineSound(active, active.layerTable, active.layerCount, 0);
            std::swap(active, spare);
        };
        if (other.engine.layerCount) change(cars_[i].engine, other.engine);
        change(cars_[i].exhaust, other.exhaust);
    }
    engineMode_ = mode;
    SetComputed(true);
}

void RaceAudio::SetComputed(bool on) {
    if (on && std::none_of(computedOnly_.begin(), computedOnly_.end(), [&](uint8_t only) { return only || engineMode_ == kComputedEngines; })) return;
    if (on && computed_.Empty())
        for (size_t i = 0; i < computedCars_.size(); i++) computed_.Add(i, computed::DescriptionOf(computedCars_[i]));
    if (on) silenced_.assign(cars_.size(), {});
    for (size_t i = 0; i < cars_.size() && i < silenced_.size(); i++) {
        if (!Computed(i)) continue;
        auto layers = [&](EngineSound& sound, uint8_t& kept) {
            for (auto& slot : sound.slots) {
                driver_.Release(&slot.handle);
                driver_.Detach(&slot.handle);
            }
            if (on) kept = sound.layerCount;
            InitEngineSound(sound, sound.layerTable, on ? uint8_t(0) : kept, 0);
        };
        layers(cars_[i].engine, silenced_[i].engine);
        layers(cars_[i].exhaust, silenced_[i].exhaust);
        engines_.Set(i, {}); // silent, whichever of the two is not asked for
        computed_.Set(i, {});
    }
}

unsigned RaceAudio::WhinePercent(size_t car) const {
    for (size_t k = 0; k < spoolWhine_.size(); k++)
        if (spoolWhine_[k] >= 0 && cars_[car].voices[0].sample == uint32_t(spoolWhine_[k])) return TurboSpoolOf(TurboFit::Spool(k)).percent;
    for (size_t k = 0; k < kitWhine_.size(); k++)
        if (kitWhine_[k] >= 0 && cars_[car].voices[0].sample == uint32_t(kitWhine_[k])) return EngineKitDataOf(EngineKit(k)).whinePercent;
    return 100;
}

void RaceAudio::SetLevels(const Levels& levels) {
    if (levels == levels_) return;
    levels_ = levels;
    if (loaded_) BindLevels();
}

void RaceAudio::SetExhaustValve(size_t car, bool open) {
    const int shut = open ? -1 : int(car);
    if (shut == shutCar_) return;
    shutCar_ = shut;
    if (loaded_) BindLevels();
}

void RaceAudio::SetStalled(int car) {
    const uint32_t now = car < 0 ? 0 : stalled_ | 1u << car;
    if (now == stalled_) return;
    stalled_ = now;
    if (loaded_) BindLevels();
}

void RaceAudio::BindLevels() {
    driver_.ResetLevels();
    const bool cams = std::any_of(computedCars_.begin(), computedCars_.end(), [](const computed::Car& c) { return c.vtec > 0; });
    if (levels_ == Levels{} && shutCar_ < 0 && !stalled_ && !cams) return;
    for (size_t car = 0; car < cars_.size(); car++) {
        CarSound& sound = cars_[car];
        const bool shut = int(car) == shutCar_; // the original's banks have no filter: the exhaust's goes further down
        const int engine = stalled_ >> car & 1 ? 0 : levels_.engine;
        const bool vtec = car < computedCars_.size() && computedCars_[car].vtec > 0; // the game's banks: the intake opens up on the big cams
        for (EngineSlot& slot : sound.engine.slots) driver_.LevelVoice(&slot.handle, unsigned(engine * (shut ? 75 : 100) * (!vtec ? 100 : bigCam_[car] ? 130 : 78) / 10000));
        for (EngineSlot& slot : sound.exhaust.slots) driver_.LevelVoice(&slot.handle, unsigned(engine * (shut ? 35 : 100) * (!vtec ? 100 : bigCam_[car] ? 115 : 88) / 10000));
        driver_.LevelVoice(&sound.voices[0].handle, stalled_ >> car & 1 ? 0 : unsigned(levels_.spool));
    }
    driver_.LevelSample(EffectOf(context_.user, context_.effectSamples[4])->address, unsigned(levels_.blowOff));
    for (const auto& s : turboSamples_) if (s) driver_.LevelSample(s->address, unsigned(levels_.blowOff));
    for (const auto& shots : fuelShots_)
        for (const InstSample& shot : shots) driver_.LevelSample(shot.address, unsigned(levels_.engine));
    for (size_t kind = 0; kind < popSamples_.size(); kind++)
        for (int i = 0; i < loadedPops_[kind]; i++) driver_.LevelSample(popSamples_[kind][size_t(i)].address, unsigned(levels_.engine));
}

void RaceAudio::BindWhines() {
    for (size_t i = 0; i < cars_.size(); i++)
        if (const unsigned percent = WhinePercent(i); percent != 100) driver_.BindVoice(&cars_[i].voices[0].handle, uint16_t(percent));
}

void RaceAudio::BindPlayerGains() {
    for (size_t i = 0; i < cars_.size(); i++) {
        if (controlClass_[i] < 2) continue;
        CarSound& sound = cars_[i];
        for (EngineSlot& slot : sound.engine.slots) driver_.BindVoice(&slot.handle, kPlayerBankGainPercent);
        for (EngineSlot& slot : sound.exhaust.slots) driver_.BindVoice(&slot.handle, kPlayerBankGainPercent);
        driver_.BindVoice(&sound.voices[0].handle, uint16_t(kPlayerTurboGainPercent * WhinePercent(i) / 100));                              // turbo whine
        for (size_t v = 1; v < 4; v++) driver_.BindVoice(&sound.voices[v].handle, kPlayerTyreGainPercent); // squeal, slip 1, slip 5
    }
    driver_.BindSample(EffectOf(context_.user, context_.effectSamples[4])->address, kPlayerTurboGainPercent); // blow-off
    for (const auto& s : turboSamples_) if (s) driver_.BindSample(s->address, kPlayerTurboGainPercent);
}

// The live race calls this every simulation frame (race_view.cpp / split_race.cpp); only a change rebuilds the bindings,
// so replay frames do not touch the driver and the volumes car_sound.cpp computes are the ones that play.
void RaceAudio::SetPlayerGainEnabled(bool enabled) {
    if (enabled == gainEnabled_) return;
    gainEnabled_ = enabled;
    driver_.Reset();
    if (loaded_) BindWhines();
    if (enabled && loaded_) BindPlayerGains();
}

bool RaceAudio::OpenDevice(std::string& error) { return device_.Open(mixer_, error); }

ReverbSettings GameReverb(const GuestImage& exe) {
    ReverbSettings r;
    const uint32_t presets = exe.Sim(kReverbPresetTable), bases = exe.Sim(kReverbBaseTable);
    for (uint32_t i = 0; i < 32; i++) r.registers[i] = exe.Get<uint16_t>(presets + kReverbPreset * 0x40 + i * 2);
    r.base = exe.Get<uint16_t>(bases + kReverbPreset * 2);
    r.outLeft = r.outRight = kReverbDepth;
    r.enabled = true;
    return r;
}

void RaceAudio::Step(const sim::RaceSim& race, const Listener& listener, bool attract) {
    if (!loaded_) return;
    mixer_.Poll();
    const size_t count = std::min(cars_.size(), race.CarCount());
    int32_t listenerPosition[3], listenerVelocity[3], listenerDir[3], axisSide[3], axisRight[3];
    for (int i = 0; i < 3; i++) { listenerPosition[i] = ToFixed16(listener.position[i]); listenerVelocity[i] = ToFixed16(listener.velocity[i]); }
    const int32_t listenerSpeed = Normalise(listenerVelocity, listenerDir);
    UnitOf(listener.axisSide, axisSide);
    UnitOf(listener.axisRight, axisRight);
    // 0x800140A4 per car: the relative vector, the distance volume; the cars are then visited nearest first.
    struct Entry { size_t car; int32_t distance, volume, relative[3], velocity[3]; };
    std::vector<Entry> entries;
    for (size_t car = 0; car < count; car++) {
        const sim::CarPose pose = race.Pose(car);
        Entry e{car, 0, 0, {}, {}};
        for (int i = 0; i < 3; i++) {
            e.relative[i] = pose.worldPosition[size_t(i)] - listenerPosition[i];
        }
        CarVelocity(race, car, e.velocity);
        e.volume = DistanceVolume(e.relative, controlClass_[car] < 2, attract, &e.distance);
        entries.push_back(e);
    }
    std::stable_sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) { return a.distance < b.distance; });
    for (size_t rank = 0; rank < entries.size(); rank++) {
        const Entry& e = entries[rank];
        CarSoundInputs in;
        in.distanceVolume = e.volume;
        in.muted = false;
        in.rank = int32_t(rank) + 1;
        in.focused = int(e.car) == listener.focusedCar;
        in.controlClass = controlClass_[e.car];
        in.attract = attract;
        in.inCarView = listener.inCarView;
        in.inCarViewAlt = listener.inCarViewAlt;
        in.rate = 30;
        int32_t dir[3], carDir[3];
        Normalise(e.relative, dir);
        const int32_t carSpeed = Normalise(e.velocity, carDir);
        in.panSide = Dot(dir, axisSide);
        in.pan = Dot(dir, axisRight);
        in.doppler = DopplerFactor(kSpeedOfSound, listenerSpeed, Dot(dir, listenerDir), carSpeed, Dot(dir, carDir));
        Sound(e.car, in, race.CarAt(e.car).body);
    }
}

bool RaceAudio::Pedal::Lifted(int16_t throttle) {
    // A key lets the pedal up over three steps and a trigger over as many: the first of them opens the valve already.
    const int16_t most = *std::max_element(last.begin(), last.end());
    const bool falls = throttle < last[0], up = throttle > last[0] + 0x100;
    if (up) steps = 0;
    else if (steps) steps--;
    if (falls && !steps && most - throttle >= kPedalLift) {
        steps = kGearReleaseSteps;
        last.fill(throttle); // the rest of the same lift is not another one
    } else last = {throttle, last[0], last[1]};
    return steps != 0;
}

void RaceAudio::Sound(size_t car, CarSoundInputs in, const sim::CarBody& body) {
    in.body = reinterpret_cast<const uint8_t*>(&body);
    const bool player = controlClass_[car] >= 2, cut = player && (body.revLimiterActive != 0 || misfire_) && !in.attract;
    std::optional<sim::CarBody> quiet;
    if (cut) { // no fire in the cylinders: the exhaust goes quiet until the limiter lets go
        quiet = body;
        quiet->engineVisual1 = uint8_t(body.engineVisual1 * 3 / 10);
        quiet->engineVisual0 = uint8_t(body.engineVisual0 * 7 / 10);
    }
    const bool ownTurbo = player && turboFit_[car].sound >= 0 && turboSamples_[size_t(turboFit_[car].sound)];
    const bool computed = Computed(car) && computed_.Has(car);
    // A computed engine on its factory petrol turbo keeps the valve the game has always had; the tuned ones are computed as well.
    const bool original = computed && player && !diesel_[car] && computedCars_[car].boost > 0 && computedCars_[car].turbo == computed::Car::kFactory;
    const double boost = !ownTurbo && !original ? 0 : benchBoost_ ? *benchBoost_ : // against what this turbo can make: many cars never reach the tables' cap
        (sim::BoostMultiplier(body, int16_t(body.turboSpool[0]), int16_t(body.turboSpool[1])) - 0x1000) / double(std::max(1, std::min<int32_t>(body.boostCap, body.turboBoost[0] + body.turboBoost[1])));
    if (ownTurbo && body.blowOffState > 0) { // ours instead of the game's
        if (!quiet) quiet = body;
        quiet->blowOffState = -1;
    }
    if (computed && player && (body.exhaustFlame || (body.blowOffState > 0 && !diesel_[car]))) { // its own turbo
        if (!quiet) quiet = body;
        quiet->exhaustFlame = 0;
        if (!diesel_[car]) quiet->blowOffState = int16_t(original && body.blowOffState > 0 && boost > 0.3 ? std::lround(kOriginalValve * std::min(boost, 1.0)) : -1);
    }
    const bool release = !computed && engines_.HasRelease(car);
    if (release) {
        uint8_t& whine = whine_[car];
        whine = std::max(body.exhaustFlame, uint8_t(whine * 13 / 16)); // 30 Hz
        if (whine != body.exhaustFlame) {
            if (!quiet) quiet = body;
            quiet->exhaustFlame = whine;
        }
    }
    if (quiet) in.body = reinterpret_cast<const uint8_t*>(&*quiet);
    const int vtec = computedCars_[car].vtec;
    if (const bool big = vtec && sim::BigCam(bigCam_[car] != 0, body.engineRpm, vtec); big != (bigCam_[car] != 0)) bigCam_[car] = big, BindLevels();
    CarSound& sound = cars_[car];
    UpdateCarSound(context_, sound, in);
    // A gear change shuts the throttle for a few steps even with the pedal down. The boost of the simulation falls too slowly to be
    // let out before the clutch is in again, so the valve opens at once and stays open long enough to be heard.
    const bool shut = (release || (computed && player)) && body.clutchState == 3 && body.effectiveThrottle < 0x200;
    // Antilag holds the boost of the simulation up; the valve opens all the same.
    const bool lifted = player && pedal_[car].Lifted(body.throttle) && (computed || !diesel_[car]);
    if (turboFit_[car].fake && player && !in.attract) { // its switch is on the pedal
        const bool up = body.throttle < 0x400;
        if (up && speakerArmed_[car]) PlayFakeValve(car);
        speakerArmed_[car] = !up && (speakerArmed_[car] || body.throttle > 0xC00);
    }
    if (release) {
        uint8_t& left = gearRelease_[car];
        const int steps = shut && !(left & 0x80) ? kGearReleaseSteps : std::max((left & 0x7F) - 1, 0);
        left = uint8_t(steps | (shut ? 0x80 : 0));
    }
    if (engines_.Has(car) || release || computed) {
        RecordedEngineState e;
        e.boost = float(TurboShotOf(turboFit_[car], boost).volume > 0 && !(release && ((gearRelease_[car] & 0x7F) || lifted)) ? boost : 0);
        e.rpm = body.engineRpm;
        e.throttle = cut || shut ? 0 : std::clamp(body.throttle / 4096.0, 0.0, 1.0);
        e.pitch = sound.doppler / 4096.0;
        e.cockpit = in.focused && in.inCarView && !in.attract;
        int16_t lr[2];
        PanVolume(context_.panTable, lr, sound.masterVolume, ((sound.pan + 0x1000) >> 1) * 0x7F >> 12);
        const float gain = float(context_.masterVolume) / 255.0f / 0x4000 * (player ? gainEnabled_ ? kPlayerBankGainPercent / 100.0f : 1.0f : 0.8f);
        e.left = lr[0] * gain, e.right = lr[1] * gain;
        e.valve = int(car) == shutCar_ ? 0.0f : 1.0f;
        e.cams = !vtec ? 0 : bigCam_[car] ? 1.0f : -1.0f;
        e.engine = stalled_ >> car & 1 ? 0 : levels_.engine / 100.0f, e.blowOff = levels_.blowOff / 100.0f;
        // The limiter only cuts the fuel: the throttle stays open and so the valve stays shut.
        if (computed) computed_.Set(car, {std::max(0.0, e.rpm), shut ? 0 : std::clamp(body.throttle / 4096.0, 0.0, 1.0), !cut, e.pitch, e.left, e.right, e.cockpit, lifted || shut, e.engine, stalled_ >> car & 1 ? 0 : levels_.spool / 100.0f, e.blowOff, e.valve, bigCam_[car] ? 1.0f : 0.0f, ((body.ecuFlags & sim::kEcuHardCut) || (body.launchArmed && body.launchRpm100)) != 0, body.revLimiterActive != 0});
        else engines_.Set(car, e);
    }
    if (!player) return;
    if (const auto& grind = grindSamples_[body.mass >= kBigGearsKg * 4]; std::exchange(ground_, grinding_) != grinding_ && grinding_ && grind && !in.attract)
        PlaySample(context_, *grind, ((sound.pan + 0x1000) >> 1) * 0x7F >> 12, (kGrindVolume * int32_t(sound.masterVolume)) >> 14, int32_t(sound.index) * 6 + 5);
    turboTurn_[car].Step();
    if (ownTurbo && body.blowOffState > 0) {
        if (!computed) PlayTurbo(car, boost);
        else if (diesel_[car] && turboTurn_[car].Free() && TurboShotOf(turboFit_[car], boost).volume > 0) turboTurn_[car].Start(TurboSteps(turboFit_[car].sound)); // computed: only its pops wait for it
    }
    const bool diesel = diesel_[car];
    const bool limited = computed && body.revLimiterActive != 0; // the engine bangs by itself there; the flames still come
    const Pop pop = lastPops_[car] = pops_[car].Step({uint8_t(body.ecuFlags | (body.launchArmed && body.launchRpm100 ? sim::kEcuHardCut : 0)) /* held for the start, every cut bangs */, body.engineRpm, body.throttle, body.revLimiterActive != 0, body.shiftTimer != 0, diesel, diesel && turboTurn_[car].Heard(), carburettorPops_[car], body.flatShift != 0, int(car) == overrunCar_ ? overrun_ : -1});
    if (computed && !diesel && !pop.fuel && pop.sample >= 0 && pop.sample < kExhaustShots) { // out of its own pipes
        if (!limited) computed_.Shoot(car, pop.kind, float(pop.volume) / 0x4000 * (int(car) == shutCar_ ? 0.45f : 1.0f));
        return;
    }
    if (pop.sample < 0 || (pop.fuel ? size_t(pop.sample) >= fuelShots_[car].size() : !loadedPops_[diesel])) return;
    InstSample sample = pop.fuel ? fuelShots_[car][size_t(pop.sample)] : popSamples_[diesel][size_t(pop.sample % loadedPops_[diesel])];
    sample.note = uint8_t(int(sample.note) + pop.tone);
    const int32_t pan = ((sound.pan + 0x1000) >> 1) * 0x7F >> 12;
    const int32_t loud = int(car) == shutCar_ ? pop.volume * 45 / 100 : pop.volume;
    PlaySample(context_, sample, pan, (loud * int32_t(sound.masterVolume)) >> 14, int32_t(sound.index) * 6 + 3);
}

void RaceAudio::PlayFakeValve(size_t car) {
    if (!turboSamples_[kFakeSound] || !turboTurn_[car].Free()) return;
    turboTurn_[car].Start(TurboSteps(kFakeSound));
    const CarSound& sound = cars_[car];
    InstSample sample = *turboSamples_[kFakeSound];
    sample.note = uint8_t(int(sample.note) + kFakeShot.tone);
    const int32_t pan = ((sound.pan + 0x1000) >> 1) * 0x7F >> 12;
    PlaySample(context_, sample, pan, (kFakeShot.volume * int32_t(sound.masterVolume)) >> 14, int32_t(sound.index) * 6 + 4);
}

void RaceAudio::PlayTurbo(size_t car, double pressure) {
    const CarSound& sound = cars_[car];
    const TurboShot shot = TurboShotOf(turboFit_[car], pressure);
    if (engines_.HasRelease(car) || shot.volume <= 0 || !turboSamples_[size_t(turboFit_[car].sound)] || !turboTurn_[car].Free()) return;
    turboTurn_[car].Start(TurboSteps(turboFit_[car].sound));
    InstSample sample = *turboSamples_[size_t(turboFit_[car].sound)];
    sample.note = uint8_t(int(sample.note) + shot.tone);
    const int32_t pan = ((sound.pan + 0x1000) >> 1) * 0x7F >> 12;
    PlaySample(context_, sample, pan, (shot.volume * int32_t(sound.masterVolume)) >> 14, int32_t(sound.index) * 6 + 4);
}

void RaceAudio::StepBench(int rpm, double load, double spool, bool cutting, uint8_t ecuFlags) {
    if (!loaded_ || cars_.empty()) return;
    mixer_.Poll();
    sim::CarBody body;
    std::memset(static_cast<void*>(&body), 0, sizeof body);
    body.engineRpm = int16_t(rpm);
    body.throttle = int16_t(std::lround(std::clamp(load, 0.0, 1.0) * 4096));
    body.revLimiterActive = cutting;
    body.ecuFlags = ecuFlags;
    body.engineVisual0 = uint8_t(std::clamp(rpm / 62, 0, 255));
    body.engineVisual1 = uint8_t(std::clamp(32 + int(96 * load), 0, 255)); // as the governed engine: 32 off the throttle, 128 on it
    body.turboSpoolMax = int16_t(std::lround(std::clamp(spool, 0.0, 1.0) * 6000));
    body.exhaustFlame = uint8_t(std::lround(std::clamp(spool, 0.0, 1.0) * load * 90));
    if (Computed(0) && benchLoad_ >= .9 && load < .9) body.blowOffState = 0x1000;
    CarSoundInputs in;
    in.distanceVolume = 0x3000;
    in.rank = 1, in.focused = true, in.controlClass = 2;
    benchBoost_ = spool / std::max(load, .01);
    Sound(0, in, body);
    benchBoost_.reset();
    if (benchLoad_ >= .9 && load < .9 && !Computed(0)) PlayTurbo(0, spool / std::max(load, .01)); // the end of a pull
    benchLoad_ = load;
}

void RaceAudio::Prime(const sim::RaceSim& race) {
    for (size_t car = 0; car < previousPosition_.size() && car < race.CarCount(); car++) {
        previousPosition_[car] = race.Pose(car).worldPosition;
        primed_[car] = 1;
    }
}

// car + 0x868 as 0x800133F0 writes it: car + 0x85C = the last frame's car + 0x830 (the position WITH the reference offset of
// the CG, (0, 0, car + 0x5A) through the matrix >> 8), then car + 0x868 = the new position from 0x8001336C BEFORE that offset
// is added minus car + 0x85C; so a standing car has the negated offset as its velocity (the start hold's doppler).
void RaceAudio::CarVelocity(const sim::RaceSim& race, size_t car, int32_t out[3]) {
    const sim::CarPose pose = race.Pose(car);
    if (!primed_[car]) { previousPosition_[car] = pose.worldPosition; primed_[car] = 1; } // no Prime: the first frame's own position
    const int32_t cgOffset = race.CarAt(car).body.cgOffset;
    for (size_t i = 0; i < 3; i++) {
        const int32_t unshifted = int32_t(uint32_t(pose.worldPosition[i]) - uint32_t((int32_t(pose.rotation[i][2]) * cgOffset) >> 8));
        out[i] = int32_t(uint32_t(unshifted) - uint32_t(previousPosition_[car][i]));
        previousPosition_[car][i] = pose.worldPosition[i];
    }
}

// 0x800140A4 for one car in a drawn view (camera = the view's camera object): car + 0x80C = car + 0x830 - camera + 0xB8, car
// + 0x804 the distance estimate, car + 0x808 the distance volume.
void RaceAudio::ViewCar(const sim::RaceSim& race, size_t car, const Listener& camera, bool attract) {
    CarView& v = view_[car];
    const sim::CarPose pose = race.Pose(car);
    for (size_t i = 0; i < 3; i++) {
        const int32_t eye = camera.cameraMotion ? camera.cameraPosition[i] : ToFixed16(camera.position[i]);
        v.relative[i] = int32_t(uint32_t(pose.worldPosition[i]) - uint32_t(eye));
    }
    v.volume = DistanceVolume(v.relative, controlClass_[car] < 2, attract, &v.distance);
}

// 0x800146D8 for one car: `view` = what the last drawn frame left in its record (car + 0x80C / + 0x808 / + 0x868), `listener`
// = the camera object of its mix (pan axis, motion, followed car, in-car flags); `rank` = the argument + 1 (car + 0xAA5).
void RaceAudio::MixCar(const sim::RaceSim& race, size_t car, const CarView& view, const Listener& listener, int32_t rank, bool attract) {
    int32_t listenerVelocity[3], listenerDir[3], axisSide[3], axisRight[3];
    for (int i = 0; i < 3; i++) listenerVelocity[i] = ToFixed16(listener.velocity[i]);
    int32_t listenerSpeed = Normalise(listenerVelocity, listenerDir);
    UnitOf(listener.axisSide, axisSide);
    UnitOf(listener.axisRight, axisRight);
    if (listener.cameraMotion) { // camera + 0xFC / + 0xE4 / + 0xEC / + 0xF4 as 0x800146D8 reads them
        listenerSpeed = listener.cameraSpeed;
        for (int i = 0; i < 3; i++) {
            listenerDir[i] = listener.cameraDirection[i];
            axisSide[i] = listener.cameraAxisSide[i];
            axisRight[i] = listener.cameraAxisRight[i];
        }
    }
    CarSoundInputs in;
    in.distanceVolume = view.volume;
    in.muted = false;
    in.rank = rank;
    in.focused = int(car) == listener.focusedCar;
    in.controlClass = controlClass_[car];
    in.attract = attract;
    in.inCarView = listener.inCarView;
    in.inCarViewAlt = listener.inCarViewAlt;
    in.rate = 30;
    int32_t dir[3], carDir[3];
    Normalise(view.relative, dir);
    const int32_t carSpeed = Normalise(view.velocity, carDir);
    in.panSide = Dot(dir, axisSide);
    in.pan = Dot(dir, axisRight);
    in.doppler = DopplerFactor(kSpeedOfSound, listenerSpeed, Dot(dir, listenerDir), carSpeed, Dot(dir, carDir));
    Sound(car, in, race.CarAt(car).body);
}

void RaceAudio::PrimeTwoPlayer(const sim::RaceSim& race, bool split) {
    Prime(race);
    for (CarView& v : view_) v = CarView{};
    lastSplit_ = split;
    twoPlayerPrimed_ = true;
}

void RaceAudio::StepTwoPlayer(const sim::RaceSim& race, const std::array<Listener, 2>& cameras, bool split, bool attract) {
    if (!loaded_) return;
    mixer_.Poll();
    if (!twoPlayerPrimed_) PrimeTwoPlayer(race, split);
    const size_t count = std::min(cars_.size(), race.CarCount());
    // The sound pass (Sim 0x80015DF4): this frame's camera objects, the view values and split flag of the previous frame's draw.
    if (lastSplit_) { // 0x80014ED0: the two players' cars, car i with rank 0 against camera i
        for (size_t car = 0; car < 2 && car < count; car++) MixCar(race, car, view_[car], cameras[car], 1, attract);
    } else { // 0x80014E6C: every car against camera 1, nearest first (the list 0x800140A4 built, ties in car order)
        std::vector<size_t> order(count);
        for (size_t car = 0; car < count; car++) order[car] = car;
        std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return view_[a].distance < view_[b].distance; });
        for (size_t rank = 0; rank < order.size(); rank++) MixCar(race, order[rank], view_[order[rank]], cameras[0], int32_t(rank) + 1, attract);
    }
    // The frame's draw: 0x800133F0 per car, then 0x800140A4 per car and drawn view; split, 0x800297F4 keeps car 0's vector and
    // volume of player 1's view across player 2's (Sim 0x80029888..0x800298DC): car i against camera i.
    for (size_t car = 0; car < count; car++) CarVelocity(race, car, view_[car].velocity);
    for (size_t car = 0; car < count; car++) ViewCar(race, car, cameras[split ? std::min<size_t>(car, 1) : 0], attract);
    if (split && count > 1) { // car 0's distance estimate car + 0x804 is not restored: player 2's pass leaves its own
        const CarView kept = view_[0];
        ViewCar(race, 0, cameras[1], attract);
        const int32_t distance = view_[0].distance;
        view_[0] = kept;
        view_[0].distance = distance;
    }
    lastSplit_ = split;
}

void RaceAudio::StartLight(int32_t stage) {
    if (loaded_ && stage >= 0 && stage < 2) StartLightSound(context_, stage);
}

} // namespace gt2::audio

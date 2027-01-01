// The recorded engines: which car gets which, and what they play through the mixer. argv[1] = the assets folder of the pack.
#include <algorithm>
#include "game/audio/car_sound.h"
#include "game/audio/engine_kits.h"
#include "game/audio/exhaust_pops.h"
#include "game/audio/mixer.h"
#include "game/audio/recorded_engine.h"
#include "game/audio/turbo_sounds.h"
#include "gt2formats/car_info.h"
#include "gt2formats/car_params.h"
#include "gt2formats/gtmode_tables.h"
#include "gt2formats/sound_bank.h"
#include "turbo_fit.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <set>
using namespace gt2;
using namespace gt2::audio;
static void Check(bool ok, const std::string& w) { if (!ok) throw std::runtime_error(w); }
static double Power(const std::vector<float>& x, double hz) { // of one tone
    double c = 0, s = 0;
    for (size_t i = 0; i * 2 < x.size(); i++) { const double a = 6.283185307 * hz * double(i) / kSampleRate; c += x[i * 2] * std::cos(a), s += x[i * 2] * std::sin(a); }
    return std::sqrt(c * c + s * s) / double(x.size() / 2);
}
// The recorded engines' own player: a made-up engine of one recording, a sine of 100 Hz at 3000 rpm.
static std::vector<uint8_t> MadeUpEngine(uint32_t kind) {
    std::vector<uint8_t> f;
    auto put = [&](auto v) { const auto* b = reinterpret_cast<const uint8_t*>(&v); f.insert(f.end(), b, b + sizeof v); };
    constexpr uint32_t kFrames = 2800; // ten turns of 280 samples at 28 kHz
    for (char c : {'A', 'C', 'K', '1'}) put(c);
    const size_t head = f.size() + 8; put(uint32_t(1)), put(uint32_t(1)), put(uint32_t(0)), put(kFrames / 28 * 16);
    put(28000.f), put(1.f), put(uint32_t(0)), put(kFrames);
    put(uint32_t(0)), put(uint32_t(1)), put(uint32_t(1)); // a chase track, one filter, one region
    for (int i = 0; i < 33; i++) put(float(i) / 32);
    put(kind), put(100.f), put(1.f); for (int i = 0; i < 99; i++) put(6.f);
    put(uint32_t(0)), put(3000.f); for (int i = 0; i < 241; i++) put(i * 50 < 6000 ? .25f : 0.f);
    const uint32_t data = uint32_t(f.size()); std::copy_n(reinterpret_cast<const uint8_t*>(&data), 4, f.begin() + std::ptrdiff_t(head));
    for (uint32_t block = 0; block < kFrames / 28; block++) {
        put(uint8_t(0)), put(uint8_t(0));
        for (uint32_t i = 0; i < 14; i++) { auto n = [&](uint32_t k) { return int(std::lround(3 * std::sin(6.283185307 * (block * 28 + i * 2 + k) / 280))) & 15; }; put(uint8_t(n(0) | n(1) << 4)); }
    }
    return f;
}
static void CheckRecordedEngines() {
    const auto file = MadeUpEngine(3); // the peak filter: +6 dB at 100 Hz
    const auto engine = std::make_shared<const RecordedEngine>(ParseRecordedEngine(file));
    auto play = [&](RecordedEngineState s) { RecordedEngines e; e.Add(1, engine); Check(e.Has(1) && !e.Has(0) && !e.Has(2), "which car has one"); e.Set(1, s); std::vector<float> out(kSampleRate * 2, 0.f); e.MixStream(out.data(), kSampleRate); return out; };
    const double full = Power(play({3000, 1, 1, 1, 1, false}), 100), low = Power(play({1500, 1, 1, 1, 1, false}), 50);
    Check(full > .5 * 3 / 8 * .25 * 1.8 && full < .5 * 3 / 8 * .25 * 2.2, "the made-up engine's note and its filter");
    Check(low > full * .4 && Power(play({3000, 1, 1.5, 1, 1, false}), 150) > full * .4, "it follows the engine speed and the doppler");
    Check(std::abs(Power(play({3000, .5, 1, 1, 1, false}), 100) / full - .5) < .02, "it follows the throttle");
    const auto muffled = [&](double rpm) { RecordedEngineState s{rpm, 1, 1, 1, 1, false}; s.valve = 0; return play(s); };
    Check(std::abs(Power(muffled(3000), 100) / full - .54) < .03, "the exhaust's valve closed");
    for (float x : play({3000, 0, 1, 1, 1, false})) Check(x == 0, "off the throttle");
    for (float x : play({7000, 1, 1, 1, 1, false})) Check(x == 0, "outside its range");
    for (float x : play({3000, 1, 1, 1, 1, true})) Check(x == 0, "the other view");
    { // a blow-off of two goes, 100 samples each: at 0.9 and at 0.5 of the boost
        std::vector<uint8_t> f; auto put = [&](auto v) { const auto* b = reinterpret_cast<const uint8_t*>(&v); f.insert(f.end(), b, b + sizeof v); };
        for (char c : {'A', 'C', 'B', '1'}) put(c);
        put(uint32_t(2)), put(uint32_t(16 + 2 * 24)), put(uint32_t(64));
        for (float below : {.9f, .5f}) put(below), put(1.f), put(48000.f), put(1.f), put(uint32_t(0)), put(uint32_t(100));
        for (int block = 0; block < 4; block++) { put(uint8_t(0)), put(uint8_t(0)); for (int i = 0; i < 14; i++) put(uint8_t(0x44)); }
        const auto release = std::make_shared<const RecordedRelease>(ParseRecordedRelease(f));
        auto goes = [&](std::vector<float> boost) { // how many are heard; a step is 1/30 s
            RecordedEngines e; e.AddRelease(0, release, 1, 1); Check(e.HasRelease(0) && !e.Has(0) && !e.HasRelease(1), "a blow-off without a recorded engine");
            int n = 0; bool on = false;
            for (float b : boost) { RecordedEngineState s; s.left = s.right = 1, s.boost = b; e.Set(0, s); std::vector<float> out(kSampleRate / 30 * 2, 0.f); e.MixStream(out.data(), kSampleRate / 30); for (float x : out) { if (std::abs(x) > .01f && !on) n++; on = std::abs(x) > .01f; } }
            return n;
        };
        std::vector<float> up(30, 1.f), full = up, brief = up, half(30, .7f), sag = up;
        full.insert(full.end(), 30, 0.f), half.insert(half.end(), 30, 0.f);
        brief.insert(brief.end(), {.1f, 1.f}); brief.insert(brief.end(), 20, 1.f);
        for (int i = 0; i < 60; i++) sag.push_back(1.f - .005f * float(i));
        Check(goes(up) == 0 && goes(full) == 2 && goes(brief) == 1 && goes(half) == 1 && goes(sag) == 0, "which goes are heard");
        int cut = 0; for (size_t n = 0; n < f.size(); n++) try { ParseRecordedRelease(std::span(f).first(n)); } catch (const std::runtime_error&) { cut++; }
        Check(size_t(cut) == f.size(), "a cut blow-off file is refused");
        dyno::Parts p; p.factoryTurbo = true; p.boostCap10 = 7; const dyno::Map m; const auto stock = TurboReleaseOf(TurboFitOf(p, m)); p.turboStage = 3; const auto big = TurboReleaseOf(TurboFitOf(p, m)); p.diesel = true;
        Check(stock.file && big.file && std::string(stock.file) != big.file && stock.gain < big.gain && !TurboReleaseOf(TurboFitOf(p, m)).file && !TurboReleaseOf({}).file, "whose blow-off");
        if (std::getenv("GT2_ENGINE_SOUNDS")) for (const char* name : {"bov-supra", "bov-r34"}) {
            std::ifstream in(RecordedEngineFolder() / (std::string(name) + ".ack"), std::ios::binary); if (!in) { std::printf("%s is computed\n", name); continue; }
            Check(ParseRecordedRelease(std::vector<uint8_t>{std::istreambuf_iterator<char>(in), {}}).shots.size() >= 5, name);
        }
    }
    int refused = 0;
    for (size_t n = 0; n < file.size(); n += 7) try { ParseRecordedEngine(std::span(file).first(n)); } catch (const std::runtime_error&) { refused++; }
    Check(size_t(refused) == (file.size() + 6) / 7, "a cut file is refused");
    std::set<std::string> names; for (int k = 0; k < kEngineKits; k++) names.insert(EngineKitName(EngineKit(k)));
    Check(names.size() == size_t(kEngineKits) && !names.contains(""), "the files' names");
    if (!std::getenv("GT2_ENGINE_SOUNDS")) { std::puts("no GT2_ENGINE_SOUNDS: the files themselves not checked"); return; }
    for (const auto& name : names) {
        std::ifstream in(RecordedEngineFolder() / (name + ".ack"), std::ios::binary); if (!in) { std::printf("%s is computed\n", name.c_str()); continue; }
        const auto kit = std::make_shared<const RecordedEngine>(ParseRecordedEngine(std::vector<uint8_t>{std::istreambuf_iterator<char>(in), {}}));
        for (bool cockpit : {false, true}) {
            RecordedEngines e; e.Add(0, kit); float peak = 0;
            for (int rpm = 1000; rpm < 4500; rpm += 10) { e.Set(0, {double(rpm), 1, 1, 1, 1, cockpit}); std::vector<float> out(735 * 2, 0.f); e.MixStream(out.data(), 735); float now = 0; for (float x : out) { Check(std::isfinite(x), name + ": not a number"); now = std::max(now, std::abs(x)); } peak = std::max(peak, now); Check(now > .003f, name + ": silent at " + std::to_string(rpm)); }
            Check(peak > .05f && peak <= .81f, name + ": how loud");
        }
    }
    std::printf("%zu engine files play\n", names.size());
}
int main(int argc, char** argv) { try {
    CheckRecordedEngines();
    size_t most = 0; std::vector<size_t> exhausts;
    for (int k = 0; k < kEngineKits; k++) {
        const EngineKitData data = EngineKitDataOf(EngineKit(k));
        if (data.engine.empty()) continue; // no recordings in this version
        for (const auto file : {data.engine, data.exhaust}) {
            EngineBank b = ParseEngineBank(file);
            Check(file.size() <= 262144 && b.layers.size() >= 5 && b.data.size() % 16 == 0 && (b.data[b.data.size() - 15] & 1), "a bank");
            if (file.data() == data.exhaust.data()) exhausts.push_back(file.size()); else most = std::max(most, file.size()); // a race loads one engine, the player's, and any of the exhausts
            int last = 0;
            for (auto& l : b.layers) {
                Check(l.rpmPitch > last && l.pitch > 1000 && l.pitch <= 16384, "a layer"); last = l.rpmPitch;
                Mixer m; Check(m.UploadExtended(kSampleRamSize, b.data), "upload");
                VoiceRequest q; q.volumeLeft = q.volumeRight = 0x3FFF; q.pitch = uint16_t((l.pitch * 48000 + kSampleRate / 2) / kSampleRate); q.extendedAddress = kSampleRamSize + l.sampleAddress; q.adsr1 = 0xF, q.adsr2 = 3;
                m.Play(nullptr, q);
                std::vector<float> out(kSampleRate * 4 * 2, 0.f); m.Mix(out.data(), kSampleRate * 4);
                double peak = 0, late = 0; for (size_t i = 0; i < out.size(); i++) { peak = std::max(peak, double(std::abs(out[i]))); if (i > out.size() * 3 / 4) late = std::max(late, double(std::abs(out[i]))); }
                Check(late > peak * .5 && peak > .1, "a layer does not loop");
                // Its firing note is where the layer says it is: three times a turn in a six, twice in a four and with two rotors.
                const double order = (k >= int(EngineKit::kAe86) && k <= int(EngineKit::kB16)) || (k >= int(EngineKit::kTdi) && k != int(EngineKit::kB58) && k != int(EngineKit::kM54Turbo)) ? 2 : 3, base = l.rpmPitch / 60. * order;
                double at = 0, best = 0; for (double f = .97; f <= 1.0301; f += .002) { const double p = Power(out, base * f); if (p > best) best = p, at = f; }
                std::printf("kit %d, %d rpm: firing note at %.3f\n", k, l.rpmPitch, at);
            }
        }
        if (!data.whine.empty()) {
            Check(data.whine.size() % 16 == 0 && data.whine[data.whine.size() - 15] == 3, "the whine's loop");
            Mixer m; Check(m.Upload(0x1000, data.whine), "whine upload"); const auto s = PopSample(0x1000); VoiceRequest q; q.volumeLeft = q.volumeRight = 0x3FFF, q.pitch = 0xB50, q.address = s.address, q.adsr1 = s.adsr1, q.adsr2 = s.adsr2; m.Play(nullptr, q);
            std::vector<float> out(kSampleRate * 4 * 2, 0.f); m.Mix(out.data(), kSampleRate * 4); Check(m.ActiveVoices() == 1, "the whine ends");
        }
    }
    size_t all = 0; for (size_t n : exhausts) all += n;
    Check(all + 2 * most < 4 * 1024 * 1024, "all the kits take more than half of the extended memory");
    auto kit = [](const char* id, bool turbo) { return EngineKitOf(PackCarId(id), turbo); };
    Check(kit("t2ssn", true) == EngineKit::kJz && kit("tchsn", false) == EngineKit::kNone && kit("tchsn", true) == EngineKit::kJz && kit("tsgtn", true) == EngineKit::kNone, "the JZ cars");
    Check(kit("n24nn", true) != EngineKit::kJz && kit("n2gkr", true) == EngineKit::kRb, "the RB cars");
    Check(kit("zbe8n", false) == EngineKit::kBmw && kit("zbe8n", true) == EngineKit::kB58 && kit("zbc3n", false) == EngineKit::kM54 && kit("zbc3n", true) == EngineKit::kM54Turbo && kit("zbddn", true) == EngineKit::kDiesel && kit("zbcdn", true) == EngineKit::kDiesel && kit("zbcdr", true) == EngineKit::kDiesel && kit("zbdbn", true) == EngineKit::kTdi && kit("zpa6n", false) == EngineKit::kXud && kit("zpa6n", true) == EngineKit::kXud && kit("z0362", false) == EngineKit::kEvo2 && kit("z0575", false) == EngineKit::kEvo2 && kit("a28rn", true) == EngineKit::kRotary && kit("acoen", true) == EngineKit::kNone && kit("z0296", false) == EngineKit::kNone, "BMW sixes, the diesels their own, two rotors");
    Check(kit("zto2n", false) == EngineKit::kAe86 && kit("zsu1n", true) == EngineKit::kBoxer && kit("sipwn", true) == EngineKit::kBoxer && kit("hcvon", false) == EngineKit::kB16 && kit("zhc3n", false) == EngineKit::kNone, "AE86, Honda");
    if (argc > 1) { // every car of the pack as it is sold, and with the biggest turbo there is for it
        std::ifstream f(std::string(argv[1]) + "/carparam/usa_gtmode_data.dat.gz", std::ios::binary);
        const CarParamTables t(std::vector<uint8_t>{std::istreambuf_iterator<char>(f), {}});
        int sold[kEngineKits + 1] = {}, tuned[kEngineKits + 1] = {}, cars = 0;
        std::set<uint32_t> seen;
        for (uint32_t i = 0; i < t.RowCount(kTableEngine); i++) {
            const uint32_t id = t.RowAs<EngineRow>(kTableEngine, i).carId;
            if (!seen.insert(id).second) continue;
            auto c = CatalogueCarConfig(t, id); if (!c) continue;
            cars++;
            const EngineKit now = gt2game::EngineKitOf(t, *c); sold[int(now) + 1]++;
            if (now != EngineKit::kTdi && now != EngineKit::kXud) Check((now == EngineKit::kJz || now == EngineKit::kRb || now == EngineKit::kBoxer || now == EngineKit::kDiesel || now == EngineKit::kRotary || now == EngineKit::kB58 || now == EngineKit::kTjet || now == EngineKit::kM54Turbo) == (now != EngineKit::kNone && DynoPartsOf(t, *c).Turbo()), "a turbo engine's sound without a turbo");
            for (uint32_t k = 0; k < t.RowCount(kTableTurboKit); k++) if (const auto& r = t.RowAs<TurboKitRow>(kTableTurboKit, k); r.carId == id && r.stage) c->turboKit = uint16_t(k);
            const EngineKit then = gt2game::EngineKitOf(t, *c); tuned[int(then) + 1]++;
            Check((then != EngineKit::kBmw && then != EngineKit::kM54) || !DynoPartsOf(t, *c).Turbo(), "a BMW with a turbo sounds as without one");
        }
        { // what a turbo sounds like as it builds up, by its size
            auto spool = [&](const char* id, int stage) {
                auto c = CatalogueCarConfig(t, PackCarId(id)); Check(bool(c), id);
                for (uint32_t k = 0; stage && k < t.RowCount(kTableTurboKit); k++) if (const auto& r = t.RowAs<TurboKitRow>(kTableTurboKit, k); r.carId == PackCarId(id) && r.stage == stage) c->turboKit = uint16_t(k);
                return gt2game::TurboFitOf(t, *c).spool;
            };
            Check(spool("zfp1n", 0) == TurboFit::kSmall && spool("zfp1n", 1) == TurboFit::kSmall && spool("zfp1n", 2) == TurboFit::kAsItWas && spool("zfp1n", 3) == TurboFit::kBig, "the Punto's turbo");
            Check(spool("zbc3n", 0) == TurboFit::kAsItWas && spool("zbc3n", 1) == TurboFit::kAsItWas && spool("zbc3n", 3) == TurboFit::kBig && spool("t2ssn", 0) == TurboFit::kAsItWas && spool("zbcdn", 3) == TurboFit::kAsItWas, "a big engine's, a diesel's");
            const auto small = TurboSpoolOf(TurboFit::kSmall), big = TurboSpoolOf(TurboFit::kBig);
            if (!small.data.empty()) Check(TurboSpoolOf(TurboFit::kAsItWas).data.empty() && small.data.size() % 16 == 0 && big.data.size() % 16 == 0 && small.data[small.data.size() - 15] == 3 && big.data[big.data.size() - 15] == 3 && big.data.size() < 40000, "their loops");
            if (!small.data.empty()) Check(big.percent < small.percent, "a rush covers the engine");
        }
        std::printf("%d cars. As sold: %d 2JZ, %d RB26, %d BMW, %d AE86, %d Subaru, %d B16, %d diesel, %d M54, %d TDI, %d rotary, %d old diesel, %d Evo II, %d B58, %d street AE86, %d T-Jet, %d Polonez, %d Fiat 126p; with a turbo: %d, %d, %d, %d, B58 %d, M54 %d\n", cars, sold[1], sold[2], sold[3], sold[4], sold[5], sold[6], sold[7], sold[8], sold[9], sold[10], sold[11], sold[12], sold[13], sold[14], sold[15], sold[16], sold[17], tuned[1], tuned[2], tuned[3], tuned[4], tuned[13], tuned[18]);
        Check(sold[1] == 24 && sold[2] == 86 && sold[3] == 15 && sold[4] == 8 && sold[5] == 61 && sold[6] == 25 && sold[7] == 3 && sold[8] == 6 && sold[9] == 13 && sold[10] == 40 && sold[11] == 6 && sold[12] == 3 /* the M3 E30 counted */ && sold[13] == 2 /* the M140i and the M135i */ && sold[14] == 1 /* Tsuchiya's AE86 */ && sold[15] == 1 /* the Punto Evo */ && sold[16] == 4 && sold[17] == 2 && tuned[1] == 33 /* two more Toyotas with a 2JZ since the second round of real parts, the four Supras without a turbo can have a turbo since v111 */ && tuned[2] == 91 && tuned[13] == 17 /* two M3s with a turbo since v116, six M52 cars since v117 */ && tuned[18] == 6 /* the Z4 since v117 */, "how many cars");
    }
    std::puts("engine kit checks passed");
} catch (const std::exception& e) { std::cerr << "FAILED: " << e.what() << "\n"; return 1; } }

#pragma once
// A computed engine sound: no recordings. Every cylinder breathes through its valves into a network of pipes (runners, collectors,
// catalysts, silencer, tailpipe), in which the pressure waves travel, reflect and steepen; what leaves the tailpipe, the intake and
// the block is the sound. Written from scratch for this mod, without anybody's recordings or code: everything is a
// formula or a dimension of the engine. The dimensions of the pipes are plausible ones, not the makers' own.
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "game/audio/exhaust_valve.h"

namespace gt2::audio::computed {

constexpr double kRate = 44100;

struct Pipe { // metres, cm2, m/s
    double length = 0.4, area = 11, speed = 540;
};
struct Valve { // how the boost leaves when the throttle shuts
    double seconds = 0.13;
    float high = 3900, low = 1300;                             // Hz, from full pressure to none
    float sharp = 0.55f, air = 0.35f, sing = 0, thud = 0;      // the smaller `sharp`, the narrower its note
    float gulps = 0, after = 0, bounce = 0, wild = 0, dull = 0, owl = 0; // gulps a second: stu-tu-tu; after = the part let out before them; bounce = each comes back once; wild = how unlike each other they are; dull = Hz, what the pipework lets out; owl = a diesel's, which has no valve: the air rustles back through the wheel and flutters `gulps` times a second while its whistle sinks
};
// A rev limiter: seconds without a spark and with it, each and up to so much more; the bangs that follow, none of them at size 0.
struct Limiter {
    double dead, deadMore, lit, litMore;
    float size = 0, length = 0, sharp = 0, more = 0;
    float hushDead = 1, hushLit = 1; // the engine beneath
    float left = 0, glide = 1;       // how much still burns while it cuts, and how fast each firing gets there
    bool cracks = true;              // the first charge that burns again lights the exhaust
};

struct Description {
    bool tunedEcu = false; // not the maker's limiter, which is a soft one
    bool rbCut = false;    // a tuned one bangs without a hard cut
    int cylinders = 6;
    double bore = 84, stroke = 89.6, compression = 10.2;       // mm
    std::vector<double> firing;                                // each cylinder's firing point, degrees 0..720
    std::vector<int> bank;                                     // each cylinder's collector (0 or 1)
    std::vector<double> runner;                                // each cylinder's runner, metres
    double runnerArea = 11, exhaustValve = 7.0, intakeValve = 8.5; // cm2
    double exhaustOpens = 130, exhaustCloses = 372, intakeOpens = 348, intakeCloses = 588; // degrees after the firing point
    Pipe front[2], rear[2], middle, tail;                      // collector -> catalyst -> the two banks' meeting -> silencer -> tail
    double catalyst = 0.82;                                    // what passes a catalyst
    double chamberArea = 230, chamberA = 0.30, chamberB = 0.21, wool = 0.4, silencerHz = 1100, toneHz = 400, edge = 0.10; // silencer: two chambers, how much they absorb; edge = what is left above toneHz
    double resonatorHz = 0, resonator = 0.5;                   // a side chamber tuned to the pipes' own howl (0 = none), and what it leaves of it
    double intakeRunner = 0.38, plenum = 0.42, snorkel = 0.55; // metres
    double exhaustLevel = 1, intakeLevel = 1, blockLevel = 1, noise = 1, steepen = 1;
    double rough = 0.05;                                       // how much two firings of a cylinder differ
    double uneven = 0.06;                                      // how much its cylinders differ from each other, always the same way
    double coasting = 0.35;                                    // how much quieter it is off the throttle than its pipes say
    double loudness = 1;                                       // against the other cars
    bool diesel = false;
    double overrun = 0;                                        // carburettors go on giving fuel off the throttle: how much of it still burns, now in this cylinder, now in that
    double boost = 0, spool = 3000, lag = 0.3;                 // bar (0 = no turbo), rpm of full boost, seconds
    double whistleHz = 7000, whistle = 1, rush = 0.3, blowOff = 1;
    Valve valve;
    double idle = 700, limit = 6500;
    int vtec = 0;                                              // rpm of the change to the big cams, 0 = one profile
    uint32_t seed = 1;
};

class Engine {
public:
    explicit Engine(const Description& d);
    // Every engine as loud as the recorded ones: found by running it for a moment, without a listener.
    void Level();
    double pitch = 1;    // the doppler
    bool lifted = false; // the foot has just left the pedal
    bool hardCut = false; // a tuner's limiter, which leaves the fuel on: the exhaust bangs
    bool limited = false; // no fuel because of the rev limiter, not a fault
    float cockpit = 0;   // 0 outside .. 1 inside: more intake, a duller exhaust
    float engineLevel = 1, spoolLevel = 1, blowOffLevel = 1; // the volumes the player has set
    float bigCam = 0;    // a VTEC engine: 0 on the small cams .. 1 on the big ones
    float valve = 1;     // of the exhaust: 0 closed .. 1 open; the silencer behind it is ExhaustValve
    // rpm and throttle at the end of the block; fuel = false on the limiter.
    void Render(double rpm, double throttle, bool fuel, float* mono, size_t frames);
    // Fuel that goes off in the exhaust by the ECU's will (exhaust_pops.h): kind 0 a crackle .. 2 a bang; volume 0..1.
    void Shoot(int kind, float volume);
    std::vector<float> fire[2]; // pressure of fuel that goes off in the exhaust, by sample from now on: where the runners meet, and behind the silencer
    size_t fireAt = 0;
    float exhaust = 0, intake = 0, block = 0, turbo = 0; // the last sample's parts, for tuning

private:
    struct Line { // one direction of a pipe
        std::vector<float> data;
        uint32_t at = 0, mask = 0;
        float delay = 1, bend = 0, last = 0;
        void Set(double seconds, double steepen);
        void Write(float v) { data[at & mask] = v; at++; }
        float Read() {
            float d = delay * (1 - bend * last); // a high pressure travels faster: the front of the wave steepens
            if (d < 1) d = 1;
            const uint32_t n = uint32_t(d);
            const float u = d - float(n), a = data[(at - n) & mask], b = data[(at - n - 1) & mask];
            last = a + (b - a) * u;
            if (last > 0.8f) last = 0.8f;
            if (last < -0.6f) last = -0.6f;
            return a + (b - a) * u;
        }
    };
    struct Tube {
        Line forth, back;
        float admittance = 1, loss = 0, z1 = 0, z2 = 0, pass = 1;
        float in = 0, out = 0; // the waves arriving at the near end and at the far end
        void Set(const Pipe& p, double lossHz, double pass, double steepen);
        void Arrive() {
            z1 += loss * (forth.Read() * pass - z1), z2 += loss * (back.Read() * pass - z2);
            out = z1, in = z2;
        }
    };
    struct Cylinder {
        double phase = 0;
        float pressure = 1, trapped = 1, burn = 1, wear = 1, noise = 0;
        bool closed = false;
        float intakeWave = 0;
    };
    struct Mode {
        float a1 = 0, a2 = 0, gain = 0, y1 = 0, y2 = 0;
    };
    float Random() { // -1..1
        seed_ ^= seed_ << 13, seed_ ^= seed_ >> 17, seed_ ^= seed_ << 5;
        return float(int32_t(seed_)) * 4.6566129e-10f;
    }
    float Volume(double angle) const; // cm3
    float LevelNow() const;
    void Charge(double rpm, float throttle, bool fuel);
    Limiter limiter_{};
    float spark_ = 1;
    bool Spark(double rpm);
    float Bangs();
    void Sample(double rpm, float throttle, bool fuel, float& out);

    Description d_;
    uint32_t seed_;
    std::vector<Cylinder> cylinders_;
    std::vector<Tube> runners_, intakes_;
    Tube front_[2], rear_[2], middle_, chamberA_, chamberB_, tail_, snorkel_;
    std::array<float, 721> volume_{}, exhaustLift_{}, intakeLift_{};
    std::array<float, 721> exhaustSmall_{}, intakeSmall_{}; // of the small cams
    std::array<Mode, 9> modes_;
    int limiting_ = 0, sparks_ = 0; // samples the rev limiter goes on for; firings until it changes its mind
    bool dead_ = false;
    struct Bang { float wait = 0, size = 0, age = 0, length = 1, crack = 0; bool pipe = false; };
    std::array<Bang, 24> bangs_{}; // times in samples
    size_t nextBang_ = 0;
    float bangLow_ = 0, bangMid_ = 0, bangPipe_ = 0, bangWall_ = 0, levelNow_ = 1, hush_ = 1;
    float crack_ = 0, crackRise_ = 0, crackRough_ = 0; // unburnt fuel going off in the pipe
    double phase_ = 0, rpm_ = 0, throttle_ = 0, wander_ = 0;
    float manifold_ = 0.4f, plenumWave_ = 0, tailZ_ = 0, tailU_ = 0, snorkelZ_ = 0, snorkelU_ = 0, warm_ = 0, cut_ = 0;
    float hiss_ = 0, hiss2_ = 0, hp_ = 0, hpIn_ = 0, air_ = 0, flap_ = 0, knock_ = 0, toneA_ = 0, toneB_ = 0, toneC_ = 0, toneK_ = 1, wall_ = 0;
    static constexpr size_t kLevels = 4;
    float sideLow_ = 0, sideMid_ = 0; // the resonator
    float smallShare_ = 1;            // makes the small cams the quieter ones in every engine
    float smallLow_ = 0;              // the low half of a VTEC engine's exhaust
    std::array<float, kLevels> levels_ = {1, 1, 1, 1};
    float turboShare_ = 1;
    double whistle_ = 0, surge_ = 0, chirp_ = 0, thud_ = 0;
    float spin_ = 0, boost_ = 0, release_ = 0, held_ = 0, gulp_ = 0, drift_ = 0, beat_ = 1, strong_ = 1, dullA_ = 0, dullB_ = 0;
    float rushLow_ = 0, rushMid_ = 0, blowLow_ = 0, blowMid_ = 0, airLow_ = 0, airMid_ = 0;
    bool shut_ = true;
    std::vector<float> yard_;
    uint32_t yardAt_ = 0;
    ExhaustValve muffler_;
    float mufflerCut_ = 1;
};

Description BmwM54();
Description SubaruBoxer();
Description FourInLine();
Description RallyFour();
Description NissanSr20();
Description ToyotaJz(), NissanRb(), Toyota4a(), HondaB16(), Mercedes16v(), Mazda13b(), AlfaV6();
Description CrossplaneV8();
Description BmwM54SmallTurbo();
Description BmwM54BigTurbo();
Description Tdi19();
Description BmwM57();
Valve Breath();
Valve Long();
Valve Singing();
Valve Flutter();
Valve Owl(int size); // of a diesel's turbo, 0..2
Valve SingingFlutter(), Surge(), BreathThenSurge(), RallySurge();

// What the game knows about a car's engine.
struct Car {
    std::string layout;          // as the tables name it: I6, L4, V8, Boxer4, Rotor2...; empty or - = unknown
    int cc = 0;                  // 0 = unknown
    int idle = 800, limit = 7000;
    bool diesel = false, racing = false;
    bool tunedEcu = false;       // an aftermarket computer, or the maker's with another map
    int exhaustStage = 0;        // 0..3 of the bought silencers
    bool sr20 = false;           // Nissan's SR20
    enum Own { kNone, kJz, kRb, k4a, kB16, kEvo2, k13b, kAlfaV6 } own = kNone; // famous engines with a voice of their own
    bool ownM54 = false;         // BMW's M54: its own manifolds
    int carburettors = 0;        // how readily it pops (exhaust_pops.h, CarburettorPops::strength), 0 = none
    bool twoValve = false;       // an old engine with two valves a cylinder: it rumbles
    int vtec = 0;                // rpm at which its cams change over, 0 = never
    double howlHz = 0;           // where this model's pipes would howl: a resonator takes it out; 0 = nowhere
    double boost = 0;            // bar; 0 = no turbo
    enum Turbo { kFactory, kSport, kRace, kFlutter, kRacingCar } turbo = kFactory;
    bool smallTurbo = false, bigTurbo = false;
    bool breathThenSurge = false; // its tuned turbos let go of a long breath before they surge
    bool player = true;          // the others' turbos are not heard
    uint32_t seed = 1;           // no two models have quite the same pipes
};
Description DescriptionOf(const Car& car);

// What fuel sounds like that the carburettors gave and the cylinders did not burn, through this engine's own pipes; 44100 Hz, peak 1.
constexpr int kMutters = 4, kThuds = 3, kSpits = 3;
constexpr int kFuelShots = kMutters + kThuds + 1 + kSpits; // softest first: several small ones in a row, single ones, a bang, then the coughs through the intake
std::vector<std::vector<float>> FuelShots(const Description& d);

} // namespace gt2::audio::computed

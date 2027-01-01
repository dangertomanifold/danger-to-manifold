#include "game/audio/computed_engine.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace gt2::audio::computed {
namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr float kGamma = 1.33f;
constexpr std::array<double, 4> kLevelAt = {0.4, 0.6, 0.8, 0.95}; // Level(): parts of the rev limit, at full throttle
constexpr float kCrack = 0.8f; // bar, a limiter's bang in the pipe
constexpr float kPopPipe = 0.10f; // bar, of the ECU's shots
constexpr double kTurboLevel = 53; // the M54's own multiplier
constexpr std::array<double, 4> kLoudness = {0.114, 0.156, 0.194, 0.22}; // beside the exhaust's pops as loud as the recorded engines

// p[bar] of a wave = kWave * flow[cm3 per sample] / area[cm2]: density * speed of the hot gas, in these units.
constexpr float kWave = float(0.45 * 540 * (kRate / 100) / 1e5);
// cm3 per sample through a valve of `area`: it chokes at about the speed of sound, and the wave it starts in its pipe pushes back.
float Flow(float area, float dp, float upstream, float pushBack) {
    const float s = dp / (upstream + 0.05f);
    constexpr float kFastest = float(560 * 100 / kRate);
    const float conductance = area * kFastest / (upstream + 0.05f) / std::sqrt(0.12f + s * s);
    return conductance * dp / (1 + pushBack * conductance);
}
} // namespace

void Engine::Line::Set(double seconds, double steepen) {
    delay = float(std::max(1.0, seconds * kRate));
    uint32_t n = 16;
    while (n < uint32_t(delay * 1.7f) + 8) n *= 2;
    data.assign(n, 0.0f), mask = n - 1, at = n;
    bend = float(0.86 * steepen); // (gamma + 1) / (2 gamma), pressure in bar
}

void Engine::Tube::Set(const Pipe& p, double lossHz, double through, double steepen) {
    forth.Set(p.length / p.speed, steepen), back.Set(p.length / p.speed, steepen);
    admittance = float(p.area), pass = float(through), loss = float(1 - std::exp(-2 * kPi * lossHz / kRate));
}

Engine::Engine(const Description& d) : d_(d), seed_(d.seed * 2654435761u | 1) {
    const double area = kPi * d.bore * d.bore / 400, crank = d.stroke / 20, rod = crank * 3.1; // cm
    const double swept = area * crank * 2, clearance = swept / (d.compression - 1);
    const auto lift = [](double a, double from, double to) {
        if (a <= from || a >= to) return 0.0;
        const double x = std::sin(kPi * (a - from) / (to - from));
        return std::min(1.0, 1.25 * std::pow(x, 1.4));
    };
    for (int i = 0; i <= 720; i++) {
        const double a = i * kPi / 180, s = std::sin(a) * crank;
        volume_[size_t(i)] = float(clearance + area * (crank + rod - crank * std::cos(a) - std::sqrt(rod * rod - s * s)));
        exhaustLift_[size_t(i)] = float(d.exhaustValve * lift(i, d.exhaustOpens, d.exhaustCloses));
        intakeLift_[size_t(i)] = float(d.intakeValve * lift(i, d.intakeOpens, d.intakeCloses));
        if (d.vtec) exhaustSmall_[size_t(i)] = float(.72 * d.exhaustValve * lift(i, d.exhaustOpens + 8, d.exhaustCloses - 8)), intakeSmall_[size_t(i)] = float(.72 * d.intakeValve * lift(i, d.intakeOpens + 8, d.intakeCloses - 12)); // short and low for the street
    }
    for (int i = 0; i < d.cylinders; i++) {
        Cylinder c;
        c.phase = 720 - d.firing[size_t(i)];
        c.wear = 1 + float(d.uneven) * Random(); // no two cylinders are quite alike
        cylinders_.push_back(c);
        Tube t;
        t.Set({d.runner[size_t(i)], d.runnerArea, 560}, 6000, 0.95, d.steepen);
        runners_.push_back(t);
        t.Set({d.intakeRunner * (1 + 0.02 * Random()), 13, 345}, 7000, 0.98, 0);
        intakes_.push_back(t);
    }
    for (int b = 0; b < 2; b++) front_[b].Set(d.front[b], 4500, d.catalyst, d.steepen), rear_[b].Set(d.rear[b], 4000, 0.88, d.steepen * .7);
    middle_.Set(d.middle, 4000, 0.88, d.steepen * .5);
    chamberA_.Set({d.chamberA, d.chamberArea, 430}, d.silencerHz, 1 - d.wool, 0);
    chamberB_.Set({d.chamberB, d.chamberArea, 420}, d.silencerHz, 1 - d.wool, 0);
    tail_.Set(d.tail, 6000, 0.9, 0);
    snorkel_.Set({d.snorkel, 38, 343}, 5000, 0.95, 0);
    const double hz[9] = {430, 760, 1130, 1580, 2150, 2870, 3700, 4900, 6400}, ring[9] = {.010, .008, .006, .005, .004, .0032, .0026, .002, .0016};
    for (size_t i = 0; i < modes_.size(); i++) {
        const double r = std::exp(-1 / (ring[i] * kRate)), w = 2 * kPi * hz[i] * (1 + .04 * Random()) / kRate;
        modes_[i].a1 = float(2 * r * std::cos(w)), modes_[i].a2 = float(-r * r), modes_[i].gain = float(std::sin(w) * (i & 1 ? -1 : 1));
    }
    yard_.assign(4096, 0.0f);
    toneK_ = float(1 - std::exp(-2 * kPi * d.toneHz / kRate));
}

float Engine::Volume(double angle) const {
    const int i = int(angle);
    return volume_[size_t(i)] + (volume_[size_t(i) + 1] - volume_[size_t(i)]) * float(angle - i);
}

// As it leaves the factory: the fuel is cut back, slowly and softly, and nothing bangs. Then the computers that came later: a tuned one, the
// one of an RB, and the hard cut set on the dyno.
static constexpr Limiter kFactory{.085, .050, .090, .060, 0, 0, 0, 0, .50f, 1, .08f, .34f, false}, kTuned{.020, .022, .012, .022}, kHard{.034, .030, .012, .016, 1.9f, .0032f, 2.4f, 2, .16f, .75f}, kRbCut{.050, .036, .026, .024, 2.9f, .0038f, 1.9f, 2, .24f, 1.3f};

// The rev limiter of a petrol engine takes the spark away for a few firings and gives it back, many times a second and never twice
// alike: brrrap. The first charge that burns again lights what the dead ones have left in the exhaust.
bool Engine::Spark(double rpm) {
    if (sparks_-- <= 0) {
        dead_ = !dead_;
        const Limiter& cut = limiter_;
        const double seconds = (dead_ ? cut.dead : cut.lit) + (dead_ ? cut.deadMore : cut.litMore) * std::abs(Random());
        sparks_ = std::max(1, int(std::lround(seconds * rpm / 120 * double(cylinders_.size())))) - 1;
        if (!dead_ && cut.cracks && cut.size == 0) crack_ = 0.25f + 0.75f * std::abs(Random()), crackRise_ = 1;
        if (!dead_ && cut.size > 0) { // all the fuel that went through unburnt goes off, in more than one place
            float at = 0, size = cut.size * (0.62f + 0.38f * std::abs(Random()));
            const int n = 1 + int(cut.more * std::abs(Random()) + 0.5f);
            for (int k = 0; k < n; k++) {
                bangs_[nextBang_++ % bangs_.size()] = {at * float(kRate), size * (Random() < 0 ? -1.0f : 1.0f), 0, cut.length * (0.8f + 0.5f * std::abs(Random())) * float(kRate), cut.sharp};
                at += 0.004f + 0.009f * std::abs(Random()), size *= 0.45f + 0.35f * std::abs(Random());
            }
        }
    }
    spark_ += limiter_.glide * ((dead_ ? limiter_.left : 1.0f) - spark_);
    return spark_ > 0.001f;
}

// No two alike, and never one even burst of noise: that is a snare drum. A few cracks of a millisecond or two, wide and close by
// turns, any of them the loudest; what rumbles after them is the car's own pipes.
void Engine::Shoot(int kind, float volume) {
    static constexpr float kFront[3] = {.0006f, .0010f, .0021f}, kSharp[3] = {2.6f, 2.0f, 1.4f}, kSize[3] = {1.0f, 1.25f, 1.7f}, kApart[3] = {.011f, .015f, .013f};
    kind = std::clamp(kind, 0, 2);
    float at = 0.033f * std::abs(Random()); // the game counts in thirtieths of a second, a flame does not
    const int n = 1 + kind + int(3.99f * std::abs(Random()));
    for (int k = 0; k < n; k++) {
        const float r = std::abs(Random());
        const float size = volume * kSize[kind] * (kind == 2 && k == 0 ? 1.0f : 0.22f + 0.78f * r * r);
        bangs_[nextBang_++ % bangs_.size()] = {at * float(kRate), size * (Random() < 0 ? -1.0f : 1.0f), 0, kFront[kind] * (0.7f + 0.9f * std::abs(Random())) * float(kRate), kSharp[kind], true};
        at += 0.0025f - kApart[kind] * std::log(1 - 0.95f * std::abs(Random()));
    }
}

// Behind the tailpipe, so that no silencer eats them: a pressure front that falls below the air's and comes back, torn by turbulence.
float Engine::Bangs() {
    float sum = 0, low = 0, pipe = 0;
    const float torn = Random();
    for (Bang& b : bangs_) {
        if (b.size == 0) continue;
        if (b.wait > 0) { b.wait--; continue; }
        const float t = b.age++ / b.length, fall = std::exp(-t);
        const float up = std::min(1.0f, b.age / 14.0f); // a third of a millisecond
        const float front = b.size * up * (1 - t) * fall;
        low += front;
        if (b.pipe) pipe += std::abs(b.size) * up * fall;
        sum += b.size * up * torn * b.crack * std::exp(-t * 0.42f);
        if (t > 14) b.size = 0;
    }
    bangPipe_ = pipe;
    bangMid_ += 0.60f * (sum - bangMid_);
    bangLow_ += 0.16f * (low * 1.35f - bangLow_);
    const float x = (bangLow_ + 0.95f * bangMid_) * (1 + 0.5f * torn * std::abs(bangLow_));
    bangWall_ += 0.13f * (x - bangWall_);
    const float heard = x + cockpit * (0.8f * bangWall_ - x);
    return 1.12f * std::tanh(1.5f * heard) * (0.45f + 0.55f * valve);
}

void Engine::Sample(double rpm, float throttle, bool fuel, float& out) {
    if (d_.diesel || throttle < 0.3f) limiting_ = 0;
    else if (!fuel && limited) {
        if (limiting_ == 0) dead_ = false, sparks_ = 0, spark_ = 1;
        limiting_ = int(0.25 * kRate); // the game's limiter lets go for longer than a real one: it is still the same row of cuts
    } else if (limiting_ > 0) limiting_--;
    const bool limiting = limiting_ > 0;
    fuel = fuel || limiting;
    limiter_ = hardCut ? kHard : !d_.tunedEcu ? kFactory : d_.rbCut ? kRbCut : kTuned;
    hush_ += 0.006f * ((limiting ? dead_ ? limiter_.hushDead : limiter_.hushLit : 1.0f) - hush_); // without a spark only air goes through: the bangs stand alone
    const double step = rpm * 6 / kRate; // degrees
    // The manifold's pressure follows the throttle; an engine that turns slowly fills it with little air.
    const float load = throttle + (1 - throttle) * float(0.06 * std::exp(-(rpm - d_.idle) / 700));
    Charge(rpm, throttle, fuel);
    // A diesel has no throttle: it always breathes freely and only the fuel changes.
    const float target = d_.diesel ? 1 + boost_ : (0.24f + 0.76f * std::pow(std::min(1.0f, load), 0.6f)) * (1 + boost_ * throttle);
    const float dose = d_.diesel ? 0.13f + 0.87f * throttle : 1.0f;
    manifold_ += (target - manifold_) * 0.0009f;
    const bool overrun = throttle < 0.02f && rpm > d_.idle * 1.9;
    warm_ += ((throttle > 0.4f ? 1.0f : 0.0f) - warm_) * (throttle > 0.4f ? 2e-4f : 2.2e-5f); // unburnt fuel in a hot exhaust
    // The waves arrive at the ends of their pipes.
    for (auto& t : runners_) t.Arrive();
    for (auto& t : intakes_) t.Arrive();
    for (auto& t : front_) t.Arrive();
    for (auto& t : rear_) t.Arrive();
    middle_.Arrive(), chamberA_.Arrive(), chamberB_.Arrive(), tail_.Arrive(), snorkel_.Arrive();

    float knock = 0, plenumSum = 0, plenumY = 0, gas = 0;
    float sum[2] = {}, y[2] = {};
    for (size_t i = 0; i < cylinders_.size(); i++) {
        Cylinder& c = cylinders_[i];
        Tube &pipe = runners_[i], &inlet = intakes_[i];
        const double before = c.phase;
        c.phase += step;
        if (c.phase >= 720) { // fires
            c.phase -= 720;
            const float rough = float(d_.rough), spread = throttle > 0.3f ? rough : rough + 0.13f * std::exp(-float(rpm - d_.idle) / 900);
            c.burn = fuel && !overrun && (!limiting || Spark(rpm)) ? c.wear * dose * (limiting ? spark_ : 1.0f) * (1 + spread * (Random() + Random())) : 0.0f;
            if (!d_.diesel && c.burn == 0 && warm_ > 0.25f && Random() > 0.965f) c.burn = 0.5f + 1.3f * std::abs(Random()); // a late one: a pop
            if (d_.overrun > 0 && overrun && fuel) c.burn = Random() < float(2 * d_.overrun - 1) ? 0.10f + 0.45f * std::abs(Random()) : 0.0f; // carburettors: most turns miss, some do not
            // A diesel's charge lights all at once: the block is hit hard, relatively hardest when idling cold and lean.
            if (d_.diesel) knock += c.burn > 0 ? (1.5f + 1.5f * c.burn) * (1 + 0.45f * Random()) : 0.4f;
            else knock += (0.35f + 0.4f * c.burn * std::min(1.0f, c.trapped)) * (1 + 0.35f * Random());
        }
        float e = exhaustLift_[size_t(c.phase)], n = intakeLift_[size_t(c.phase)];
        if (d_.vtec && bigCam < 1) e = exhaustSmall_[size_t(c.phase)] + (e - exhaustSmall_[size_t(c.phase)]) * bigCam, n = intakeSmall_[size_t(c.phase)] + (n - intakeSmall_[size_t(c.phase)]) * bigCam;
        const auto crossed = [&](double a) { return before < a && c.phase >= a; };
        if (crossed(d_.intakeCloses + 2) || crossed(d_.exhaustCloses + 2)) knock += 0.16f * (1 + 0.5f * Random()) * float(0.6 + rpm / 9000); // a valve sits down
        if (e > 0 || n > 0) {
            if (c.closed) { // what the closed cycle left: the trapped charge, burnt, back at the volume where the exhaust opens
                c.closed = false;
                c.pressure = c.trapped * (1 + (d_.diesel ? 2.2f : 3.1f) * c.burn);
            }
            const float v = Volume(c.phase), dv = v - Volume(before);
            const float port = 1 + pipe.in * 2, throat = manifold_ + inlet.in * 2;
            const float density = std::min(3.0f, 0.4f + 0.6f * c.pressure), fresh = kWave * 0.45f * manifold_ / 13;
            const float qe = Flow(e, c.pressure - port, std::max(c.pressure, port), kWave * density / float(d_.runnerArea));
            const float qi = Flow(n, throat - c.pressure, std::max(c.pressure, throat), fresh) * 0.62f;
            c.pressure = std::clamp(c.pressure * (1 - kGamma * (dv + qe - qi) / v), 0.05f, 16.0f);
            c.noise += 0.55f * (Random() - c.noise);
            const float rush = std::abs(qe) * density / d_.runnerArea;
            float wave = kWave * qe * density / float(d_.runnerArea);
            wave += float(d_.noise) * 0.02f * c.noise * rush * std::min(1.0f, rush * 0.7f);
            pipe.forth.Write(pipe.in * (1 - 0.10f * e / float(d_.exhaustValve)) + wave);
            inlet.forth.Write(inlet.in * 0.95f - fresh * qi * (1 + 0.10f * float(d_.noise) * Random()));
        } else {
            if (!c.closed) c.closed = true, c.trapped = std::min(4.0f, c.pressure);
            pipe.forth.Write(pipe.in * 0.93f);
            inlet.forth.Write(inlet.in * 0.97f);
        }
        const int b = d_.bank[i];
        sum[b] += pipe.out * pipe.admittance, y[b] += pipe.admittance;
        plenumSum += inlet.out * inlet.admittance, plenumY += inlet.admittance;
        gas += e > 0 ? c.pressure : 0;
    }
    // Junctions: one pressure, and no flow is lost.
    const auto join = [](float weighted, float admittance) { return 2 * weighted / admittance; };
    for (int b = 0; b < 2; b++) {
        if (y[b] == 0) continue;
        const float p = join(sum[b] + front_[b].in * front_[b].admittance, y[b] + front_[b].admittance);
        for (size_t i = 0; i < cylinders_.size(); i++)
            if (d_.bank[i] == b) runners_[i].back.Write(p - runners_[i].out);
        front_[b].forth.Write(p - front_[b].in);
        const float q = join(front_[b].out * front_[b].admittance + rear_[b].in * rear_[b].admittance, front_[b].admittance + rear_[b].admittance);
        front_[b].back.Write(q - front_[b].out), rear_[b].forth.Write(q - rear_[b].in);
    }
    const float ya = y[0] > 0 ? rear_[0].admittance : 0, yb = y[1] > 0 ? rear_[1].admittance : 0;
    const float meet = join(rear_[0].out * ya + rear_[1].out * yb + middle_.in * middle_.admittance, ya + yb + middle_.admittance);
    rear_[0].back.Write(meet - rear_[0].out), rear_[1].back.Write(meet - rear_[1].out), middle_.forth.Write(meet - middle_.in);
    const auto two = [&](Tube& a, Tube& b) {
        const float p = join(a.out * a.admittance + b.in * b.admittance, a.admittance + b.admittance);
        a.back.Write(p - a.out), b.forth.Write(p - b.in);
    };
    two(middle_, chamberA_);
    { // between the chambers: a wall with a pipe through it, so part of the wave turns back
        const float through = 0.42f, p = chamberA_.out, q = chamberB_.in;
        chamberA_.back.Write(p * (1 - through) + q * through), chamberB_.forth.Write(p * through + q * (1 - through));
    }
    two(chamberB_, tail_);
    if (fireAt < fire[0].size()) {
        front_[0].forth.data[(front_[0].forth.at - 1) & front_[0].forth.mask] += fire[0][fireAt];
        tail_.forth.data[(tail_.forth.at - 1) & tail_.forth.mask] += fire[1][fireAt];
        fireAt++;
    }
    if (bangPipe_ > 1e-4f) {
        front_[0].forth.data[(front_[0].forth.at - 1) & front_[0].forth.mask] += kPopPipe * bangPipe_;
        tail_.forth.data[(tail_.forth.at - 1) & tail_.forth.mask] += 0.3f * kPopPipe * bangPipe_;
    }
    if (crack_ > 1e-4f) {
        crackRise_ *= 0.93f, crack_ *= 0.9935f; // up in a third of a millisecond, gone in ten
        crackRough_ += 0.35f * (Random() - crackRough_);
        const float bang = kCrack * crack_ * (1 - crackRise_) * (1 + 2.2f * crackRough_);
        front_[0].forth.data[(front_[0].forth.at - 1) & front_[0].forth.mask] += bang * 0.7f;
        tail_.forth.data[(tail_.forth.at - 1) & tail_.forth.mask] += bang * 0.3f;
    }
    // The open end: low notes turn back inside out, the rest leaves; what is heard is the change of the flow.
    tailZ_ += 0.30f * (tail_.out - tailZ_);
    tail_.back.Write(-0.8f * tailZ_);
    const float u = tail_.out + 0.8f * tailZ_;
    hiss_ += 0.35f * (Random() - hiss_), hiss2_ += 0.04f * (hiss_ - hiss2_);
    const float rush = std::abs(u);
    exhaust = (u - tailU_) * 2.2f + (hiss_ - hiss2_) * float(d_.noise) * rush * (0.02f + 0.35f * rush);
    tailU_ = u;
    // The intake: runners - plenum - throttle - snorkel - open air.
    flap_ += 0.0012f * ((d_.diesel ? 1.0f : throttle) - flap_);
    const float open = 0.03f + 0.97f * flap_ * flap_ * (3 - 2 * flap_);
    const float box = 60, ys = snorkel_.admittance * open;
    const float p = join(plenumSum + snorkel_.in * ys + plenumWave_ * box, plenumY + ys + box);
    for (auto& t : intakes_) t.back.Write(p - t.out);
    plenumWave_ += 0.25f * ((p - plenumWave_) - plenumWave_);
    snorkel_.forth.Write((p - snorkel_.in) * open + snorkel_.in * (1 - open));
    snorkelZ_ += 0.22f * (snorkel_.out - snorkelZ_);
    snorkel_.back.Write(-0.9f * snorkelZ_);
    const float w = snorkel_.out + 0.9f * snorkelZ_;
    intake = (w - snorkelU_) * 5.0f;
    snorkelU_ = w;
    // The block rings after every firing and every valve.
    knock_ = knock_ * 0.975f + knock * 0.5f;
    knock = knock_ * Random(); // a rattle, not a click: metal never meets metal twice in the same way
    block = 0;
    for (Mode& m : modes_) {
        const float r = m.a1 * m.y1 + m.a2 * m.y2 + m.gain * knock;
        m.y2 = m.y1, m.y1 = r;
        block += r;
    }
    block *= 0.02f;
    // Beyond the tailpipe's own width the sound beams away from the listener, and the bodywork covers the intake.
    toneA_ += toneK_ * (exhaust - toneA_), toneB_ += 0.20f * (intake - toneB_), toneC_ += 0.20f * (toneB_ - toneC_);
    exhaust = 12 * float(d_.exhaustLevel) * (toneA_ + float(d_.edge) * (exhaust - toneA_));
    if (d_.resonatorHz > 0) { // takes its own note out and leaves the rest alone
        constexpr float kWide = 0.6f;
        const float f = float(2 * std::sin(kPi * d_.resonatorHz / kRate));
        sideLow_ += f * sideMid_;
        sideMid_ += f * (exhaust - sideLow_ - kWide * sideMid_);
        exhaust -= (1 - float(d_.resonator)) * kWide * sideMid_;
    }
    intake = 0.65f * float(d_.intakeLevel) * toneC_;
    if (d_.vtec) { // the small cams choke the top of it; on the big ones the intake roars
        smallLow_ += 0.13f * (exhaust - smallLow_);
        exhaust = smallLow_ * (0.82f + 0.18f * bigCam) + (exhaust - smallLow_) * (0.52f + 0.48f * bigCam);
        intake *= 0.75f + 0.6f * bigCam;
        const float small = smallShare_ + (1 - smallShare_) * bigCam;
        exhaust *= small, intake *= small;
    }
    block *= 0.008f * float(d_.blockLevel);
    wall_ += 0.13f * (exhaust - wall_);
    exhaust += cockpit * (0.75f * wall_ - exhaust);
    turbo *= turboShare_;
    // Without fire there is little left to hear: only the air that is pumped through. An idling engine does fire.
    const float coasting = float(std::clamp((rpm - 1.3 * d_.idle) / (0.25 * d_.limit), 0.0, 1.0)) * (fuel ? 1 - std::min(1.0f, throttle * 2.5f) : 1.0f);
    if (valve < 1) exhaust = muffler_(exhaust, valve, mufflerCut_);
    const float dry = (exhaust + intake * (1 + 0.8f * cockpit) + block * (1 + cockpit)) * (1 - float(d_.coasting) * coasting) * engineLevel * hush_ + turbo + Bangs() * engineLevel / std::max(levelNow_, 0.01f);
    // Outdoors: the ground and a few things around send a little back, duller.
    static constexpr uint32_t kTap[6] = {97, 331, 613, 1129, 1787, 2903};
    static constexpr float kGain[6] = {.38f, .17f, -.13f, .10f, -.08f, .06f};
    yard_[yardAt_ & 4095] = dry;
    float back = 0;
    for (int i = 0; i < 6; i++) back += kGain[i] * yard_[(yardAt_ - kTap[i]) & 4095];
    yardAt_++;
    air_ += 0.4f * (back - air_);
    const float x = dry + air_;
    hp_ = 0.9965f * (hp_ + x - hpIn_), hpIn_ = x; // nothing below about 25 Hz
    out = hp_;
}

void Engine::Render(double rpm, double throttle, bool fuel, float* mono, size_t frames) {
    if (frames == 0) return;
    if (rpm_ == 0) rpm_ = rpm, throttle_ = throttle;
    const double dr = (rpm - rpm_) / double(frames), dt = (throttle - throttle_) / double(frames);
    float level = LevelNow();
    rpm_ += dr * double(frames);
    const float step = (LevelNow() - level) / float(frames);
    if (valve < 1) mufflerCut_ = ExhaustValve::Cut(valve, float(kRate));
    rpm_ -= dr * double(frames);
    for (size_t i = 0; i < frames; i++) {
        rpm_ += dr, throttle_ += dt;
        if (i % 64 == 0) wander_ += 0.02 * (Random() * 1.0 - wander_ * 0.25);
        const double loose = 1 + wander_ * 0.05 * std::exp(-(rpm_ - d_.idle) / 600);
        levelNow_ = level + step;
        Sample(std::clamp(rpm_ * loose * pitch, 150.0, 22000.0), float(throttle_), fuel, mono[i]);
        mono[i] *= level += step;
    }
}

void Engine::Charge(double rpm, float throttle, bool fuel) {
    turbo = 0;
    if (d_.boost <= 0) return;
    // The exhaust gas spins the turbine up; its shaft is heavy, so everything comes late.
    const float gas = float(std::min(1.0, std::pow(rpm / d_.spool, 1.6))) * (fuel ? 0.12f + 0.88f * throttle : 0.5f);
    const float rate = float((gas > spin_ ? 1 / d_.lag : 0.55 / d_.lag) / kRate);
    spin_ += (gas - spin_) * rate;
    const bool closed = throttle < 0.35f || lifted, shut = !d_.diesel && closed;
    if (closed && !shut_ && boost_ > std::max(0.12, 0.25 * d_.boost)) release_ = 1, held_ = boost_, surge_ = 0, beat_ = strong_ = 1; // the throttle slams: the air has nowhere to go
    if (!closed) release_ *= 0.9997f; // a gear change: the valve is still open for a moment
    shut_ = closed;
    const float want = float(d_.boost) * spin_ * spin_;
    boost_ += (shut ? -boost_ * 0.0009f : (want - boost_) * 0.0004f);
    const float white = Random();
    // Band-passed noise (state variable filters).
    const auto band = [](float& low, float& mid, float in, float hz, float damp) {
        const float f = float(2 * kPi / kRate) * hz;
        low += f * mid;
        mid += f * (in - low - damp * mid);
        return mid * damp;
    };
    const float pressure = std::min(1.0f, boost_ / float(d_.boost));
    // The compressor: a whistle at the shaft's speed that is never quite steady, and the rush of the air.
    drift_ += 0.0006f * (white - drift_);
    whistle_ += spin_ * d_.whistleHz * (1 + 0.25 * drift_) / kRate;
    whistle_ -= std::floor(whistle_);
    const float tone = float(std::sin(2 * kPi * whistle_) + 0.25 * std::sin(4 * kPi * whistle_ + 1)) * (1 + 6 * drift_);
    turbo += spoolLevel * float(d_.whistle) * 0.0007f * tone * spin_ * spin_ * (0.25f + 0.75f * pressure);
    turbo += spoolLevel * float(d_.rush) * 0.0035f * band(rushLow_, rushMid_, white, 900 + 1500 * spin_, 0.9f) * pressure * pressure;
    const Valve& v = d_.valve;
    if (release_ > 0.002f && v.owl > 0) {
        const float full = release_ * std::min(1.0f, held_ / float(d_.boost)), start = std::min(1.0f, (1 - release_) * 60);
        release_ *= 1 - float(1 / (v.seconds * kRate));
        surge_ += v.gulps * (0.75 + 0.25 * release_) / kRate, surge_ -= std::floor(surge_);
        gulp_ += 0.004f * (float(std::pow(0.5 + 0.5 * std::cos(2 * kPi * surge_), 1.5)) - gulp_);
        const float body = band(blowLow_, blowMid_, white, 620, 1.3f), hiss = band(airLow_, airMid_, white, 3300, 1.5f);
        chirp_ += (v.low + (v.high - v.low) * release_) * (1 + 0.4 * drift_) / kRate, chirp_ -= std::floor(chirp_);
        const float sing = float(std::sin(2 * kPi * chirp_)) * v.sing * (1 + 4 * drift_);
        // It ends at once: the rustle stays even while there is pressure, then the wheel lets go of the air.
        turbo += blowOffLevel * float(d_.blowOff) * 0.024f * start * std::min(1.0f, full * 3.2f) * (0.25f + 0.75f * full) * (2.2f * body * (0.75f + 0.25f * gulp_) + v.air * hiss * (0.30f + 0.70f * gulp_) + sing);
    } else if (release_ > 0.002f) {
        const float left = release_ * held_ / float(d_.boost), through = 1 - release_;
        release_ *= 1 - float(1 / (v.seconds * kRate));
        float open = 1;
        if (v.gulps > 0) { // the air falls back through the wheel in gulps, slower and slower
            surge_ += v.gulps * beat_ * (0.42 + 0.58 * release_) / kRate;
            if (surge_ >= 1) surge_ -= 1, beat_ = 1 + v.wild * Random(), strong_ = 1 - v.wild * std::abs(Random());
            const float g = float(surge_);
            float gulp = std::min(1.0f, g * 14) * std::exp(-4.2f * g) * 1.7f;
            if (v.bounce > 0 && g > 0.45f) gulp += v.bounce * std::min(1.0f, (g - 0.45f) * 14) * std::exp(-5.0f * (g - 0.45f)) * 1.7f; // and back from the filter
            gulp *= strong_;
            // `after`: the valve breathes out first and only then chatters.
            const float share = v.after > 0 ? std::clamp((through - v.after) * 6, 0.0f, 1.0f) : 1.0f;
            open = 1 + (gulp - 1) * share;
        }
        gulp_ += (open > gulp_ ? 0.02f : 0.008f) * (open - gulp_);
        const float hz = std::min(5200.0f, (v.low + (v.high - v.low) * release_) * (v.gulps > 0 ? 0.65f + 0.45f * gulp_ : 1.0f));
        const float a = band(blowLow_, blowMid_, white, hz, v.sharp) / std::sqrt(v.sharp) * 0.65f, b = band(airLow_, airMid_, white, std::min(6500.0f, hz * 1.9f), 0.9f);
        // The edge of the valve sings, like a whistle blown too hard.
        const float unsteady = 1 + 0.9f * drift_;
        chirp_ += hz * 1.02 * unsteady / kRate;
        chirp_ -= std::floor(chirp_);
        const float sing = float(std::sin(2 * kPi * chirp_) + 0.3 * std::sin(4 * kPi * chirp_)) * v.sing;
        thud_ += 95.0 * (1 + release_) / kRate, thud_ -= std::floor(thud_);
        const float thud = float(std::sin(2 * kPi * thud_)) * v.thud * std::max(0.0f, 1 - through * 5);
        float air = a + v.air * b + sing * 0.35f;
        if (v.dull > 0) {
            const float k = 1 - std::exp(float(-2 * kPi / kRate) * v.dull);
            dullA_ += k * (air - dullA_), dullB_ += k * (dullA_ - dullB_), air = dullB_;
        }
        turbo += blowOffLevel * float(d_.blowOff) * 0.024f * (air + thud) * gulp_ * std::max(0.0f, std::sqrt(left) - 0.05f);
    } else gulp_ = 0;
}

Description BmwM54() { // 3.0, 1-5-3-6-2-4, two three-into-one manifolds with a catalyst each
    Description d;
    d.firing = {0, 480, 240, 600, 120, 360};
    d.bank = {0, 0, 0, 1, 1, 1};
    d.runner = {.36, .31, .35, .37, .32, .35};
    d.front[0] = {.55, 20, 540}, d.front[1] = {.68, 20, 540};
    d.rear[0] = {1.15, 20, 480}, d.rear[1] = {1.15, 20, 480};
    d.middle = {1.25, 32, 450}, d.tail = {.42, 32, 410};
    return d;
}

Description SubaruBoxer() { // EJ20, 1-3-2-4, unequal runners: the well-known burble
    Description d;
    d.cylinders = 4, d.bore = 92, d.stroke = 75, d.compression = 9;
    d.firing = {0, 360, 180, 540};
    d.bank = {0, 0, 0, 0};
    d.runner = {.95, .42, .88, .34};
    d.exhaustValve = 8, d.intakeValve = 9.5;
    d.front[0] = d.front[1] = {.75, 24, 540}, d.rear[0] = d.rear[1] = {1.1, 26, 480};
    d.middle = {1.3, 30, 450}, d.tail = {.35, 36, 410};
    d.limit = 7200, d.seed = 7;
    return d;
}

Description FourInLine() { // a 1.6 twin cam with a 4-2-1 style manifold and a light silencer
    Description d;
    d.cylinders = 4, d.bore = 81, d.stroke = 77, d.compression = 10.5;
    d.firing = {0, 540, 180, 360};
    d.bank = {0, 1, 1, 0};
    d.runner = {.42, .40, .41, .43};
    d.runnerArea = 10;
    d.front[0] = d.front[1] = {.45, 14, 540}, d.rear[0] = d.rear[1] = {.12, 16, 510};
    d.middle = {2.2, 21, 460}, d.tail = {.4, 24, 410};
    d.catalyst = .95, d.limit = 7800, d.idle = 850, d.seed = 5;
    return d;
}

Description RallyFour() { // a 2.0 rally turbo: four unequal runners into one wheel, a big pipe and next to no silencer: deep, with a gallop in it
    Description d;
    d.cylinders = 4, d.bore = 90.8, d.stroke = 77, d.compression = 9;
    d.firing = {0, 540, 180, 360};
    d.bank = {0, 0, 0, 0};
    d.runner = {.37, .14, .185, .335};
    d.runnerArea = 9, d.exhaustValve = 10.8, d.intakeValve = 13;
    d.front[0] = d.front[1] = {.63, 40, 540}, d.rear[0] = d.rear[1] = {.86, 16, 490};
    d.middle = {2.3, 18.5, 455}, d.tail = {1.0, 60, 410};
    d.chamberArea = 105, d.chamberA = .10, d.chamberB = .315, d.wool = .23, d.silencerHz = 1050, d.toneHz = 175;
    d.catalyst = .58, d.steepen = .7, d.noise = .9, d.intakeLevel = .43, d.loudness = 1.4;
    d.idle = 600, d.limit = 7500, d.seed = 13;
    return d;
}

Description NissanSr20() { // a cast manifold of very unequal runners and a thin silencer: a snarl, and never a clean one
    Description d;
    d.cylinders = 4, d.bore = 86, d.stroke = 86, d.compression = 8.5;
    d.firing = {0, 540, 180, 360};
    d.bank = {0, 0, 0, 0};
    d.runner = {.51, .19, .26, .46};
    d.runnerArea = 9.5, d.exhaustValve = 9.8, d.intakeValve = 11.8;
    d.front[0] = d.front[1] = {.81, 28, 540}, d.rear[0] = d.rear[1] = {1.6, 17, 490};
    d.middle = {1.9, 19.6, 455}, d.tail = {.8, 25.5, 410};
    d.chamberArea = 90, d.chamberA = .15, d.chamberB = .37, d.wool = .48, d.silencerHz = 1090, d.toneHz = 200;
    d.catalyst = .88, d.steepen = 1.15, d.noise = 1.7, d.rough = .11, d.intakeLevel = .65, d.blockLevel = 1.25, d.loudness = 1.1;
    d.idle = 650, d.limit = 7500, d.seed = 17;
    return d;
}

Description ToyotaJz() { // Toyota's 2JZ with a turbo: deep and smooth, little noise in it
    Description d = BmwM54();
    d.bore = 86, d.stroke = 86, d.compression = 8.5;
    d.runner = {0.135, 0.125, 0.131, 0.122, 0.133, 0.127};
    d.runnerArea = 13.6, d.exhaustValve = 6.43, d.intakeValve = 7.72;
    d.front[0] = {0.759, 20.8, 540}, d.front[1] = {0.851, 20.8, 540}, d.rear[0] = d.rear[1] = {0.589, 24.9, 490};
    d.middle = {2.5, 41.3, 455}, d.tail = {0.931, 30.7, 410};
    d.catalyst = 0.765, d.chamberArea = 110, d.chamberA = 0.43, d.chamberB = 0.299, d.wool = 0.1, d.silencerHz = 2090, d.toneHz = 226, d.edge = 0.0214;
    d.noise = 0.129, d.steepen = 0.72, d.intakeLevel = 1.28, d.blockLevel = 0.717, d.uneven = 0.12, d.rough = 0.126;
    d.idle = 600, d.limit = 6500, d.seed = 21;
    return d;
}

Description NissanRb() { // Nissan's RB26: hard and metallic, brighter as it revs
    Description d = BmwM54();
    d.bore = 86, d.stroke = 73.7, d.compression = 8.5;
    d.runner = {0.932, 0.692, 0.827, 0.632, 0.887, 0.752};
    d.runnerArea = 10.7, d.exhaustValve = 5.33, d.intakeValve = 6.4;
    d.front[0] = {0.284, 15.1, 540}, d.front[1] = {0.318, 15.1, 540}, d.rear[0] = d.rear[1] = {1.1, 40, 490};
    d.middle = {2.8, 21.5, 455}, d.tail = {0.887, 18, 410};
    d.catalyst = 0.899, d.chamberArea = 217, d.chamberA = 0.164, d.chamberB = 0.0801, d.wool = 0.542, d.silencerHz = 2680, d.toneHz = 219, d.edge = 0.0643;
    d.noise = 0.774, d.steepen = 0.948, d.intakeLevel = 0.166, d.blockLevel = 0.0502, d.uneven = 0.186, d.rough = 0.128;
    d.idle = 600, d.limit = 8400, d.seed = 23, d.rbCut = true;
    return d;
}

Description Toyota4a() { // the 4A-GE of the AE86: rough and hoarse, wide open at the top
    Description d = FourInLine();
    d.runner = {0.897, 0.489, 0.719, 0.387};
    d.runnerArea = 20.9, d.exhaustValve = 12, d.intakeValve = 14.4;
    d.front[0] = d.front[1] = {0.638, 31.9, 540}, d.rear[0] = d.rear[1] = {1.06, 12, 490};
    d.middle = {2.53, 54.8, 455}, d.tail = {0.679, 18.5, 410};
    d.catalyst = 0.666, d.chamberArea = 324, d.chamberA = 0.566, d.chamberB = 0.086, d.wool = 0.496, d.silencerHz = 3490, d.toneHz = 127, d.edge = 0.0997;
    d.noise = 0.751, d.steepen = 1.19, d.intakeLevel = 0.115, d.blockLevel = 0.05, d.uneven = 0.0573, d.rough = 0.0693;
    d.idle = 600, d.limit = 7500, d.seed = 25;
    return d;
}

Description HondaB16() { // Honda's B16: a hollow, even drone that turns sharp at the top
    Description d = FourInLine();
    d.bore = 81, d.stroke = 77.4;
    d.runner = {0.704, 0.43, 0.584, 0.362};
    d.runnerArea = 17.3, d.exhaustValve = 9.24, d.intakeValve = 11.1;
    d.front[0] = d.front[1] = {0.997, 13.5, 540}, d.rear[0] = d.rear[1] = {1.25, 37, 490};
    d.middle = {2.52, 24.4, 455}, d.tail = {0.881, 31, 410};
    d.catalyst = 0.648, d.chamberArea = 171, d.chamberA = 0.149, d.chamberB = 0.193, d.wool = 0.1, d.silencerHz = 3270, d.toneHz = 118, d.edge = 0.0229;
    d.noise = 0.304, d.steepen = 0.2, d.intakeLevel = 0.506, d.blockLevel = 0.308, d.uneven = 0.0577, d.rough = 0.0322;
    d.idle = 600, d.limit = 8500, d.seed = 27;
    return d;
}

Description Mercedes16v() { // the 2.5-16 of the 190 E Evolution II and the M3 E30's like: raw, with every cylinder in it
    Description d = FourInLine();
    d.bore = 95.5, d.stroke = 86;
    d.runner = {0.282, 0.157, 0.227, 0.125};
    d.runnerArea = 21.1, d.exhaustValve = 4.03, d.intakeValve = 4.83;
    d.front[0] = d.front[1] = {0.579, 14.1, 540}, d.rear[0] = d.rear[1] = {1.4, 25.1, 490};
    d.middle = {2.47, 29.7, 455}, d.tail = {0.924, 18.5, 410};
    d.catalyst = 0.874, d.chamberArea = 224, d.chamberA = 0.223, d.chamberB = 0.0836, d.wool = 0.347, d.silencerHz = 1310, d.toneHz = 280, d.edge = 0.0206;
    d.noise = 1.43, d.steepen = 0.412, d.intakeLevel = 0.407, d.blockLevel = 0.0821, d.uneven = 0.0485, d.rough = 0.0888;
    d.coasting = 0.65, d.idle = 1000, d.limit = 8200, d.seed = 29;
    return d;
}

Description AlfaV6() { // the 24-valve V6 of the 156 GTA: deep and even below, a clear howl on top
    Description d = BmwM54();
    d.bore = 93, d.stroke = 78, d.compression = 10.5;
    d.firing = {0, 240, 480, 120, 360, 600}, d.bank = {0, 0, 0, 1, 1, 1};
    d.runner = {1.21, 0.483, 0.891, 0.302, 1.07, 0.664};
    d.runnerArea = 22, d.exhaustValve = 11.9, d.intakeValve = 14.2;
    d.front[0] = {1.05, 18.4, 540}, d.front[1] = {1.17, 18.4, 540}, d.rear[0] = d.rear[1] = {1.14, 36.9, 490};
    d.middle = {1.58, 18, 455}, d.tail = {1.14, 18, 410};
    d.catalyst = 0.948, d.chamberArea = 82.5, d.chamberA = 0.149, d.chamberB = 0.197, d.wool = 0.108, d.silencerHz = 3500, d.toneHz = 144, d.edge = 0.03;
    d.noise = 0.4, d.steepen = 1.14, d.intakeLevel = 0.1, d.blockLevel = 0.353, d.uneven = 0.124, d.rough = 0.0424;
    d.idle = 700, d.limit = 7100, d.seed = 77;
    return d;
}

Description Mazda13b() { // two rotors and a turbo: ports instead of valves, a buzz that opens up
    Description d = FourInLine();
    d.bore = 95.2, d.stroke = 91.9, d.compression = 9;
    d.firing = {0, 180, 360, 540}, d.bank = {0, 0, 0, 0};
    d.exhaustOpens = 105, d.exhaustCloses = 395, d.intakeOpens = 335, d.intakeCloses = 600;
    d.runner = {0.409, 0.14, 0.409, 0.14};
    d.runnerArea = 21.3, d.exhaustValve = 11.5, d.intakeValve = 13.8;
    d.front[0] = d.front[1] = {0.787, 25.5, 540}, d.rear[0] = d.rear[1] = {1.25, 12, 490};
    d.middle = {2.39, 52.7, 455}, d.tail = {1.09, 54.5, 410};
    d.catalyst = 0.847, d.chamberArea = 60, d.chamberA = 0.353, d.chamberB = 0.115, d.wool = 0.316, d.silencerHz = 3070, d.toneHz = 110, d.edge = 0.0673;
    d.noise = 0.464, d.steepen = 0.802, d.intakeLevel = 0.61, d.blockLevel = 0.0906, d.uneven = 0.188, d.rough = 0.077;
    d.idle = 600, d.limit = 8000, d.seed = 31;
    return d;
}

Description CrossplaneV8() { // 1-8-4-3-6-5-7-2: each bank fires unevenly
    Description d;
    d.cylinders = 8, d.bore = 101.6, d.stroke = 88.4, d.compression = 9.5;
    d.firing = {0, 630, 270, 180, 450, 360, 540, 90};
    d.bank = {0, 1, 0, 1, 0, 1, 0, 1};
    d.runner = {.40, .44, .36, .39, .42, .37, .45, .38};
    d.runnerArea = 13, d.exhaustValve = 10, d.intakeValve = 12;
    d.front[0] = {.8, 28, 540}, d.front[1] = {.92, 28, 540}, d.rear[0] = d.rear[1] = {1.3, 28, 480};
    d.middle = {1.0, 45, 450}, d.tail = {.5, 45, 410};
    d.limit = 6000, d.seed = 11;
    return d;
}

Valve Breath() { return {}; }
Valve Long() { return {.seconds = 0.34, .high = 3000, .low = 750, .sharp = 0.7f, .air = 0.8f, .thud = 0.9f}; }
Valve Singing() { return {.seconds = 0.26, .high = 4300, .low = 1500, .sharp = 0.16f, .air = 0.3f, .sing = 0.8f}; }
Valve Flutter() { return {.seconds = 0.30, .high = 1900, .low = 1000, .sharp = 0.35f, .air = 0.35f, .gulps = 29}; }
Valve SingingFlutter() { return {.seconds = 0.38, .high = 3900, .low = 1100, .sharp = 0.2f, .air = 0.35f, .sing = 0.5f, .gulps = 13, .after = 0.35f}; }
Valve RallySurge() { return {.seconds = 0.36, .high = 1700, .low = 520, .sharp = 0.7f, .air = 0.35f, .thud = 0.6f, .gulps = 17, .bounce = 0.25f, .wild = 0.4f, .dull = 2300}; } // low, uneven gulps without a hiss: picked by ear, sample 34 A
Valve Surge() { return {.seconds = 0.50, .high = 2100, .low = 600, .sharp = 0.5f, .air = 0.35f, .sing = 0.04f, .thud = 0.14f, .gulps = 11, .wild = 0.12f, .dull = 3200}; } // slow, each gulp by itself: picked by ear, sample 36, no. 2
Valve BreathThenSurge() { return {.seconds = 0.50, .high = 3000, .low = 750, .sharp = 0.6f, .air = 0.6f, .thud = 0.35f, .gulps = 10, .after = 0.38f, .wild = 0.12f, .dull = 4200}; } // a long breath, then a few slow gulps: his 330Ci, no. 4

Valve Owl(int size) { // the bigger the wheel, the deeper and the longer
    static constexpr double kSeconds[3] = {0.42, 0.75, 0.95};
    static constexpr float kHigh[3] = {5200, 3500, 3000}, kLow[3] = {2600, 1700, 1400};
    const size_t i = size_t(std::clamp(size, 0, 2));
    return {.seconds = kSeconds[i], .high = kHigh[i], .low = kLow[i], .air = 1.0f, .sing = 0.16f, .gulps = 6.8f, .owl = 1};
}

Description BmwM54SmallTurbo() { // 0.6 bar: early, a whistle, a valve that lets the air out in one breath
    Description d = BmwM54();
    d.boost = 0.6, d.spool = 3000, d.lag = 0.28, d.whistleHz = 7200, d.whistle = 1, d.rush = 0.35, d.catalyst = 0.70, d.compression = 9;
    return d;
}

Description BmwM54BigTurbo() { // 1.5 bar: late, a rush of air, the flutter
    Description d = BmwM54();
    d.boost = 1.5, d.spool = 4300, d.lag = 0.55, d.whistleHz = 4600, d.whistle = 0.25, d.rush = 1, d.valve = Flutter(), d.blowOff = 2.6, d.catalyst = 0.78, d.compression = 8.5;
    d.front[0].area = d.front[1].area = 26, d.rear[0].area = d.rear[1].area = 26, d.middle.area = 40, d.tail.area = 40;
    return d;
}

Description Tdi19() { // 1.9 four, 1-3-4-2, direct injection
    Description d;
    d.diesel = true, d.cylinders = 4, d.bore = 79.5, d.stroke = 95.5, d.compression = 19;
    d.firing = {0, 540, 180, 360}, d.bank = {0, 0, 0, 0};
    d.runner = {.20, .16, .17, .21};
    d.runnerArea = 9, d.exhaustValve = 6, d.intakeValve = 7;
    d.front[0] = d.front[1] = {.5, 20, 500}, d.rear[0] = d.rear[1] = {1.6, 20, 440};
    d.middle = {1.2, 20, 410}, d.tail = {.3, 20, 390};
    d.catalyst = .62, d.wool = .45, d.toneHz = 330;
    d.boost = 1.2, d.spool = 2100, d.lag = .3, d.whistleHz = 7600, d.whistle = 2.2, d.rush = 1;
    d.intakeLevel = .35, d.exhaustLevel = 6, d.blockLevel = 2.5;
    d.idle = 850, d.limit = 4700, d.seed = 3;
    return d;
}

Description BmwM57() { // 3.0 six-cylinder diesel of the 330d
    Description d = BmwM54();
    d.diesel = true, d.bore = 84, d.stroke = 90, d.compression = 17;
    d.bank = {0, 0, 0, 0, 0, 0};
    d.runner = {.26, .20, .15, .15, .20, .26};
    d.runnerArea = 10;
    d.front[0] = d.front[1] = {.5, 28, 500}, d.rear[0] = d.rear[1] = {1.6, 28, 440};
    d.middle = {1.2, 30, 410}, d.tail = {.35, 30, 390};
    d.catalyst = .62, d.wool = .45, d.toneHz = 330;
    d.boost = 1.3, d.spool = 2200, d.lag = .35, d.whistleHz = 6200, d.whistle = 1.8, d.rush = 1;
    d.intakeLevel = .35, d.exhaustLevel = 5, d.blockLevel = 2;
    d.idle = 720, d.limit = 4600, d.seed = 9;
    return d;
}

// Two valves a cylinder, a carburettor or two and a cast manifold: no cylinder gets quite what its neighbour gets, and their pulses
// reach the pipe one by one instead of melting into a note. A deep, broken rumble.
static void Rumble(Description& d, int cylinders) {
    static constexpr double kApart[6] = {1.42, 0.55, 0.80, 1.28, 0.62, 1.15};
    if (cylinders <= 4) std::fill(d.bank.begin(), d.bank.end(), 0); // one log for them all
    for (size_t i = 0; i < d.runner.size(); i++) d.runner[i] *= kApart[i % 6];
    d.exhaustValve *= 0.85, d.intakeValve *= 0.8, d.exhaustCloses -= 10, d.intakeOpens += 8; // one valve for each job, and a mild camshaft
    d.uneven = 0.32, d.rough = 0.14;
    d.toneHz *= 0.78, d.noise *= 1.2, d.intakeLevel *= 1.4;
}

// The families above, scaled to the engine at hand: the lengths of the pipes set the character, the areas follow the size.
Description DescriptionOf(const Car& car) {
    std::string kind;
    int n = 0;
    for (char x : car.layout) (x >= '0' && x <= '9') ? void(n = n * 10 + (x - '0')) : void(kind += x);
    const bool rotary = kind == "Rotor" || kind == "Rotar", flat = kind == "Boxer", vee = kind == "V" || kind == "W";
    if (n < 1 || n > 16 || (rotary && n > 4)) { // the tables do not say: by its size, else a racing engine
        n = car.cc > 0 && car.cc < 2600 ? 4 : car.boost > 0 ? 6 : 8, kind = n == 4 ? "L" : "V";
        return DescriptionOf([&] { Car known = car; known.layout = kind + std::to_string(n); return known; }());
    }
    const int cylinders = rotary ? 2 * n : n; // each rotor fires once a turn of the shaft
    const double each = car.cc > 300 && car.cc < 9000 && !rotary ? double(car.cc) / n : rotary ? 654 : car.racing ? 450 : 420; // cm3
    const bool rally = car.racing && car.boost > 0.05 && !car.diesel && !flat && !rotary && n == 4;
    const Car::Own own = rally ? Car::kNone : car.own;
    Description d = own == Car::kJz ? ToyotaJz() : own == Car::kRb ? NissanRb() : own == Car::k4a ? Toyota4a() : own == Car::kB16 ? HondaB16() : own == Car::kEvo2 ? Mercedes16v() : own == Car::k13b ? Mazda13b() : own == Car::kAlfaV6 ? AlfaV6() : rally ? RallyFour() : car.sr20 ? NissanSr20() : car.ownM54 ? BmwM54() : car.diesel ? cylinders >= 5 ? BmwM57() : Tdi19() : flat && n == 4 ? SubaruBoxer()
                  : vee && n == 8 && car.limit < 8000 ? CrossplaneV8() : cylinders >= 5 ? BmwM54() : FourInLine();
    const Description family = d;
    const double was = kPi / 4 * d.bore * d.bore * d.stroke / 1000, scale = each / was, size = each * cylinders / (was * d.cylinders);
    d.bore *= std::cbrt(scale), d.stroke *= std::cbrt(scale), d.cylinders = cylinders;
    if (int(family.firing.size()) != cylinders) {
        d.firing.clear(), d.bank.clear(), d.runner.clear();
        const double apart = cylinders == 1 ? 720 : 720.0 / cylinders;
        for (int i = 0; i < cylinders; i++) {
            d.firing.push_back(std::fmod(i * apart, 720));
            // A vee's banks take turns; a straight engine's two halves of the manifold as well.
            d.bank.push_back(vee || flat || (!car.diesel && cylinders >= 4) ? i % 2 : 0);
            d.runner.push_back(family.runner[size_t(i) % family.runner.size()]);
        }
    } else if (!car.ownM54 && vee && n == 6) {
        d.firing = {0, 240, 480, 120, 360, 600}, d.bank = {0, 0, 0, 1, 1, 1};
    } else if (flat && n == 6) {
        d.firing = {0, 240, 480, 120, 360, 600}, d.bank = {0, 0, 0, 1, 1, 1}, d.runner = {.42, .45, .40, .44, .41, .46};
    }
    if (rotary && own != Car::k13b) { // ports instead of valves: wide open at once, short runners, hot and hardly silenced
        d.exhaustOpens = 105, d.exhaustCloses = 395, d.intakeOpens = 335, d.intakeCloses = 600, d.compression = 9;
        for (double& r : d.runner) r *= 0.55;
        d.wool = .22, d.silencerHz = 2000, d.toneHz = 560;
    }
    if (car.twoValve && !rally && !car.diesel && !rotary) Rumble(d, cylinders);
    uint32_t dice = car.seed * 2654435761u ^ 0x9E3779B9u;
    const auto vary = [&](double by) {
        if (rally || car.sr20 || own != Car::kNone) by *= 0.25; // the character hangs on these lengths
        dice ^= dice << 13, dice ^= dice >> 17, dice ^= dice << 5;
        return 1 + by * (double(dice % 2001) / 1000 - 1);
    };
    const double revs = std::sqrt(std::clamp(double(car.limit), 2500.0, 14000.0) / family.limit), port = std::pow(scale, 0.67) * revs;
    d.exhaustValve *= port, d.intakeValve *= port, d.runnerArea *= port;
    const double pipe = std::clamp(std::pow(size, 0.6) * revs, 0.4, 3.0);
    for (Pipe* p : {&d.front[0], &d.front[1], &d.rear[0], &d.rear[1], &d.middle, &d.tail}) p->area *= pipe, p->length *= car.ownM54 ? 1 : vary(0.14);
    d.chamberArea *= pipe, d.chamberA *= car.ownM54 ? 1 : vary(0.18), d.chamberB *= car.ownM54 ? 1 : vary(0.18);
    if (!car.ownM54) for (double& r : d.runner) r *= vary(0.08);
    d.idle = std::max(car.idle, 250), d.limit = car.limit, d.seed = car.seed | 1;
    d.tunedEcu = car.tunedEcu || car.racing;
    const double open = rally ? 0 : car.racing ? 1 : std::clamp(car.exhaustStage, 0, 3) / 3.0; // a freer silencer
    d.wool *= 1 - 0.55 * open, d.silencerHz *= 1 + 1.6 * open, d.toneHz *= 1 + 0.7 * open;
    if (open > 0.5) d.catalyst = std::max(d.catalyst, 0.75 + 0.2 * open);
    d.vtec = rotary || car.diesel ? 0 : std::min(car.vtec, std::max(car.limit, 1)); // switched off, it is set past every speed
    if (car.carburettors > 0 && !car.diesel && !rotary) d.overrun = 0.12 + 0.0022 * std::min(car.carburettors, 100);
    if (car.howlHz > 0) d.resonatorHz = car.howlHz, d.resonator = 0.4, d.loudness = 0.8;
    if (car.diesel) d.loudness = 0.75; // its deep notes carry it already
    d.boost = 0, d.blowOff = 0;
    if (car.boost > 0.05) {
        d.boost = std::min(car.boost, 2.5), d.catalyst *= rally || car.sr20 || own != Car::kNone ? 1 : 0.88;
        d.spool = car.limit * (car.diesel ? 0.46 : car.bigTurbo ? 0.62 : car.smallTurbo ? 0.42 : 0.52);
        d.lag = car.bigTurbo ? 0.5 : car.smallTurbo ? 0.22 : 0.35;
        if (!car.diesel) d.compression = std::min(d.compression, 9.0), d.whistleHz = car.bigTurbo ? 4600 : car.smallTurbo ? 7200 : 6000;
        d.whistle = !car.player ? 0 : car.diesel ? d.whistle : car.bigTurbo ? 0.25 : car.smallTurbo ? 1.6 : 0.8;
        d.rush = !car.player ? 0 : car.diesel ? d.rush : car.bigTurbo ? 1 : 0.4;
        d.whistle *= 0.42, d.rush *= 0.42; // every spool was too loud beside its engine
        if (car.player && car.diesel) d.valve = Owl(car.turbo == Car::kRace ? 1 : car.turbo == Car::kFlutter ? 2 : 0), d.blowOff = 1;
        if (car.player && !car.diesel) {
            switch (car.turbo) {
                case Car::kFactory: break; // the valve the game has always had (race_audio.cpp)
                case Car::kSport: d.valve = Long(), d.blowOff = 0.6; break;
                case Car::kRace: d.valve = SingingFlutter(), d.blowOff = 1.0; break;
                case Car::kFlutter: case Car::kRacingCar: d.valve = rally ? RallySurge() : Surge(), d.blowOff = rally ? 5.5 : 4.65; break;
            }
            if (car.breathThenSurge && (car.turbo == Car::kRace || car.turbo == Car::kFlutter)) d.valve = BreathThenSurge(), d.blowOff = 2.2;
        }
    }
    return d;
}

std::vector<std::vector<float>> FuelShots(const Description& of) {
    Description d = of;
    d.boost = 0, d.overrun = 0;
    uint32_t dice = d.seed * 2654435761u ^ 0x5CA2Bu;
    const auto random = [&] { return dice ^= dice << 13, dice ^= dice >> 17, dice ^= dice << 5, double(dice % 100001) / 100000; };
    std::vector<std::vector<float>> shots;
    const Engine quiet(d); // turning without fuel; the same one with a shot in its pipes, less this one, is the shot alone
    for (int shot = 0; shot < kMutters + kThuds + 1; shot++) {
        const bool mutter = shot < kMutters, bang = shot == kMutters + kThuds;
        const size_t frames = size_t(kRate * (mutter ? 0.42 : bang ? 0.50 : 0.30));
        std::vector<float> fire[2] = {std::vector<float>(frames), std::vector<float>(frames)};
        // Gas in a pipe burns, it does not explode: the pressure takes a millisecond or more to rise and several to go.
        const auto burn = [&](double at, double size, double rise, double fall, double behind) {
            double rough = 0;
            for (size_t i = size_t(at * kRate); i < frames; i++) {
                const double t = double(i) / kRate - at, p = size * (1 - std::exp(-t / rise)) * std::exp(-t / fall);
                rough += 0.05 * (2 * random() - 1 - rough);
                const float v = float(p * (1 + 1.6 * rough));
                fire[0][i] += v * float(1 - behind), fire[1][i] += v * float(behind);
            }
        };
        if (mutter) { // brr-b-brp: what one cylinder left lights the next one's
            double at = 0.002;
            for (int k = 0, n = 2 + shot; k < n; k++) burn(at, 0.22 + 0.30 * random(), 0.0030 + 0.0025 * random(), 0.007 + 0.006 * random(), 0.1), at += 0.022 + 0.050 * random();
        } else if (bang) burn(0.002, 1.5, 0.0016, 0.016, 0.45), burn(0.050, 0.5, 0.004, 0.014, 0.2);
        else {
            burn(0.002, 0.65 + 0.2 * random(), 0.0026 + 0.0012 * random(), 0.012 + 0.006 * random(), 0.15 + 0.1 * random());
            if (random() < 0.6) burn(0.035 + 0.04 * random(), 0.25, 0.004, 0.009, 0.1);
        }
        std::vector<float> with(frames), without(frames);
        Engine loud = quiet, still = quiet;
        for (Engine* e : {&loud, &still}) e->Render(d.limit * 0.45, 0, false, with.data(), 2000);
        for (int k = 0; k < 2; k++) loud.fire[k] = fire[k];
        loud.Render(d.limit * 0.45, 0, false, with.data(), frames), still.Render(d.limit * 0.45, 0, false, without.data(), frames);
        float soft = 0;
        for (size_t i = 0; i < frames; i++) soft += 0.16f * (with[i] - without[i] - soft), with[i] = soft; // a thump, not a crack
        shots.push_back(std::move(with));
    }
    for (int spit = 0; spit < kSpits; spit++) { // back through an open intake valve and out of the trumpet: a sneeze, all air, with the note of the short pipe
        std::vector<float> x(size_t(kRate * 0.24));
        const double hz = 343 / (4 * (0.20 + 0.22 * random())), hold = 0.022 + 0.014 * random(), fall = 0.026 + 0.014 * random();
        double low = 0, mid = 0, air = 0, body = 0, bodyV = 0;
        for (size_t i = 0; i < x.size(); i++) {
            const double t = double(i) / kRate, p = (1 - std::exp(-t / 0.0025)) * (t < hold ? 1 : std::exp(-(t - hold) / fall));
            const double push = t < 0.004 ? std::sin(kPi * t / 0.004) : 0, white = 2 * random() - 1;
            const double f = 2 * kPi * (450 + 950 * p) / kRate; // the more pressure, the brighter
            low += f * mid, mid += f * (white * p - low - 0.9 * mid);
            air += 0.5 * (white * p - air);
            const double w = 2 * kPi * hz / kRate;
            bodyV += w * (push * 1.6 + 0.5 * white * p - body - 0.35 * bodyV), body += w * bodyV;
            x[i] = float(1.1 * mid + 0.13 * air + 0.22 * body);
        }
        shots.push_back(std::move(x));
    }
    for (auto& x : shots) {
        float peak = 1e-6f;
        for (float v : x) peak = std::max(peak, std::abs(v));
        const size_t fade = std::min<size_t>(1500, x.size());
        for (size_t i = 0; i < x.size(); i++) x[i] *= (x.size() - i < fade ? float(x.size() - i) / float(fade) : 1.0f) / peak;
    }
    return shots;
}

void Engine::Level() {
    levels_.fill(1), turboShare_ = 0;
    std::vector<float> run(size_t(kRate * 0.12));
    const Engine kept = *this;
    bigCam = 1; // measured on the big cams, so that the small ones stay the quieter ones
    std::array<double, kLevels> wanted;
    double all = 0;
    for (size_t i = 0; i < kLevels; i++) {
        spin_ = 0.9f, boost_ = float(0.8 * d_.boost);
        Render(d_.limit * kLevelAt[i], 1, true, run.data(), run.size() / 2); // the pipes fill
        Render(d_.limit * kLevelAt[i], 1, true, run.data(), run.size());
        // Loudness as the ear weighs it, roughly: the lowest notes count for little.
        double sum = 0, low = 0;
        for (float x : run) {
            low += 0.055 * (x - low);
            const double heard = x - low;
            sum += heard * heard + 0.06 * low * low;
        }
        wanted[i] = std::log(kLoudness[i] * d_.loudness / std::max(std::sqrt(sum / double(run.size())), 1e-5));
        all += wanted[i] / kLevels;
    }
    double cams[2] = {};
    for (const int big : {0, 1}) // where the pipes sing on the small cams the change would go unheard: 3 dB at least
        if (d_.vtec) {
            bigCam = float(big);
            Render(d_.vtec, 1, true, run.data(), run.size());
            Render(d_.vtec, 1, true, run.data(), run.size());
            for (float x : run) cams[big] += x * x;
        }
    *this = kept;
    if (d_.vtec && cams[0] > 0) smallShare_ = float(std::clamp(std::sqrt(cams[1] / cams[0]) / 1.41, .5, 1.));
    turboShare_ = float(std::clamp(kTurboLevel * d_.loudness / std::exp(all), 0.1, 10.0)); // the turbos are described against the M54
    // Where the pipes happen to sing in tune an engine may be louder, though not by all of it.
    for (size_t i = 0; i < kLevels; i++) levels_[i] = float(std::exp(std::clamp(all + 0.65 * (wanted[i] - all), -3.0, 6.0)));
}

float Engine::LevelNow() const {
    const double at = rpm_ / d_.limit;
    if (at <= kLevelAt[0]) return levels_[0];
    for (size_t i = 1; i < kLevels; i++)
        if (at < kLevelAt[i]) return levels_[i - 1] + float((at - kLevelAt[i - 1]) / (kLevelAt[i] - kLevelAt[i - 1])) * (levels_[i] - levels_[i - 1]);
    return levels_[kLevels - 1];
}

} // namespace gt2::audio::computed

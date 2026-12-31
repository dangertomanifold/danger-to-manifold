#pragma once
// What the exhaust of the player's car smokes, one 30 Hz step at a time: a worn turbo's seals and worn rings
// let oil through, most of all when the throttle closes and the intake pulls; a diesel past its smoke limit blows soot.
// The smoke map (dyno::Map::smoke) blows it on purpose, whatever the map under it does.
// And the joke: a tired engine at full throttle near the limiter raises the laptop's warning from The Fast and the Furious.
#include <algorithm>

#include "gt2formats/car_wear.h"

namespace gt2 {

class ExhaustSmoke {
public:
    static constexpr float kMostSoot = 1.6f;
    float oil = 0, soot = 0; // 0..1, a smoke map's soot up to kMostSoot

    // `afr` of the player's own map at this speed and full load, without the smoke map; 0 = unknown.
    void Step(const wear::Wear& wear, bool turbo, bool diesel, float load, float revs, float afr, int smoke = 0, bool shifting = false) {
        const auto part = [](double worn) { return worn <= .25 ? 0.f : .3f + .7f * float(std::min(1.0, (worn - .25) / .45)); }; // plain to see from 25 % on, all of it at 70 %
        const float seals = turbo ? part(wear.turbo) : 0, rings = part(wear.engine);
        pull_ = load > .5f ? std::min(1.f, pull_ + .05f) : pull_; // it has to have worked before
        const bool lift = load < .1f && pull_ > .3f && revs > .35f;
        const float want = lift ? 1.5f * std::max(seals, .85f * rings) * pull_ : std::max(.45f * seals * (.4f + .6f * load), rings * (.22f + .70f * load * std::min(1.f, .35f + revs)));
        if (load < .1f) pull_ = std::max(0.f, pull_ - .018f);
        oil += (want - oil) * (want > oil ? .35f : .12f);
        float black = 0;
        if (diesel) {
            if (load > .5f && afr > 0) black = std::clamp((18.2f - afr) / 3.2f, 0.f, 1.f) * load;
            if (load - before_ > .25f) tip_ = 1; // the turbo is still asleep
            black = std::max(black, .45f * tip_ * load);
            tip_ *= .86f;
            if (smoke) { // light: a cloud when the pedal goes down and after a shift, then a haze; strong: thick all the time, most from low revs
                const bool again = shifting_ && !shifting && load > .3f;
                if (load - before_ > .2f || again) burst_ = std::max(burst_, smoke == 2 ? .35f + .85f * std::clamp(1 - revs, 0.f, 1.f) : .75f);
                black = std::max(black, std::min(kMostSoot, (smoke == 2 ? .95f : .31f) * std::clamp((load - .08f) / .45f, 0.f, 1.f) + burst_ * load));
                burst_ *= .95f;
            }
            black = std::max(black, puff_);
            puff_ = puff_ > .05f ? puff_ * .7f : 0;
        }
        shifting_ = shifting;
        before_ += (load - before_) * .25f;
        soot += (black - soot) * .3f;
    }
    void Puff(float size) { puff_ = std::max(puff_, size); } // a diesel's pop throws out soot, not a flame
    void Reset() { *this = {}; }

private:
    float pull_ = 0, before_ = 0, tip_ = 0, burst_ = 0, puff_ = 0;
    bool shifting_ = false;
};

class ManifoldWarning {
public:
    static constexpr int kShown = 135; // steps: 4.5 s, then quiet for 14 s with a half worn part, 4 s with a finished one
    void Step(const wear::Wear& wear, bool turbo, float load, float revs, bool overheated = false) { // or knocking on and on: engine_heat.h
        const double worn = std::max(wear.engine, turbo ? wear.turbo : 0.0);
        if (overheated && !shown_ && pause_ > 240) pause_ = 240;
        if (shown_ > 0) { if (--shown_ == 0) pause_ = int(120 + 600 * std::clamp(1 - worn, 0.0, .5)); return; }
        if (pause_ > 0) { pause_--; return; }
        const bool danger = (worn >= .5 && load > .8f && revs > .75f) || (overheated && load > .5f);
        if (danger && ++held_ >= 8) shown_ = kShown, held_ = 0;
        else if (!danger) held_ = 0;
    }
    bool Shown() const { return shown_ > 0; }
    void Reset() { *this = {}; }

private:
    int held_ = 0, shown_ = 0, pause_ = 0;
};

} // namespace gt2

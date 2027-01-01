#pragma once
namespace gt2view {
struct HudVisibility {
    bool map = true, lap = true, records = true, gauges = true, turbo = true, tyres = true;
    bool mirror = true, countdown = true, warnings = true, messages = true, replay = true, movieHint = true, meters = false;
    bool lapDelta = true;       // the live difference to the best lap, over our rev counter
    bool e46Gauges = true;      // our gauges in the style of the BMW E46, else the one rev counter with figures
    bool periodGauges = true;   // our gauges in the style of the car's decade, for cars from before 2000
    int gaugeSurround = 1;      // of the clusters of single models: 0 = the dials alone and larger, 1 = the road shows through what is round them, 2 = all of it
    int gaugeSize = 80;         // percent, of our gauges in the right corner
    bool classicGauges = false; // the original rev counter and turbo gauge instead of race_gauges.h
    bool classicSmoke = false;  // the original's tyre smoke instead of smoke.h
};
}

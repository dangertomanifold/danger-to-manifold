#pragma once
// The banner of the settings turned at the wheel (dyno::Trim): the chosen one lit between its neighbours, and what the engine makes of them.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

#include "gt2formats/dyno_tune.h"
#include "notice_board.h"

namespace gt2game {

enum TrimItem { kTrimScanner, kTrimMap, kTrimAntilag, kTrimTcs, kTrimPops, kTrimValve, kTrimColour, kTrimLights, kTrimItems };
enum { kPanelGauges = kTrimItems, kPanelSize, kPanelItems }; // only on the panel of the pause: the set of gauges and how large they are
constexpr int kGaugeColours = 5; // of the boost and AFR gauges: as made, or one colour for all of it

// What can be turned on this car, and how it was set up.
struct TrimSetup {
    std::array<bool, kTrimItems> has{};
    std::vector<uint8_t> tcsGains; // CarParams::tcsFalloffGain10 of each position
    int tcs = 0;                   // the position it started the race with, 0 = off
    bool valve = true;             // of the exhaust, open at the start
    int colour = 0;                // the gauges' and the headlights now: not the car's, so no trims
    bool lights = false;
    bool clearing = false;         // the scanner is at work
    const char* oneMap = nullptr;  // why there is nothing to choose from under MAP
    int gaugeSet = -1;             // GaugeKind, when the car has more than one
    int gaugeSize = 0;             // percent, 0 = not to be set here
    bool capped = false;           // an event's power limit: no map gives more
    bool Maps() const { return has[kTrimMap] && !oneMap; }
    int Count() const { return int(std::ranges::count(has, true)); }
    int Tcs(const gt2::dyno::Trim& trim) const { return trim.tcs >= 0 ? trim.tcs : tcs; }
};

// One step up or down. The engine's own settings need its parts and map, the traction control does not.
inline gt2::dyno::Trim TurnedTrim(gt2::dyno::Trim trim, const TrimSetup& setup, const std::pair<gt2::dyno::Parts, gt2::dyno::Map>* tune, int item, int by) {
    namespace dyno = gt2::dyno;
    if (!by) return trim;
    if (item == kTrimTcs) {
        const int from = setup.Tcs(trim), top = int(setup.tcsGains.size()), step = std::max(1, top / 10); // the garage's 50 positions in ten steps: off, 1, 5, 10...
        const int to = by > 0 ? std::min(top, from ? (from / step + 1) * step : 1) : from <= 1 ? 0 : std::max(1, ((from + step - 1) / step - 1) * step);
        if (to != from) trim.tcs = to;
        return trim;
    }
    if (item == kTrimValve) {
        if (const int now = trim.valve >= 0 ? trim.valve : setup.valve; now != (by > 0)) trim.valve = by > 0;
        return trim;
    }
    if (!tune || item > kTrimPops || item == kTrimScanner || (item == kTrimMap && setup.oneMap)) return trim;
    const auto& [parts, map] = *tune;
    const dyno::Map now = dyno::Trimmed(map, parts, trim);
    const auto level = [&](int own, int& setting) { if (const int to = std::clamp(own + by, 0, 2); to != own) setting = to; };
    switch (item) {
    case kTrimMap: { // up is more power; past the ones the car does not have
        const auto* const end = std::end(dyno::kModeOrder);
        const auto* at = std::find(std::begin(dyno::kModeOrder), end, now.mode);
        do at += by > 0 ? 1 : at == std::begin(dyno::kModeOrder) ? end - at : -1; while (at != end && !dyno::HasMode(map, *at));
        if (at != end) trim.mode = *at, trim.boost = trim.ignition = trim.fuel = 0;
        break;
    }
    case kTrimAntilag: level(now.antilag, trim.antilag); break;
    case kTrimPops:
        if (const int own = dyno::Overrun(now), to = dyno::OverrunStep(own, by, parts.diesel); to != own) trim.pops = dyno::PopsOf(to), trim.overrun = to;
        break;
    }
    return trim;
}

struct TrimText {
    std::vector<std::pair<std::string, bool>> items; // the text, chosen
    std::string detail;
    bool warning = false;
    std::string Key() const {
        std::string key = detail;
        for (const auto& [text, chosen] : items) key += (chosen ? ">" : "|") + text;
        return key;
    }
};

inline TrimText TrimTextOf(const TrimSetup& setup, const std::pair<gt2::dyno::Parts, gt2::dyno::Map>* tune, const gt2::dyno::Trim& trim, int item) {
    namespace dyno = gt2::dyno;
    TrimText out;
    char text[64];
    const auto add = [&](int which) { if (setup.has[size_t(which)]) out.items.push_back({text, item == which}); };
    const auto tcs = [&] {
        if (const int level = setup.Tcs(trim)) std::snprintf(text, sizeof text, "TCS %d", level);
        else std::snprintf(text, sizeof text, "TCS OFF");
        add(kTrimTcs);
    };
    std::snprintf(text, sizeof text, setup.clearing ? "CLEARING..." : "CLEAR CODE"), add(kTrimScanner);
    if (tune) {
        const auto& [parts, map] = *tune;
        const dyno::Map now = dyno::Trimmed(map, parts, trim);
        double power = 0, knock = 0, duty = 0, lean = 0;
        for (int z = 1; z < dyno::kZones; z++) { // a race stays above the lowest one
            const auto r = dyno::Read(parts, now, parts.ZoneRpm(z), dyno::RaceHeat(now));
            if (z > 1) power += dyno::TrimPower(parts, map, trim, parts.ZoneRpm(z)) / (dyno::kZones - 2);
            knock = std::max(knock, dyno::RaceKnock(parts, now, z)), duty = std::max(duty, r.injectorDuty), lean = std::max(lean, r.afr);
        }
        static constexpr const char *kAntilag[] = {"OFF", "LIGHT", "RALLY"};
        std::snprintf(text, sizeof text, "MAP %s", setup.oneMap ? "FIXED" : dyno::ModeName(now)), add(kTrimMap);
        std::snprintf(text, sizeof text, "ANTILAG %s", kAntilag[now.antilag]), add(kTrimAntilag);
        const bool knocks = knock > dyno::kKnockShown, thin = !parts.diesel && lean > dyno::kLeanAfr;
        const char* const state = knocks ? "The engine will knock" : duty > 1 ? "Injectors maxed" : thin ? "Too lean, wears the engine" : now.antilag == 2 ? "Wears the turbo" : parts.diesel ? "All good" : "No knock";
        out.warning = knocks || duty > 1 || thin;
        const int change = int(std::lround((power - 1) * 100));
        if (change) std::snprintf(text, sizeof text, "Power %+d%%     %s", change, state);
        else std::snprintf(text, sizeof text, "Power as mapped     %s", state);
        out.detail = text;
        if (item == kTrimMap && !out.warning) {
            static constexpr const char* kSays[dyno::kModes] = {"Your own map", "Safe for a whole race", "Saves fuel", "Runs hot, wears the engine fast, burns a lot"};
            const char* const says = setup.capped && now.mode != dyno::kEco ? "Power limit on: no map gives more than it" : kSays[!now.sets && now.mode == dyno::kWhole ? int(dyno::kAggressive) : now.mode];
            if (change) std::snprintf(text, sizeof text, "Power %+d%%     %s", change, says);
            else std::snprintf(text, sizeof text, "%s", says);
            out.detail = text;
        }
        tcs();
        const int late = dyno::Overrun(now);
        if (parts.diesel) late ? std::snprintf(text, sizeof text, "POST-INJ. %d", dyno::PostLevel(late)) : std::snprintf(text, sizeof text, "POST-INJ. OFF");
        else if (late) std::snprintf(text, sizeof text, "OVERRUN %d°", late);
        else std::snprintf(text, sizeof text, "OVERRUN OFF");
        add(kTrimPops);
        if (item == kTrimPops && parts.diesel && !out.warning) out.detail = late > dyno::kStrongOverrun ? "Clouds of soot, hot exhaust, wears the turbo" : late ? "Thuds and soot, hotter, burns more fuel" : "Quiet and clean off the throttle";
        else if (item == kTrimPops && !out.warning) out.detail = dyno::Overrun(now) > dyno::kStrongOverrun ? "Loud bangs, hot exhaust, wears faster" : dyno::Overrun(now) ? "Bangs off the throttle, heats the exhaust" : "Quiet off the throttle";
    } else {
        std::snprintf(text, sizeof text, "MAP FIXED"), add(kTrimMap);
        tcs();
    }
    if (item == kTrimMap && setup.oneMap) out.warning = false, out.detail = setup.oneMap;
    const bool open = trim.valve >= 0 ? trim.valve != 0 : setup.valve;
    static constexpr const char* kColours[kGaugeColours] = {"STOCK", "RED", "GREEN", "BLUE", "AMBER"};
    std::snprintf(text, sizeof text, "EXHAUST %s", open ? "OPEN" : "CLOSED"), add(kTrimValve);
    std::snprintf(text, sizeof text, "GAUGES %s", kColours[std::clamp(setup.colour, 0, kGaugeColours - 1)]), add(kTrimColour);
    std::snprintf(text, sizeof text, "LIGHTS %s", setup.lights ? "ON" : "OFF"), add(kTrimLights);
    if (item >= kTrimValve) out.warning = false, out.detail = item == kTrimLights ? "Headlights" : item == kTrimColour ? "The boost and AFR gauges" : open ? "Loud and sharp" : "Quiet";
    if (item == kTrimScanner) out.warning = false, out.detail = setup.clearing ? "The limp mode ends in a moment" : "OBD scanner: up or down clears the code and the limp mode";
    if (item == kTrimTcs) out.warning = false, out.detail = setup.Tcs(trim) ? "Cuts the power when the wheels spin" : "No help when the wheels spin";
    return out;
}

// The chosen one large in the middle, readable at speed; its neighbours small on both sides, as many as fit.
inline std::vector<uint32_t> TrimBoard(const TrimText& t) {
    page::Canvas board;
    const auto &f = page::font::kSmall, &large = page::font::kMedium;
    constexpr int gap = 24, middle = gt2view::Hud::kBannerW / 2, edge = 12;
    const auto chosen = std::ranges::find_if(t.items, [](const auto& item) { return item.second; });
    if (chosen != t.items.end()) {
        const int half = page::Canvas::Width(large, chosen->first) / 2, y = 2 + (large.height - f.height) / 2;
        board.Text(large, middle, 2, chosen->first, page::kMain, 1);
        int left = middle - half - gap, right = middle + half + gap;
        for (auto it = chosen; it != t.items.begin();) {
            const int width = page::Canvas::Width(f, (--it)->first);
            if (left - width < edge) break;
            board.Text(f, left - width, y, it->first, page::kDim), left -= width + gap;
        }
        for (auto it = chosen + 1; it != t.items.end(); ++it) {
            const int width = page::Canvas::Width(f, it->first);
            if (right + width > gt2view::Hud::kBannerW - edge) break;
            board.Text(f, right, y, it->first, page::kDim), right += width + gap;
        }
    }
    board.Text(f, middle, gt2view::Hud::kBannerH - f.height - 1, t.detail, t.warning ? page::kWarn : page::kText, 1);
    return BannerPixels(board);
}

// The D-pad's sign, always on the display of a car with something to set: the pad and what it stands on, dim until it is used.
struct TrimTag {
    std::vector<uint32_t> px; // gt2view::kPadTagW x kPadTagH
    int width = 0;
};
inline TrimTag TrimTagOf(const TrimText& t, bool lit) {
    constexpr int w = gt2view::kPadTagW, h = gt2view::kPadTagH;
    const auto chosen = std::ranges::find_if(t.items, [](const auto& item) { return item.second; });
    if (chosen == t.items.end()) return {};
    page::Canvas board;
    const auto& f = page::font::kSmall;
    const uint32_t pad = lit ? page::kText : page::kDim, words = !lit ? page::kDim : t.warning ? page::kWarn : page::kMain;
    const int c = h / 2;
    board.Box(c - 7, c - 23, 14, 46, pad), board.Box(c - 23, c - 7, 46, 14, pad); // the cross
    for (int i = 0; i < 5; i++) { // its arrows, cut out
        board.Box(c - i, c - 20 + i, 2 * i + 1, 1, page::kBack), board.Box(c - i, c + 20 - i, 2 * i + 1, 1, page::kBack);
        board.Box(c - 20 + i, c - i, 1, 2 * i + 1, page::kBack), board.Box(c + 20 - i, c - i, 1, 2 * i + 1, page::kBack);
    }
    board.Text(f, h, (h - f.height) / 2, chosen->first, words);
    TrimTag out{std::vector<uint32_t>(size_t(w) * h), std::min(w, h + page::Canvas::Width(f, chosen->first) + 16)};
    for (int y = 0; y < h; y++)
        for (int x = 0; x < out.width; x++) {
            const uint32_t from = board.px[size_t(y) * page::Canvas::W + size_t(x)];
            const double r = 14, dx = std::max({r - x - .5, x + .5 - (out.width - r), 0.0}), dy = std::max({r - y - .5, y + .5 - (h - r), 0.0}); // round corners
            const uint32_t alpha = uint32_t(std::lround((from == page::kBack ? 0x90 : lit ? 0xFF : 0xC8) * std::clamp(r - std::hypot(dx, dy) + .5, 0.0, 1.0)));
            out.px[size_t(y) * w + size_t(x)] = (from == page::kBack ? 0x080808u : from & 0xFFFFFFu) | alpha << 24;
        }
    return out;
}

} // namespace gt2game

#include "platform/input/wheel.h"
#include <algorithm>

namespace gt2::input::wheel {
void ShifterSetup::Start(const DeviceState& device, int gears) {
    device_ = device.id; neutral_ = device.buttons; gears_ = std::clamp(gears, 1, 7);
    step_ = 0; candidate_ = -1; stable_ = 0; release_ = false;
    learned_.fill(-1); error_.clear();
}
void ShifterSetup::Sample(const DeviceState* d) {
    if (Complete()) return;
    if (!d || !d->online || d->id != device_) {
        stable_ = 0; candidate_ = -1; error_ = "Reconnect the shifter to continue"; return;
    }
    error_.clear();
    int active = -1, count = 0;
    for (int b = 0; b < std::min(d->buttonCount, 128); ++b) if (d->buttons[b] && !neutral_[b]) { active = b; ++count; }
    if (release_) {
        if (count == 0) { release_ = false; ++step_; stable_ = 0; candidate_ = -1; }
        return;
    }
    if (count != 1) {
        stable_ = 0; candidate_ = -1;
        error_ = count > 1 ? "Several buttons active; check the shifter's PC mode" : "";
        return;
    }
    for (int i = 0; i < step_; ++i) if (learned_[i] == active) {
        error_ = "That gate was already learned. Select the shown gear"; stable_ = 0; return;
    }
    error_.clear();
    if (candidate_ != active) { candidate_ = active; stable_ = 0; }
    if (++stable_ >= 3) { learned_[step_] = active; release_ = true; }
}
bool ShifterSetup::ApplyTo(Settings& s) const {
    if (!Complete() || device_.empty()) return false;
    for (int i = 0; i < 7; ++i) s.buttons[Gear1 + i] = i < gears_ ? ButtonBinding{device_, learned_[i]} : ButtonBinding{};
    s.buttons[Reverse] = {device_, learned_[gears_]};
    s.gearbox = 2; s.automatic = false; s.autoGearbox = false;
    return true;
}

namespace {
const DeviceState* DeviceOf(const std::vector<DeviceState>& devices, const std::string& id) {
    for (const auto& d : devices) if (d.online && d.id == id) return &d;
    return nullptr;
}
int PastTheEnd(int raw) { return raw > 31000 ? 32767 : raw < -31000 ? -32768 : raw; } // a pedal that almost reaches the end of its axis does
}
void QuickSetup::Start(const std::vector<DeviceState>& devices) {
    *this = QuickSetup();
    start_ = devices;
}
void QuickSetup::Next(const std::vector<DeviceState>& devices) {
    step_ = Step(step_ + 1), start_ = devices, tracks_.clear(), progress_ = 0, still_ = 0;
}
void QuickSetup::Skip(const std::vector<DeviceState>& devices) {
    if (CanSkip()) Next(devices);
}
void QuickSetup::Sample(const std::vector<DeviceState>& devices) {
    if (step_ == Done) return;
    // A device that came while the question stood starts from where it is now.
    for (const auto& d : devices) if (d.online && !DeviceOf(start_, d.id)) start_.push_back(d);
    if (step_ == TurnLeft) {
        // The rim: a quarter of a turn to the left, and held there. Only wheels count, unless none of the devices is one.
        const bool wheels = std::any_of(devices.begin(), devices.end(), [](const auto& d) { return d.online && (d.driving || IsRacingDevice(d)); });
        int best = 0, axis = -1, sign = 0; const DeviceState* from = nullptr;
        for (const auto& d : devices) {
            const auto* s = DeviceOf(start_, d.id);
            if (!d.online || !s || (wheels && !d.driving && !IsRacingDevice(d))) continue;
            for (int a = 0; a < kAxes; ++a) {
                if (!d.available[a] || std::abs(s->axes[a]) > 24000) continue; // a released pedal rests at an end
                const int moved = d.axes[a] - s->axes[a];
                if (std::abs(moved) > best) best = std::abs(moved), axis = a, sign = moved < 0 ? -1 : 1, from = &d;
            }
        }
        constexpr int quarter = 5000; // of 900 degrees; less of a turn on a short rim
        progress_ = std::min(1.f, float(best) / quarter);
        if (!from || best < quarter) { still_ = 0; return; }
        if (++still_ < 8) return;
        axes_[Steering] = {from->id, axis, 0, sign < 0 ? -32768 : 32767, sign < 0 ? 32767 : -32768, 0, 100, 100};
        Next(devices);
        return;
    }
    if (step_ <= ClutchPedal) {
        AxisBinding found;
        if (Pedal(devices, found)) axes_[step_ == Gas ? Throttle : step_ == BrakePedal ? Brake : Clutch] = found, Next(devices);
        return;
    }
    for (const auto& d : devices) {
        auto* s = const_cast<DeviceState*>(DeviceOf(start_, d.id));
        if (!d.online || !s) continue;
        for (int b = 0; b < kButtons; ++b) {
            if (!d.buttons[b]) s->buttons[b] = false; // held since the last question: let go first
            if (!d.buttons[b] || s->buttons[b] || (b >= 128 && step_ < Confirm)) continue;
            const auto taken = std::any_of(buttons_.begin(), buttons_.end(), [&](const auto& o) { return o.button == b && o.device == d.id; });
            if (taken) continue;
            buttons_[size_t(step_ - PaddleUp)] = {d.id, b};
            Next(devices);
            return;
        }
    }
}
// A pedal pressed to the floor and let go. Which end is which follows from where it came back to, so a base that reports nothing
// until the first press is fine, too.
bool QuickSetup::Pedal(const std::vector<DeviceState>& devices, AxisBinding& out) {
    float best = 0;
    for (const auto& d : devices) {
        const auto* s = DeviceOf(start_, d.id);
        if (!d.online || !s) continue;
        for (int a = 0; a < kAxes; ++a) {
            if (!d.available[a] || (d.id == axes_[Steering].device && a == axes_[Steering].axis)) continue;
            auto track = std::find_if(tracks_.begin(), tracks_.end(), [&](const auto& t) { return t.device == d.id && t.axis == a; });
            if (track == tracks_.end()) track = tracks_.insert(tracks_.end(), {d.id, a, {s->axes[a]}});
            auto& seen = track->seen;
            seen.push_back(d.axes[a]);
            if (seen.size() > 1800) seen.erase(seen.begin() + 1, seen.begin() + 601);
            const auto [low, high] = std::minmax_element(seen.begin(), seen.end());
            const int range = *high - *low, now = seen.back();
            // An axis two pedals share: the one learned before keeps its half.
            const AxisBinding* other = nullptr;
            for (int t = Throttle; t < Clutch; ++t) if (axes_[t].axis == a && axes_[t].device == d.id) other = &axes_[t];
            if (other && std::abs(other->rest) > 12000) continue;
            // The first value may be a base that has not heard of its pedals yet: when it lies between the ends and is never seen again, it is no rest.
            const int first = seen.front();
            const bool middle = std::abs(first) < 12000;
            int rest = first;
            if (middle && std::abs(now - first) > 2500 && range > 40000) rest = std::abs(now - *low) < std::abs(now - *high) ? *low : *high;
            const int end = rest - *low > *high - rest ? *low : *high;
            const int travel = std::abs(end - rest);
            if (other && (end > rest) == (other->end > other->rest)) continue;
            const bool half = middle && rest == first;
            best = std::max(best, std::min(1.f, float(travel) / (half ? 16000.f : 26000.f)));
            if (travel < (half ? 16000 : 26000) || std::abs(now - rest) > travel / 12) continue;
            if (seen.size() < 12) continue;
            const auto [restLow, restHigh] = std::minmax_element(seen.end() - 12, seen.end());
            if (*restHigh - *restLow > travel / 25) continue; // still on its way
            out = {d.id, a, half ? rest : PastTheEnd(rest), PastTheEnd(end), 0, 3, 100, 100};
            return true;
        }
    }
    progress_ = best;
    return false;
}
bool QuickSetup::ApplyTo(Settings& s, const std::vector<DeviceState>& devices) const {
    if (step_ != Done || axes_[Steering].axis < 0 || axes_[Throttle].axis < 0 || axes_[Brake].axis < 0) return false;
    s.enabled = true, s.automatic = false, s.profile.clear();
    s.axes = axes_;
    s.useClutch = axes_[Clutch].axis >= 0;
    for (auto& b : s.buttons) b = {};
    for (auto& b : s.navigation) b = {};
    s.buttons[ShiftUp] = buttons_[0], s.buttons[ShiftDown] = buttons_[1];
    s.navigation[14] = buttons_[2], s.navigation[12] = buttons_[3];
    const DeviceState* wheel = DeviceOf(devices, axes_[Steering].device);
    // The rim's hat moves through the menus, as on every pad.
    const DeviceState* hat = wheel && wheel->hatCount > 0 ? wheel : nullptr;
    if (hat) for (int i = 0; i < 4; ++i) s.navigation[4 + i] = {hat->id, 128 + i};
    s.gearbox = buttons_[0].button >= 0 && buttons_[1].button >= 0 ? 1 : 0;
    s.autoGearbox = false;
    s.feedback = wheel && wheel->forceCapable, s.autoFeedback = false;
    UsualFeel(s, wheel ? DriveOf(*wheel) : Drive::Unknown);
    s.firstRig = false;
    return true;
}
}

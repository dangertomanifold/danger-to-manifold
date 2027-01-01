#include "platform/input/wheel.h"
#include "platform/input/input_diagnostics.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <fstream>
#include <mutex>
#include <sstream>
#include <thread>
#ifdef _WIN32
#define DIRECTINPUT_VERSION 0x0800
#include <windows.h>
#include <dinput.h>
#endif

namespace gt2::input::wheel {
namespace {
// What the motor needs to know, copied once a frame: its thread never touches the settings themselves.
struct Motor {
    WheelFeel feel;
    int gain = 0, damping = 0;
    AxisBinding axis;
    float turns = 1;   // the rim's whole rotation in shares of the car's lock
    float speed = 1;   // and in shares of 900 degrees, for the damping
    float sign = 1;
    bool on = false;
};
Motor MotorOf(const Settings& s) {
    Motor m;
    m.feel = s.feel, m.gain = s.gain, m.damping = s.damping, m.axis = s.axes[Steering];
    m.axis.deadzone = 0, m.axis.saturation = 100, m.axis.curve = 100;
    m.turns = float(s.steeringGeometry.wheelDegrees) / float(std::max(1, s.LockDegrees()));
    m.speed = float(s.steeringGeometry.wheelDegrees) / 900.f;
    m.sign = MotorSign(s);
    m.on = s.enabled && s.feedback && s.gain > 0;
    return m;
}
// The mixer and the rim's movement as the motor's thread follows them.
struct Hands {
    ForceMixer mixer;
    Motor motor;
    float at = 0, velocity = 0;
    bool known = false;
    float Mix(int raw, float dt) {
        const float now = motor.axis.Valid(true) ? motor.axis.Map(raw, true) : 0;
        if (known && dt > 0) velocity += (std::clamp((now - at) * motor.speed / dt, -20.f, 20.f) - velocity) * std::min(1.f, dt * 120);
        at = now, known = true;
        return motor.sign * mixer.Mix(dt, now * motor.turns, velocity, motor.feel, motor.gain, motor.damping);
    }
    void Lose() { known = false, velocity = 0; }
};
// GT2_TEST_WHEEL=<file>: a wheel that is not there, for checks without one. The file is read again every frame:
//   usb 046d c24f / name G29 / force 1 / buttons <count> / axes <eight values, x = none> / down <pressed buttons>
bool TestWheel(DeviceState& out) {
    static const char* path = std::getenv("GT2_TEST_WHEEL");
    if (!path) return false;
    std::ifstream file(path);
    if (!file) return false;
    DeviceState d;
    d.id = "test-wheel", d.name = "Test wheel", d.online = d.driving = true, d.hatCount = 1;
    std::string line, key;
    while (std::getline(file, line)) {
        std::istringstream in(line);
        if (!(in >> key)) continue;
        if (key == "usb") { unsigned v = 0, p = 0; in >> std::hex >> v >> p; d.vendor = uint16_t(v), d.product = uint16_t(p); }
        else if (key == "name") std::getline(in >> std::ws, d.name);
        else if (key == "force") in >> d.forceCapable;
        else if (key == "buttons") in >> d.buttonCount;
        else if (key == "axes") { std::string v; for (int i = 0; i < kAxes && in >> v; ++i) if (v != "x") d.available[i] = true, d.axes[i] = std::clamp(std::atoi(v.c_str()), -32768, 32767); }
        else if (key == "down") { int b; while (in >> b) if (b >= 0 && b < kButtons) d.buttons[b] = true; }
    }
    out = std::move(d);
    return true;
}
}
#ifdef _WIN32
std::string InstanceId(const void* value) {
    const GUID& g = *static_cast<const GUID*>(value);
    char text[40];
    std::snprintf(text, sizeof(text), "%08lx-%04x-%04x-%02x%02x-%02x%02x%02x%02x%02x%02x", g.Data1, g.Data2, g.Data3,
        g.Data4[0], g.Data4[1], g.Data4[2], g.Data4[3], g.Data4[4], g.Data4[5], g.Data4[6], g.Data4[7]);
    return text;
}
namespace {
const DWORD offsets[] = {DIJOFS_X, DIJOFS_Y, DIJOFS_Z, DIJOFS_RX, DIJOFS_RY, DIJOFS_RZ, DIJOFS_SLIDER(0), DIJOFS_SLIDER(1)};
struct Handle {
    IDirectInputDevice8A* device = nullptr;
    IDirectInputEffect* effect = nullptr;
    DeviceState state;
    std::array<bool, kAxes> forceAxes{};
    bool exclusive = false, effectRunning = false;
    LONG sent = 0;
    ULONGLONG startedAt = 0;
    bool savedAutocenter = false;
    DWORD autocenter = 0;
    int effectAxis = -1;
    ~Handle() { Stop(); if (device) { RestoreAutocenter(); device->Unacquire(); device->Release(); } }
    void RestoreAutocenter() {
        if (!savedAutocenter) return;
        DIPROPDWORD property{}; property.diph = {sizeof(property), sizeof(property.diph), 0, DIPH_DEVICE};
        property.dwData = autocenter; device->SetProperty(DIPROP_AUTOCENTER, &property.diph);
        savedAutocenter = false;
    }
    void Stop() {
        if (effect) { effect->Stop(); effect->Release(); effect = nullptr; }
        effectRunning = false; effectAxis = -1;
    }
    HRESULT Read(DIJOYSTATE2& js) {
        const HRESULT poll = device->Poll();
        return FAILED(poll) ? poll : device->GetDeviceState(sizeof(js), &js);
    }
};
void ReadAxes(Handle& h) {
    for (int i = 0; i < kAxes; ++i) {
        DIDEVICEOBJECTINSTANCEA object{}; object.dwSize = sizeof(object);
        if (FAILED(h.device->GetObjectInfo(&object, offsets[i], DIPH_BYOFFSET))) continue;
        DIPROPRANGE range{}; range.diph = {sizeof(range), sizeof(range.diph), offsets[i], DIPH_BYOFFSET};
        range.lMin = -32768; range.lMax = 32767;
        h.state.available[i] = SUCCEEDED(h.device->SetProperty(DIPROP_RANGE, &range.diph));
        h.forceAxes[i] = (object.dwFlags & DIDOI_FFACTUATOR) != 0;
        DIPROPDWORD dead{}; dead.diph = {sizeof(dead), sizeof(dead.diph), offsets[i], DIPH_BYOFFSET};
        dead.dwData = 0; h.device->SetProperty(DIPROP_DEADZONE, &dead.diph);
        dead.dwData = 10000; h.device->SetProperty(DIPROP_SATURATION, &dead.diph);
    }
}
}
struct Rig::Hardware {
    HWND window = nullptr;
    IDirectInput8A* input = nullptr;
    std::vector<std::unique_ptr<Handle>> handles;
    bool rescan = true, focused = false;
    ULONGLONG scanAt = 0;
    std::string status = "FFB enabled - forces run only while driving";
    Hands hands;
    float force = 0;
    // The motor has a thread of its own: the physics gives a new torque 30 times a second, a hand feels several hundred.
    // Everything above and every call to a device happens under the lock.
    mutable std::mutex lock;
    std::atomic<bool> quit{false};
    std::thread thread;
    ~Hardware() { quit = true; if (thread.joinable()) thread.join(); handles.clear(); if (input) input->Release(); }
    void Run() {
        if (thread.joinable()) return;
        thread = std::thread([this] {
            SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
            HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, 2 /* high resolution, Windows 10 */, TIMER_ALL_ACCESS);
            if (!timer) timer = CreateWaitableTimerW(nullptr, FALSE, nullptr);
            auto last = std::chrono::steady_clock::now();
            while (!quit) {
                LARGE_INTEGER due; due.QuadPart = -40000; // 4 ms
                if (!timer || !SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE) || WaitForSingleObject(timer, 100) != WAIT_OBJECT_0) Sleep(4);
                const auto now = std::chrono::steady_clock::now();
                const float dt = std::chrono::duration<float>(now - last).count();
                last = now;
                std::lock_guard guard(lock);
                Tick(dt);
            }
            if (timer) CloseHandle(timer);
        });
    }
    void Tick(float dt) {
        Handle* h = nullptr;
        for (auto& o : handles) if (o->state.id == hands.motor.axis.device) h = o.get();
        if (!h || !focused || !hands.motor.on || !hands.mixer.Running()) {
            if (h && h->effectRunning) h->Stop();
            hands.Lose(), force = 0;
            return;
        }
        DIJOYSTATE2 js{};
        const int axis = hands.motor.axis.axis;
        if (!h->state.online || axis < 0 || axis >= kAxes || FAILED(h->Read(js))) { h->Stop(), hands.Lose(), force = 0; return; }
        const LONG axes[] = {js.lX, js.lY, js.lZ, js.lRx, js.lRy, js.lRz, js.rglSlider[0], js.rglSlider[1]};
        force = hands.Mix(int(axes[axis]), dt);
        Send(*h, axis, force);
    }
    void Enumerate() {
        if (!input || !window) return;
        InputCallTimer timer("wheel device enumeration");
        std::vector<DIDEVICEINSTANCEA> instances;
        const HRESULT result = input->EnumDevices(DI8DEVCLASS_GAMECTRL, [](const DIDEVICEINSTANCEA* i, VOID* p) -> BOOL {
            static_cast<std::vector<DIDEVICEINSTANCEA>*>(p)->push_back(*i); return DIENUM_CONTINUE;
        }, &instances, DIEDFL_ATTACHEDONLY);
        if (FAILED(result)) return;
        std::erase_if(handles, [&](const auto& h) {
            return std::none_of(instances.begin(), instances.end(), [&](const auto& i) { return h->state.id == InstanceId(&i.guidInstance); });
        });
        for (const auto& i : instances) {
            const std::string id = InstanceId(&i.guidInstance);
            if (std::any_of(handles.begin(), handles.end(), [&](const auto& h) { return h->state.id == id; })) continue;
            auto h = std::make_unique<Handle>();
            if (FAILED(input->CreateDevice(i.guidInstance, &h->device, nullptr))) continue;
            if (FAILED(h->device->SetDataFormat(&c_dfDIJoystick2)) || FAILED(h->device->SetCooperativeLevel(window, DISCL_BACKGROUND | DISCL_NONEXCLUSIVE))) continue;
            h->state.id = id; h->state.name = i.tszProductName;
            h->state.driving = LOBYTE(i.dwDevType) == DI8DEVTYPE_DRIVING;
            DIPROPDWORD identity{}; identity.diph = {sizeof(identity), sizeof(identity.diph), 0, DIPH_DEVICE};
            const DWORD pidvid = SUCCEEDED(h->device->GetProperty(DIPROP_VIDPID, &identity.diph)) ? identity.dwData : i.guidProduct.Data1;
            h->state.vendor = LOWORD(pidvid); h->state.product = HIWORD(pidvid);
            DIPROPGUIDANDPATH path{}; path.diph = {sizeof(path), sizeof(path.diph), 0, DIPH_DEVICE};
            if (SUCCEEDED(h->device->GetProperty(DIPROP_GUIDANDPATH, &path.diph))) {
                std::wstring name = path.wszPath;
                for (auto& ch : name) if (ch >= L'A' && ch <= L'Z') ch += L'a' - L'A';
                const auto col = name.find(L"&col");
                if (col != std::wstring::npos) h->state.hidCollection = int(std::wcstoul(name.c_str() + col + 4, nullptr, 16));
            }
            ReadAxes(*h);
            DIDEVCAPS caps{}; caps.dwSize = sizeof(caps);
            h->state.forceCapable = SUCCEEDED(h->device->GetCapabilities(&caps)) && (caps.dwFlags & DIDC_FORCEFEEDBACK);
            h->state.buttonCount = int(std::min<DWORD>(caps.dwButtons, 128));
            h->state.hatCount = int(std::min<DWORD>(caps.dwPOVs, 4));
            std::printf("wheel: USB %04x:%04x collection %d%s\n", h->state.vendor, h->state.product, h->state.hidCollection,
                FitsDeviceRole(h->state, DeviceRole::Any) ? "" : " (auxiliary interface, excluded from automatic selection)");
            std::printf("wheel: device %s [%s], FFB %s\n", h->state.name.c_str(), id.c_str(), h->state.forceCapable ? "available" : "unavailable");
            InputDiagnostic("detected " + h->state.name + " [" + id + "]");
            handles.push_back(std::move(h));
        }
    }
    void Stop() { for (auto& h : handles) h->Stop(); hands.Lose(), force = 0; }
    void Poll(bool focus, std::vector<DeviceState>& states) {
        InputCallTimer timer("wheel hardware poll (including enumeration/acquire)");
        std::lock_guard guard(lock);
        focused = focus;
        const auto now = GetTickCount64();
        if (rescan && now >= scanAt) { Enumerate(); rescan = false; scanAt = now + 250; }
        if (!focus) hands.mixer.Reset(), Stop();
        states.clear();
        const auto& c = Config();
        for (auto& h : handles) {
            const bool exclusive = c.enabled && c.feedback && focus && h->state.id == c.axes[Steering].device && h->state.forceCapable;
            if (exclusive != h->exclusive) {
                h->Stop(); h->RestoreAutocenter(); h->device->Unacquire();
                const HRESULT hr = h->device->SetCooperativeLevel(window, DISCL_BACKGROUND | (exclusive ? DISCL_EXCLUSIVE : DISCL_NONEXCLUSIVE));
                if (SUCCEEDED(hr)) h->exclusive = exclusive;
                else status = "FFB access unavailable; close other wheel software";
            }
            DIJOYSTATE2 js{};
            HRESULT hr = h->Read(js);
            if (hr == DIERR_NOTACQUIRED || hr == DIERR_INPUTLOST) {
                hr = h->device->Acquire();
                if (SUCCEEDED(hr)) hr = h->Read(js);
            }
            if (h->state.online != bool(SUCCEEDED(hr))) {
                char result[32]; std::snprintf(result, sizeof(result), " HRESULT=%08lx", static_cast<unsigned long>(hr));
                InputDiagnostic(h->state.name + " [" + h->state.id + "] " + (SUCCEEDED(hr) ? "online" : "offline") + result);
            }
            h->state.online = SUCCEEDED(hr);
            if (h->state.online) {
                const LONG axes[] = {js.lX, js.lY, js.lZ, js.lRx, js.lRy, js.lRz, js.rglSlider[0], js.rglSlider[1]};
                for (int a = 0; a < kAxes; ++a) h->state.axes[a] = std::clamp(int(axes[a]), -32768, 32767);
                for (int b = 0; b < 128; ++b) h->state.buttons[b] = (js.rgbButtons[b] & 0x80) != 0;
                for (int p = 0; p < 4; ++p) for (int d = 0; d < 4; ++d) {
                    const DWORD angle = js.rgdwPOV[p];
                    const int delta = angle < 36000 ? (int(angle) - d * 9000 + 36000) % 36000 : 18000;
                    h->state.buttons[128 + p * 4 + d] = delta <= 4500 || delta >= 31500;
                }
            } else h->Stop();
            states.push_back(h->state);
        }
    }
    void Send(Handle& h, int axisIndex, float value) {
        if (!h.exclusive || !h.forceAxes[axisIndex]) { h.Stop(); status = "No FFB actuator on the assigned steering axis"; return; }
        if (h.effectAxis != axisIndex) h.Stop();
        const ULONGLONG now = GetTickCount64();
        DWORD axis = offsets[axisIndex]; LONG direction = 10000;
        DICONSTANTFORCE constant{LONG(std::clamp(value, -1.f, 1.f) * 10000)};
        DIEFFECT effect{}; effect.dwSize = sizeof(effect); effect.dwFlags = DIEFF_CARTESIAN | DIEFF_OBJECTOFFSETS;
        effect.dwDuration = 500000; // the driver lets go after half a second when the game stalls
        effect.dwGain = 10000; effect.dwTriggerButton = DIEB_NOTRIGGER; effect.cAxes = 1;
        effect.rgdwAxes = &axis; effect.rglDirection = &direction;
        effect.cbTypeSpecificParams = sizeof(constant); effect.lpvTypeSpecificParams = &constant;
        HRESULT hr = DI_OK;
        if (!h.effect) {
            InputCallTimer timer("wheel FFB effect creation");
            DIPROPDWORD property{}; property.diph = {sizeof(property), sizeof(property.diph), 0, DIPH_DEVICE};
            if (!h.savedAutocenter && SUCCEEDED(h.device->GetProperty(DIPROP_AUTOCENTER, &property.diph))) {
                h.autocenter = property.dwData; h.savedAutocenter = true;
            }
            property.dwData = DIPROPAUTOCENTER_OFF;
            h.device->SetProperty(DIPROP_AUTOCENTER, &property.diph);
            hr = h.device->CreateEffect(GUID_ConstantForce, &effect, &h.effect, nullptr);
            h.effectAxis = axisIndex, h.startedAt = 0;
        } else if (constant.lMagnitude != h.sent) hr = h.effect->SetParameters(&effect, DIEP_TYPESPECIFICPARAMS);
        h.sent = constant.lMagnitude;
        if (SUCCEEDED(hr) && h.effect && (!h.startedAt || now - h.startedAt > 200)) hr = h.effect->Start(1, 0), h.startedAt = now;
        if (FAILED(hr)) { h.Stop(); status = "FFB driver rejected constant force (check PC mode)"; }
        else { h.effectRunning = true; status = "Force feedback ready"; }
    }
};
#else
std::string InstanceId(const void*) { return {}; }
struct Rig::Hardware {
    std::string status = "USB wheels are supported on Windows PC / PCVR";
    Hands hands;
    float force = 0;
    bool focused = true;
    mutable std::mutex lock;
    void Poll(bool focus, std::vector<DeviceState>& states) { focused = focus, states.clear(); }
    void Stop() { hands.Lose(), force = 0; }
};
#endif
Rig::Rig() : hardware_(std::make_unique<Hardware>()) {}
Rig::~Rig() = default;
void Rig::Attach(void* window) {
#ifdef _WIN32
    hardware_->window = static_cast<HWND>(window);
    if (!hardware_->input) DirectInput8Create(GetModuleHandleW(nullptr), DIRECTINPUT_VERSION, IID_IDirectInput8A, reinterpret_cast<void**>(&hardware_->input), nullptr);
    hardware_->rescan = true;
    hardware_->Run();
#else
    (void)window;
#endif
}
void Rig::Rescan() {
#ifdef _WIN32
    hardware_->rescan = true;
#endif
}
bool Rig::Claims(const std::string& id) const {
    if (learning_) for (const auto& d : devices_) if (d.id == id && (d.driving || IsRacingDevice(d))) return true;
    if (!captureDevice_.empty() && captureDevice_ == id) return true;
    for (const auto& d : devices_) if (d.id == id && IsRacingDevice(d)) return true;
    if (!Config().enabled) return false;
    for (const auto& a : Config().axes) if (a.device == id && a.axis >= 0) return true;
    for (const auto& b : Config().buttons) if (b.device == id && b.button >= 0) return true;
    for (const auto& b : Config().navigation) if (b.device == id && b.button >= 0) return true;
    return false;
}
void Rig::Poll(bool focused) {
    hardware_->Poll(focused, devices_);
    const State previous = state_;
    DeviceState test;
    const bool tested = TestWheel(test);
    if (tested) devices_.push_back(std::move(test));
#ifdef _WIN32
    const bool works = true;
#else
    const bool works = tested;
#endif
    if (works) {
        if (AutoConfigure(Config(), devices_, autoStatus_)) {
            try { SaveSettings(); saveError_.clear(); }
            catch (const std::exception& e) { saveError_ = std::string("Could not save wheel setup: ") + e.what(); }
            std::printf("wheel: profile %s\n", Config().profile.c_str());
        }
        if (!Config().automatic) autoStatus_.clear(); // the player's own setup
        navigation_ = Navigation(Config(), devices_, focused);
        state_ = Resolve(Config(), devices_, focused);
        if (previous.ready != state_.ready || previous.shifterDisconnected != state_.shifterDisconnected)
            InputDiagnostic("wheel ready=" + std::to_string(state_.ready) + " shifter fallback=" + std::to_string(state_.shifterDisconnected));
    } else state_ = {};
    for (int i = 0; i < ButtonCount; ++i) pressed_[i] = focused && state_.held[i] && !previous.held[i];
    Tell(focused);
    {
        std::lock_guard guard(hardware_->lock);
        hardware_->hands.motor = MotorOf(Config());
        if (tested && hardware_->hands.motor.axis.device == "test-wheel") { // no thread for a wheel that is not there
            const auto now = std::chrono::steady_clock::now();
            const float dt = std::chrono::duration<float>(now - testedAt_).count();
            testedAt_ = now;
            const auto& m = hardware_->hands.motor;
            hardware_->force = m.on && focused && hardware_->hands.mixer.Running() && m.axis.axis >= 0 ? hardware_->hands.Mix(devices_.back().axes[m.axis.axis], dt) : 0;
        }
    }
    if (!state_.ready || !Config().feedback) Stop();
}
// What the player should know when a wheel comes or goes.
void Rig::Tell(bool focused) {
    if (!focused) return;
    const auto& c = Config();
    const DeviceState* wheel = nullptr;
    for (const auto& d : devices_) if (d.online && d.id == c.axes[Steering].device) wheel = &d;
    const std::string now = wheel && state_.ready ? wheel->id : std::string();
    if (now == noticed_) return;
    if (!now.empty()) PostNotice({DeviceName(*wheel), c.feedback ? "Ready to drive, force feedback on" : "Ready to drive"}), lastName_ = DeviceName(*wheel);
    else if (c.enabled) PostNotice({lastName_, wheel ? "Pedals disconnected" : "Wheel disconnected"});
    noticed_ = now;
}
void Rig::Stop() {
    std::lock_guard guard(hardware_->lock);
    if (hardware_->hands.mixer.Trying()) return; // the settings let the player feel one effect
    hardware_->hands.mixer.Reset(), hardware_->Stop(), moments_ = {};
}
void Rig::Feedback(const FeedbackFrame& frame, bool driving, const RoadFeel& road) {
    const auto& c = Config();
    if (!state_.ready || !c.feedback || c.gain <= 0 || !driving) { Stop(); return; }
    moments_ = CalculateSteeringMoments(frame, c.steeringGeometry);
    if (!moments_.valid) { Stop(); return; }
    const float torque = AligningShare(moments_, c);
    history_.push_back(ForceMixer::Soft(torque) * float(c.gain) * .01f);
    while (history_.size() > 180) history_.pop_front();
    std::lock_guard guard(hardware_->lock);
    hardware_->hands.mixer.Step(torque, road, moments_.stiffnessNm * 7.854f / float(std::max(1, c.steeringGeometry.referenceTorqueNm)) * std::pow(float(c.steeringGeometry.wheelDegrees) / 900.f, 2.f));
}
void Rig::Try(MixerSource source) {
    if (!state_.ready || !Config().feedback) return;
    std::lock_guard guard(hardware_->lock);
    hardware_->hands.motor = MotorOf(Config());
    hardware_->hands.mixer.Try(source);
}
std::vector<float> Rig::ForceHistory() const { return {history_.begin(), history_.end()}; }
float Rig::OutputForce() const { std::lock_guard guard(hardware_->lock); return hardware_->force; }
std::string Rig::Status() const {
    std::lock_guard guard(hardware_->lock);
#ifdef _WIN32
    if (!saveError_.empty()) return saveError_;
    if (!Config().enabled) return Config().automatic ? "Connect your wheel to start" : "Wheel input is off";
    if (!hardware_->focused) return "Return to the game window to use wheel controls";
    if (state_.ready && state_.shifterDisconnected) return "Shifter disconnected - using paddles; reconnect to restore H-pattern";
    if (!autoStatus_.empty()) return autoStatus_;
    if (!state_.ready) return "Check connected devices or open Guided setup";
    if (!Config().feedback) return "Inputs ready - force feedback is off";
#endif
    return hardware_->status;
}
}

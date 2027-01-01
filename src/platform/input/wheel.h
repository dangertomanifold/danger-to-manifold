#pragma once
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include <chrono>
#include <deque>
#include "platform/input/steering_feedback.h"
#include "platform/input/wheel_mixer.h"
#include "gt2formats/replay.h"

namespace gt2::input::wheel {
constexpr int kAxes = 8, kButtons = 144;
enum Axis { Steering, Throttle, Brake, Clutch, AxisCount };
enum Button { ShiftUp, ShiftDown, Reverse, Handbrake, Camera, LookBack, Menu,
              Gear1, Gear2, Gear3, Gear4, Gear5, Gear6, Gear7, Headlights, ButtonCount };
inline constexpr const char* axisLabels[] = {"Steering", "Accelerator", "Brake", "Clutch"};
inline constexpr const char* buttonLabels[] = {"Shift up", "Shift down", "Reverse", "Handbrake", "Change view", "Look back", "Open settings",
    "Gear 1", "Gear 2", "Gear 3", "Gear 4", "Gear 5", "Gear 6", "Gear 7", "Headlights"};
inline constexpr const char* rawAxisLabels[] = {"X", "Y", "Z", "RX", "RY", "RZ", "Slider 1", "Slider 2"};
struct AxisBinding {
    std::string device;
    int axis = -1;
    int rest = 0, end = -32768, right = 32767;
    int deadzone = 2, saturation = 100, curve = 100;
    bool Valid(bool steering) const;
    float Map(int raw, bool steering) const;
};
struct ButtonBinding { std::string device; int button = -1; };
struct Settings {
    bool automatic = true, useClutch = false, rimButtons = false;
    bool autoFeedback = true, autoGearbox = true;
    std::string profile, signature, baseChoice, pedalChoice, shifterChoice;
    std::array<ButtonBinding, 16> navigation{};
    bool enabled = false, feedback = false, invertForce = false;
    int gearbox = 0; // 0 automatic, 1 sequential, 2 H-pattern
    int gain = 25, damping = 10;
    int tractionControl = 0, countersteer = 0; // 0..5; 0 off, 1 weak, 2 strong
    bool ignoreShiftSpeed = false;
    SteeringGeometry steeringGeometry;
    WheelFeel feel;          // what the rim tells besides the steering torque (wheel_mixer.h)
    int lockDegrees = 0;     // how far the rim turns for the car's full lock; 0 = all of its rotation
    bool crunch = true;      // an H-pattern lever without the clutch grinds instead of going in
    bool firstRig = true;    // no wheel yet: the first one brings the usual feel for its motor
    std::string asked;       // the last unknown wheel the game offered to set up
    // The rim's turn that gives the car all of its lock.
    int LockDegrees() const { return lockDegrees > 0 && lockDegrees < steeringGeometry.wheelDegrees ? lockDegrees : steeringGeometry.wheelDegrees; }
    std::array<AxisBinding, AxisCount> axes{};
    std::array<ButtonBinding, ButtonCount> buttons{};
    std::string Serialize() const;
    static Settings Parse(const std::string& text);
};
Settings& Config();
void LoadSettings(const std::string& path);
void SaveSettings();
struct DeviceState {
    std::string id, name;
    uint16_t vendor = 0, product = 0;
    int hidCollection = 0;
    int buttonCount = 128, hatCount = 4;
    bool online = false, forceCapable = false;
    bool driving = false; // Windows calls it a steering wheel
    std::array<bool, kAxes> available{};
    std::array<int, kAxes> axes{};
    std::array<bool, kButtons> buttons{};
};
struct State {
    bool active = false, ready = false;
    bool shifterDisconnected = false;
    float steering = 0, throttle = 0, brake = 0, clutch = 0;
    std::array<bool, ButtonCount> held{};
};
State Resolve(const Settings& settings, const std::vector<DeviceState>& devices, bool focused);
// Ready rigs own driving input. Unavailable rigs preserve the keyboard/gamepad
// frame; passing an old wheel frame instead clears its pedals and gear request.
void Apply(const Settings& settings, const State& state, LogicalPad& pad);
// Apply the race's AT/MT choice before recording the live wheel frame. Replays
// keep their recorded gear requests and never pass through this policy.
void ApplyRaceTransmission(LogicalPad& pad, bool manual, int currentGear);
// The steering torque in shares of the reference, + = to the right; the same feel whatever the rim's rotation.
float AligningShare(const SteeringMoments& moments, const Settings& settings);
// Which way the motor's positive force turns the rim, from the calibration and the player's inversion.
float MotorSign(const Settings& settings);

struct ProfileAxis { int target, axis, rest, end, right; };
struct Profile {
    uint16_t vendor, product;
    const char* name;
    bool rimSpecific;
    std::vector<ProfileAxis> axes;
    std::vector<std::pair<int, int>> buttons, navigation;
    bool HasAxis(int axis) const;
    bool HasButton(int button) const;
};
const std::vector<Profile>& Profiles();
const Profile* MatchProfile(const DeviceState& device);
bool IsRacingDevice(const DeviceState& device);
// A wheel the catalogue cannot set up by itself: no record, or one without its pedals.
bool NeedsSetup(const DeviceState& device);
const DeviceState* NewWheel(const Settings& settings, const std::vector<DeviceState>& devices);
// How the motor is built decides what its force feels like: a belt or gears swallow the small forces, a direct drive passes on all of them.
enum class Drive { Unknown, Gear, Belt, Direct };
Drive DriveOf(const DeviceState& device);
void UsualFeel(Settings& settings, Drive drive);
enum class DeviceRole { Any, Wheel, Pedals, Shifter };
bool FitsDeviceRole(const DeviceState& device, DeviceRole role);
std::string DeviceName(const DeviceState& device);
bool AutoConfigure(Settings& settings, const std::vector<DeviceState>& devices, std::string& status);
uint16_t Navigation(const Settings& settings, const std::vector<DeviceState>& devices, bool focused);
void ResetAutomatic(Settings& settings);
class ShifterSetup {
public:
    void Start(const DeviceState& device, int gears);
    void Sample(const DeviceState* device);
    bool Complete() const { return step_ > gears_; }
    bool WaitingForNeutral() const { return release_; }
    int Gear() const { return step_ < gears_ ? step_ + 1 : 0; }
    const std::string& Error() const { return error_; }
    bool ApplyTo(Settings& settings) const;
private:
    std::string device_, error_;
    std::array<bool, kButtons> neutral_{};
    std::array<int, 8> learned_{};
    int gears_ = 6, step_ = 0, candidate_ = -1, stable_ = 0;
    bool release_ = false;
};

// Learns a whole unknown rig from what the player does: nothing to choose, no axis names.
class QuickSetup {
public:
    enum Step { TurnLeft, Gas, BrakePedal, ClutchPedal, PaddleUp, PaddleDown, Confirm, Back, Done };
    void Start(const std::vector<DeviceState>& devices);
    void Sample(const std::vector<DeviceState>& devices);
    void Skip(const std::vector<DeviceState>& devices); // the clutch and the buttons; steering, gas and brake are needed
    bool CanSkip() const { return step_ >= ClutchPedal && step_ < Done; }
    Step At() const { return step_; }
    float Progress() const { return progress_; } // of the control asked for, 0..1
    bool ApplyTo(Settings& settings, const std::vector<DeviceState>& devices) const;
private:
    void Next(const std::vector<DeviceState>& devices);
    bool Pedal(const std::vector<DeviceState>& devices, AxisBinding& out);
    struct Track { std::string device; int axis = 0; std::vector<int> seen; };
    Step step_ = TurnLeft;
    std::vector<DeviceState> start_;
    std::vector<Track> tracks_;
    std::array<AxisBinding, AxisCount> axes_{};
    std::array<ButtonBinding, 4> buttons_{};
    float progress_ = 0;
    int still_ = 0;
};

// A short line over the picture when a wheel comes or goes; empty = nothing new.
struct Notice { std::string title, text; };
bool TakeNotice(Notice& out);
void PostNotice(Notice notice);

// The hardware handles live with the game window. Settings refer to persistent
// instance IDs, so enumerating a USB pedal set never changes the steering source.
class Rig {
public:
    Rig();
    ~Rig();
    Rig(const Rig&) = delete;
    Rig& operator=(const Rig&) = delete;
    void Attach(void* window);
    void Poll(bool focused);
    void Rescan();
    void Stop();
    void Feedback(const FeedbackFrame& frame, bool driving, const RoadFeel& road = {});
    void Try(MixerSource source); // a moment of one effect, from the settings
    std::vector<float> ForceHistory() const; // the last seconds of driving, 30 a second, in shares of the motor's whole force
    const SteeringMoments& Moments() const { return moments_; }
    float OutputForce() const;
    bool Claims(const std::string& id) const;
    const std::vector<DeviceState>& Devices() const { return devices_; }
    const State& Current() const { return state_; }
    bool Pressed(Button b) const { return pressed_[b]; }
    std::string Status() const;
    uint16_t MenuButtons() const { return navigation_; }
    void Learn(bool on) { learning_ = on; } // the quick setup: no wheel is a gamepad meanwhile
    void CaptureDevice(const std::string& id) { captureDevice_ = id; }
private:
    struct Hardware;
    std::unique_ptr<Hardware> hardware_;
    std::vector<DeviceState> devices_;
    State state_;
    std::array<bool, ButtonCount> pressed_{};
    SteeringMoments moments_;
    std::deque<float> history_;
    std::string noticed_, lastName_;
    std::chrono::steady_clock::time_point testedAt_{};
    void Tell(bool focused);
    bool learning_ = false;
    uint16_t navigation_ = 0;
    std::string autoStatus_, saveError_;
    std::string captureDevice_;
};
std::string InstanceId(const void* guid);
}

#pragma once
#include "race_options.h"
#include <functional>

#include "platform/input/keyboard_bindings.h"
#include "platform/xr/vr_controls.h"
#include <string>
#include <vector>
#include "gt2view/scene_renderer.h"
#include "gt2view/hud_visibility.h"
#include "platform/xr/vr_driving.h"
#include "cockpit_camera.h"
namespace gt2 { class GtfsVolume; }
namespace gt2::career { struct CareerSave; struct CareerData; struct NewGameDefaults; }
namespace gt2game {
inline int engineAudioMode = 3; // computed
inline int tunnelEcho = 1; // ours: the echo of tunnels (tunnel_echo.h): 0 off, 1 as it is, 2 strong
inline float TunnelEchoLevel() { return tunnelEcho == 0 ? 0.f : tunnelEcho == 1 ? 1.f : 2.f; }
inline int engineVolume = 100, spoolVolume = 100, blowOffVolume = 100; // percent, in every engine sound mode
inline constexpr int kLoudestVolume = 150; // more would only clip
class GameWindow;
class FrameProfiler;
bool FrameProfilerEnabled();
void AppendFrameProfiler(gt2view::SceneRenderer& renderer, std::vector<gt2view::DrawItem>& items, const FrameProfiler& stats);
void LoadOverlaySettings(const std::string& baseSettingsPath);
bool OverlayRightStickPedals();
int OverlayGaugeColour(); // of our boost and AFR gauges, 0 = as made (trim_board.h)
void SetOverlayGaugeColour(int colour);
// The gauges as one car has them: chosen in the pause menu, kept with the model. A car that was never set starts with the body, size and colour of the last one.
struct CarGauges { int kind = 0, body = 1, size = 80, colour = 0; bool operator==(const CarGauges&) const = default; }; // kind: GaugeKind of period_cars.h
void TakeCarGauges(const std::string& id); // this car is driven now
CarGauges OverlayCarGauges();
CarGauges CarGaugesOf(const std::string& id); // what is kept for a car, without driving it: the split screen has two
void SetOverlayCarGauges(CarGauges gauges); // of the car that is driven; the caller saves with KeepCarGauges
void KeepCarGauges();
bool OverlayHeadlights(); // as the player left them
void SetOverlayHeadlights(bool on);
void SetOverlayRacingLine(int show); // racingLine, kept
bool OverlayTvReplays(); // replays through our television camera (tv_camera.h) instead of the original's own
bool OverlayTutorial(); // the coach on the dyno
void SetOverlayTutorial(bool on);
bool OverlayDpadTunes(); // the D-pad turns boost and ignition in a race, on cars with the parts for it
bool OverlayRightStickLook(); // the stick turns the camera round the car (look_around.h)
int AdaptivePedalStrength();
int OverlayRefreshRate();
#ifdef __ANDROID__
void SelectRaceRefresh(GameWindow& window, bool imported);
#endif
int OverlayFoveation();
const gt2::vr::DrivingSettings& OverlayDrivingSettings();
const gt2::vr::ControlBindings& OverlayControlBindings();
const gt2::vr::ControlBindings& OverlayDesktopBindings();
const gt2::input::KeyboardBindings& OverlayKeyboardBindings();
bool OverlayDesktopCustomBindings();
float OverlayIntroLowering();
const CockpitSettings& OverlayCockpitSettings();
CockpitSettings OverlayCockpitSettings(const std::string& car, bool gt4);
void SetOverlayCockpitCar(const std::string& car, bool requiredGt4 = false);
int RaceOpponentSource(); // 0 mixed (default), 1 original GT2 catalogue, 2 imported GT4 catalogue
int RaceOpponentCount();
int CareerLapsMultiplier(); // GT Mode laps multiplier: 1 (default), 2, 4 or 8
int CareerTyreWearScale(); // GT Mode tyre-wear scale: 0 off (default), 1, 2, 4 or 8 (the endurance pace x N)
void SetRaceOpponentCount(int count, bool persist = false);
void SetCpuLevel(int level); // race_options.h cpuLevel, kept
void RememberPhotoMotion(int motion);
int OverlayRaceView(); // -1 before the player has selected a view; 0 cockpit, 1 hood, 2/3 chase, 4 hidden car.
void RememberRaceView(int view);
bool OverlayGt4ModelSet();
const gt2view::HudVisibility& OverlayHudVisibility();
bool OverlayMetricUnits(bool fallback);
struct UnitsChoice;
UnitsChoice OverlayUnits(); // units_page.h
void SetOverlayUnits(const UnitsChoice& choice); // in use at once, and kept
int OverlayVrScale(); // -1 unless the player saved an eye scale
int OverlayRumbleStrength(); // 0..100 percent
// The racing wheel (wheel_feel_screen.cpp): its page, and learning a wheel the game does not know; `offer` asks first. `race`: over one.
bool WheelsWork();
void ShowWheelFeel(GameWindow& window, bool race);
bool ShowWheelSetup(GameWindow& window, bool offer, bool race = false); // true: a wheel was set up
void ShowWheelDevices(GameWindow& window); // the older lists: devices, buttons, the shifter
void ShowPcOverlay(GameWindow& window, const std::vector<gt2view::DrawItem>& background, size_t sceneCount);
void SetRacePhysicsContext(std::function<std::string()> label, std::function<std::string(int)> toggle);
void SetArcadeGarageCheatContext(std::function<std::string()> action);
void SetSimulationCheatContext(gt2::career::CareerSave* save, const gt2::career::CareerData* data, const std::string& path = {}, const gt2::career::NewGameDefaults* defaults = nullptr,
                               const gt2::GtfsVolume* volume = nullptr); // volume: for the licences' prize cars
bool TakeCampaignChangeRequest();
std::string SelectGameDisc(const std::string& root, const std::string& preferred, bool vr = true,
                           bool deterministic = false, const std::string& script = {}, const std::string& shot = {}, bool sound = true,
                           bool playStartup = true);
bool TakeGameChangeRequest();
// The title's combined Arcade Mode row returns to the launcher with that picker row selected; `direct` starts it without
// showing the picker again (the combined title <-> Arcade menus transition).
void RequestGameChange(const std::string& preferred = {}, bool direct = false);
std::string TakeGameChangePreference();
bool TakeGameChangeDirect();
void SetDiscImportAvailable(bool available);
bool TakeDiscImportRequest();
bool ConsoleStartupHandled();
bool PlayStationIntroEnabled();
void PrepareNativeUi(gt2view::SceneRenderer& renderer);
void AppendSkipHint(gt2view::SceneRenderer& renderer, std::vector<gt2view::DrawItem>& items);
void AppendMenuHint(gt2view::SceneRenderer& renderer, std::vector<gt2view::DrawItem>& items); // under the map: which buttons open the Game Menu
void AppendReleaseNumber(gt2view::SceneRenderer& renderer, std::vector<gt2view::DrawItem>& items, float light); // of the mod (release_number.h), in the corner; light 0 .. 1
}

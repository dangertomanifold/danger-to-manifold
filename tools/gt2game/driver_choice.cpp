#include "driver_choice.h"

#include <chrono>

#include "game_window.h"
#include "game/career/bspec.h"
#include "gt2formats/car_info.h"
#include "gt2formats/car_params.h"
#include "gt2formats/gtmode_tables.h"
#include "gt2vfs/gtfs.h"
#include "gt2view/movie_view.h"
#include "no_drift.h"
#include "page_window.h"
#include "platform/os/keys.h"

namespace gt2game {
std::optional<RaceDriver> AskDriver(GameWindow& window, const gt2::GtfsVolume& vol, const std::string& about, bool frontDriven) {
    namespace ps = gt2::input::ps1;
    namespace keys = gt2::keys;
    static RaceDriver driver = RaceDriver::kYou; // as the last time
    std::vector<std::string> refusal;
    const PageWindow restore(window);
    auto& renderer = window.Renderer();
    std::fill_n(renderer.clearColor, 3, 0.f);
    bool dirty = true;
    while (window.BeginFrame()) {
        const auto press = [&](int key, uint16_t button) { return window.Pressed(key) || window.PadPressed(button); };
        if (press(keys::kLeft, ps::kLeft) && driver != RaceDriver::kYou) driver = RaceDriver(int(driver) - 1), refusal.clear(), dirty = true;
        if (press(keys::kRight, ps::kRight) && driver != RaceDriver::kDrift) driver = RaceDriver(int(driver) + 1), refusal.clear(), dirty = true;
        bool start = press(keys::kReturn, ps::kCross);
        if (start && frontDriven && driver == RaceDriver::kDrift) start = false, refusal = NoDriftWords(), dirty = true;
        const bool back = LeavePressed(window, false);
        if (press('X', ps::kTriangle)) {
            RunDriverProfile(window, vol);
            dirty = true;
            continue;
        }
        if (dirty) {
            const auto pixels = DrawDriverChoice(about, driver, refusal);
            renderer.UploadExternalTexture(gt2view::MovieView::kTexelBase, uint32_t(pixels.size()), pixels.data());
            dirty = false;
        }
        window.EndFrame(PageItems(renderer), {}, std::chrono::nanoseconds(16'683'333));
        if (start) return driver;
        if (back) return std::nullopt;
    }
    return std::nullopt;
}

std::optional<bool> AskFuel(GameWindow& window, const FuelQuestion& q) {
    namespace ps = gt2::input::ps1;
    namespace keys = gt2::keys;
    bool fill = true, dirty = true;
    const PageWindow restore(window);
    auto& renderer = window.Renderer();
    std::fill_n(renderer.clearColor, 3, 0.f);
    while (window.BeginFrame()) {
        const auto press = [&](int key, uint16_t button) { return window.Pressed(key) || window.PadPressed(button); };
        if (press(keys::kLeft, ps::kLeft) && !fill) fill = true, dirty = true;
        if (press(keys::kRight, ps::kRight) && fill) fill = false, dirty = true;
        const bool start = press(keys::kReturn, ps::kCross), back = LeavePressed(window);
        if (dirty) {
            const auto pixels = DrawFuel(q, fill);
            renderer.UploadExternalTexture(gt2view::MovieView::kTexelBase, uint32_t(pixels.size()), pixels.data());
            dirty = false;
        }
        window.EndFrame(PageItems(renderer), {}, std::chrono::nanoseconds(16'683'333));
        if (start) return fill;
        if (back) return std::nullopt;
    }
    return std::nullopt;
}

bool AskPowerCap(GameWindow& window, const std::string& car, int power, int limit, gt2::PowerCapEcu ecu, const std::function<void()>& frame) {
    const PageWindow restore(window);
    auto& renderer = window.Renderer();
    std::fill_n(renderer.clearColor, 3, 0.f);
    const auto pixels = DrawPowerCap(car, power, limit, ecu);
    renderer.UploadExternalTexture(gt2view::MovieView::kTexelBase, uint32_t(pixels.size()), pixels.data());
    while (window.BeginFrame()) {
        const bool accept = window.Pressed(gt2::keys::kReturn) || window.PadPressed(gt2::input::ps1::kCross), back = LeavePressed(window);
        if (frame) frame();
        window.EndFrame(PageItems(renderer), {}, std::chrono::nanoseconds(16'683'333));
        if (back) return false;
        if (accept) return ecu == gt2::PowerCapEcu::kOpen; // else it closes the page
    }
    return false;
}

void TellNoStart(GameWindow& window, const std::string& car, const std::function<void()>& frame) {
    const PageWindow restore(window);
    auto& renderer = window.Renderer();
    std::fill_n(renderer.clearColor, 3, 0.f);
    const auto pixels = DrawNoStart(car);
    renderer.UploadExternalTexture(gt2view::MovieView::kTexelBase, uint32_t(pixels.size()), pixels.data());
    while (window.BeginFrame()) {
        const bool leave = window.Pressed(gt2::keys::kReturn) || window.PadPressed(gt2::input::ps1::kCross) || LeavePressed(window);
        if (frame) frame();
        window.EndFrame(PageItems(renderer), {}, std::chrono::nanoseconds(16'683'333));
        if (leave) return;
    }
}

void RunDriverProfile(GameWindow& window, const gt2::GtfsVolume& vol) {
    namespace ps = gt2::input::ps1;
    namespace keys = gt2::keys;
    const auto cars = gt2::CarInfoDirectory::Load(vol);
    const auto pixels = DrawDriverProfile(gt2::career::bspec::Get(), [&](uint32_t id) {
        const auto* info = cars.Find(id);
        return info ? info->Shown() : gt2::UnpackCarId(id);
    });
    const PageWindow restore(window);
    auto& renderer = window.Renderer();
    std::fill_n(renderer.clearColor, 3, 0.f);
    renderer.UploadExternalTexture(gt2view::MovieView::kTexelBase, uint32_t(pixels.size()), pixels.data());
    while (window.BeginFrame()) {
        const auto press = [&](int key, uint16_t button) { return window.Pressed(key) || window.PadPressed(button); };
        const bool leave = LeavePressed(window) || press(keys::kReturn, ps::kCross) || window.Pressed('X');
        window.EndFrame(PageItems(renderer), {}, std::chrono::nanoseconds(16'683'333));
        if (leave) break;
    }
}
} // namespace gt2game

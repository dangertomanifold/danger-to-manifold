#include "setup_screen.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <exception>
#include <optional>
#include <tuple>

#include "game/menu/menu_car.h"
#include "game/menu/menu_runtime.h"
#include "gt2export/rim_paint.h"
#include "gt2formats/manual_swap.h"
#include "gt2formats/car_params.h"
#include "gt2formats/styling.h"
#include "gt2vfs/gtfs.h"
#include "gt2view/menu_view.h"
#include "page_window.h"
#include "parts_page.h"
#include "platform/os/keys.h"
#include "setup_page.h"

namespace gt2game {

void RunCarSetup(GameWindow& window, gt2::career::CareerState& state, const gt2::career::CareerData& data, const gt2::MenuPages& pages, const gt2::GtfsVolume& vol, const gt2::GuestImage& exe, int index, const PartsShopSound& sound, const CarSetupPage::Measured& measured) {
    namespace ps = gt2::input::ps1;
    namespace keys = gt2::keys;
    namespace menu = gt2::menu;
    auto& car = gt2::career::GarageCarAt(state.garage, index);
    const auto* info = data.cars.Find(car.carId);
    const auto* body = data.cars.Find(car.modelId);
    const int paint = body ? int(body->ShownPaint(car.paint)) : 0;
    std::optional<CarSetupPage> page;
    try {
        page.emplace(car, data, info ? gt2::manual::NameOf(data.tables, info->carId, car.config, info->name) : "?", [&](int kind) {
            const auto* own = pages.PartTextOf(car.carId, kind);
            return own ? own->name : CommonPartName(kind);
        }, measured);
    } catch (const std::exception& e) {
        std::printf("car setup: %s\n", e.what());
        return;
    }

    const PageWindow restore(window);
    auto& renderer = window.Renderer();
    std::fill_n(renderer.clearColor, 3, 0.f);
    window.SetTitle("Car Setup");
    gt2view::MenuCarView carView(renderer, vol);
    bool shown = false;
    try {
        shown = carView.Use(car.modelId, true, gt2::LookOf(data.tables, car.config));
        const uint32_t word = car.config.word00;
        const bool ours = gt2::rims::Ours(word);
        std::optional<menu::MenuWheelTexture> picture;
        const auto files = menu::LoadMenuWheelFiles(vol, exe);
        if (const int file = menu::MenuWheelFile(files, word); file >= 0) picture = menu::LoadMenuWheelTexture(vol, files.paths[size_t(file)]);
        if (shown && (gt2::rims::Dressed(word) || picture)) carView.SetWheels(picture ? &*picture : nullptr, ours ? int(menu::MenuWheelDish(exe, int(word >> 8 & 3))) : -1, word);
    } catch (const std::exception& e) {
        std::printf("car setup: car %08X: %s\n", car.modelId, e.what());
    }
    window.ResetPacing();

    CarSetupPage::Camera at = page->View();
    double turn = 0, tilt = 0; // the right stick's, on top of the page's view
    bool dirty = true, before = false;
    int hold = 0, held = 0, measure = 0, pause = 2; // the figures follow a change within `pause` frames, more on a slow computer
    while (window.BeginFrame()) {
        const auto press = [&](int key, uint16_t button) { return window.Pressed(key) || window.PadPressed(button); };
        const auto down = [&](int key, uint16_t button) { return window.Held(key) || (window.Pad().buttons & button) != 0; };
        const struct { int key; uint16_t button; int dx, dy; } moves[] = {
            {keys::kDown, ps::kDown, 0, 1}, {keys::kUp, ps::kUp, 0, -1}, {keys::kRight, ps::kRight, 1, 0}, {keys::kLeft, ps::kLeft, -1, 0}};
        int now = 0;
        for (int i = 0; i < 4 && !now; i++)
            if (press(moves[i].key, moves[i].button) || (held == i + 1 && down(moves[i].key, moves[i].button))) now = i + 1;
        hold = now && now == held ? hold + 1 : 0;
        held = now;
        if (now) {
            const auto& m = moves[now - 1];
            if (m.dy && (hold == 0 || (hold >= 20 && hold % 5 == 0)) && page->Move(m.dy)) sound.effect(menu::kSoundListMove), dirty = true, turn = tilt = 0;
            if (m.dx && (hold == 0 || (hold >= 18 && hold % 3 == 0))) { // a long hold crosses the range in about a second
                const auto* r = page->Current();
                const int step = r && hold >= 60 ? std::max(1, (r->high - r->low) / 40) : 1;
                if (page->Change(m.dx * step)) {
                    if (hold % 6 == 0) sound.effect(menu::kSoundListMove);
                    dirty = true;
                    if (!measure) measure = pause;
                }
            }
        }
        if (LeavePressed(window, false)) {
            sound.effect(menu::kSoundBack);
            break;
        }
        for (const auto& [key, button, to] : {std::tuple{'Q', ps::kL1, -1}, std::tuple{'E', ps::kR1, 1}})
            if (press(key, button) && page->MoveTab(to)) sound.effect(menu::kSoundListMove), dirty = true, turn = tilt = 0;
        if (press('Y', ps::kTriangle)) {
            const bool done = page->Default();
            sound.effect(done ? menu::kSoundAccept : menu::kSoundBuzzer);
            measure = 1;
            dirty = true;
        }
        if (const bool look = down(keys::kReturn, ps::kCross); look != before) page->Before(before = look), dirty = true;
        sound.field();

        const auto stick = [&](int axis) {
            const auto& pad = window.Pad();
            const bool sticks = pad.type == gt2::input::kTypeAnalog || pad.type == gt2::input::kTypeAnalogJoystick;
            const int v = sticks ? int(pad.analog[size_t(axis)]) - 0x80 : 0;
            return std::abs(v) < 24 ? 0.0 : v / 128.0;
        };
        turn += stick(0) * 34, tilt = std::clamp(tilt + stick(1) * 14, -400.0, 600.0);
        const auto to = page->View();
        double yaw = std::remainder(to.yaw + turn - at.yaw, 4096.0); // the short way round
        at.yaw += yaw * .14, at.pitch += (std::clamp(to.pitch + tilt, 10.0, 900.0) - at.pitch) * .14;
        at.zoom += (to.zoom - at.zoom) * .14, at.up += (to.up - at.up) * .14;

        if (measure && --measure == 0) {
            const auto start = std::chrono::steady_clock::now();
            page->Measure();
            pause = 2 + int(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() / 6);
            dirty = true;
        }
        if (dirty) {
            const auto pixels = page->Draw();
            renderer.UploadExternalTexture(gt2view::MovieView::kTexelBase, uint32_t(pixels.size()), pixels.data());
            if (shown) carView.SetStance(page->Stance());
            dirty = false;
        }
        auto items = PageItems(renderer);
        const double aspect = renderer.AspectRatio();
        if (shown) carView.Append(items, SetupView(aspect, at), paint, float(aspect), false);
        window.EndFrame(items, {}, std::chrono::nanoseconds(16'683'333));
    }
    page->Commit(); // also when the window was closed
}

} // namespace gt2game

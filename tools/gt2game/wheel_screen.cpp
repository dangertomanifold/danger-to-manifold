#include "wheel_screen.h"
#include "game/career/achievements.h"

#include <chrono>
#include <cstdio>
#include <exception>
#include <map>
#include <optional>

#include "game/menu/menu_car.h"
#include "game/menu/menu_runtime.h"
#include "gt2formats/styling.h"
#include "gt2formats/png_reader.h"
#include "gt2vfs/gtfs.h"
#include "gt2view/menu_view.h"
#include "page_window.h"
#include "platform/os/keys.h"
#include "rim_picture.h"
#include "showroom_page.h"
#include "wheel_page.h"

namespace gt2game {
bool HasWheelShop(const gt2::GtfsVolume& vol) { return vol.Has("carparam/rims/rims.txt"); }

bool RunWheelShop(GameWindow& window, gt2::career::CareerState& state, const gt2::career::CareerData& data, const gt2::GtfsVolume& vol, const gt2::GuestImage& exe, const PartsShopSound& sound, bool painter) {
    namespace ps = gt2::input::ps1;
    namespace keys = gt2::keys;
    namespace menu = gt2::menu;
    const int slot = state.garage.currentCar;
    if (slot < 0) return true;
    const auto& owned = gt2::career::GarageCarAt(state.garage, slot);
    const auto* info = data.cars.Find(owned.carId);
    // The shelves' pictures, drawn when first seen, a few in a frame.
    const auto list = gt2::rims::LoadList(vol);
    std::map<std::pair<int, uint32_t>, std::vector<uint32_t>> pictures;
    int budget = 0;
    bool waiting = false;
    const auto picture = [&](int number, uint32_t paint) -> const std::vector<uint32_t>* {
        if (const auto it = pictures.find({number, paint}); it != pictures.end()) return it->second.empty() ? nullptr : &it->second;
        if (budget-- <= 0) return waiting = true, nullptr;
        auto& px = pictures[{number, paint}];
        try {
            auto rim = gt2::rims::Parse(vol.Read("carparam/rims/" + list[size_t(number)].file));
            gt2::rims::Fill(rim);
            gt2::rims::Paint(rim, paint);
            px = DrawRim(rim, WheelShop::kPicture);
        } catch (const std::exception& e) {
            std::printf("wheel shop: rim %d: %s\n", number, e.what());
        }
        return px.empty() ? nullptr : &px;
    };
    WheelShop shop(state.garage, slot, data, list, picture, info ? info->name : "?");
    if (painter && !shop.OpenPaint()) return false;
    const menu::MenuWheelFiles files = menu::LoadMenuWheelFiles(vol, exe);
    int paint = 0;
    if (info)
        for (size_t k = 0; k < info->paintIds.size(); k++)
            if (info->paintIds[k] == owned.paint) paint = int(k);

    const PageWindow restore(window);
    auto& renderer = window.Renderer();
    std::fill_n(renderer.clearColor, 3, 0.f);
    window.SetTitle(painter ? "Wheel Paint" : "Wheel Shop");
    gt2view::MenuCarView carView(renderer, vol);
    constexpr int kSettle = 8; // fields a wheel must rest before it goes on the car
    bool dirty = true, shown = false, close = false;
    double nearness = 0; // of the camera to the wheel
    try {
        const auto tables = gt2::CarParamTables::Load(vol);
        shown = carView.Use(owned.modelId, true, gt2::LookOf(tables, owned.config));
        carView.SetStance(gt2::CarStanceOf(tables, owned.config));
    } catch (const std::exception& e) {
        std::printf("wheel shop: car: %s\n", e.what());
    }
    std::optional<uint32_t> fitted;
    int rest = kSettle, yaw = 0, hold = 0, held = 0;
    window.ResetPacing();
    while (window.BeginFrame()) {
        const auto press = [&](int key, uint16_t button) { return window.Pressed(key) || window.PadPressed(button); };
        const auto down = [&](int key, uint16_t button) { return window.Held(key) || (window.Pad().buttons & button) != 0; };
        const struct { int key; uint16_t button; int dx, dy, make, size; } moves[] = {
            {keys::kDown, ps::kDown, 0, 1, 0, 0}, {keys::kUp, ps::kUp, 0, -1, 0, 0}, {keys::kRight, ps::kRight, 1, 0, 0, 0}, {keys::kLeft, ps::kLeft, -1, 0, 0, 0},
            {'E', ps::kR1, 0, 0, 1, 0}, {'Q', ps::kL1, 0, 0, -1, 0}, {keys::kPageUp, ps::kR2, 0, 0, 0, 1}, {keys::kPageDown, ps::kL2, 0, 0, 0, -1}};
        int now = 0;
        for (int i = 0; i < 8 && !now; i++)
            if (press(moves[i].key, moves[i].button) || (held == i + 1 && down(moves[i].key, moves[i].button))) now = i + 1;
        hold = now && now == held ? hold + 1 : 0;
        held = now;
        if (now && (hold == 0 || (hold >= 20 && hold % 5 == 0))) {
            const auto& m = moves[now - 1];
            if (m.make ? !painter && shop.MoveGroup(m.make) : m.size ? !painter && shop.Resize(m.size) : shop.Move(m.dx, m.dy)) sound.effect(menu::kSoundListMove), dirty = true, rest = 0;
        }
        if (press('S', ps::kTriangle)) painter ? shop.Polish() : shop.NextBrowse(), sound.effect(menu::kSoundListMove), dirty = true, rest = 0;
        if (press('C', ps::kSelect)) close = !close, sound.effect(menu::kSoundListMove), dirty = true;
        if (LeavePressed(window, false)) {
            sound.effect(menu::kSoundBack);
            break;
        }
        if (press(keys::kReturn, ps::kCross)) {
            const int had = state.garage.money;
            shop.Accept();
            if (state.garage.currentCar >= 0) gt2::career::feats::Spent(gt2::career::GarageCarAt(state.garage, state.garage.currentCar), had - state.garage.money, true);
            sound.effect(shop.Refused() ? menu::kSoundBuzzer : menu::kSoundAccept);
            dirty = true;
        }
        sound.field();

        if (rest < kSettle) rest++;
        else if (const uint32_t word = shop.Word(); shown && fitted != word) {
            fitted = word;
            try {
                std::optional<menu::MenuWheelTexture> flat;
                if (const int file = menu::MenuWheelFile(files, word); file >= 0) flat = menu::LoadMenuWheelTexture(vol, files.paths[size_t(file)]);
                carView.SetWheels(flat ? &*flat : nullptr, gt2::rims::Ours(word) ? int(menu::MenuWheelDish(exe, int(word >> 8 & 3))) : -1, word);
            } catch (const std::exception& e) {
                std::printf("wheel shop: wheel %08X: %s\n", word, e.what());
            }
            window.ResetPacing();
        }
        nearness = std::clamp(nearness + (close ? .04 : -.04), 0., 1.);
        if (close) { // a front wheel, a little from ahead: the car turns there the shorter way and waits
            const int left = ((kWheelYaw - yaw + 0x1800) & 0xFFF) - 0x800;
            yaw = (yaw + std::clamp(left, -48, 48)) & 0xFFF;
        } else yaw = (yaw + kPreviewTurn) & 0xFFF;
        if (dirty) {
            budget = 3, waiting = false;
            const auto pixels = shop.Draw(close);
            renderer.UploadExternalTexture(gt2view::MovieView::kTexelBase, uint32_t(pixels.size()), pixels.data());
            dirty = waiting;
        }
        auto items = PageItems(renderer);
        const double aspect = renderer.AspectRatio();
        if (shown) carView.Append(items, WheelShopView(aspect, yaw, nearness, carView.Axle(0)), paint, float(aspect), false);
        window.EndFrame(items, {}, std::chrono::nanoseconds(16'683'333));
    }
    return true;
}

} // namespace gt2game

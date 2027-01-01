#include "body_screen.h"
#include "game/career/achievements.h"

#include <cmath>
#include <chrono>
#include <cstdio>
#include <exception>
#include <memory>
#include <optional>

#include "body_page.h"
#include "game/menu/menu_car.h"
#include "game/menu/menu_runtime.h"
#include "gt2export/rim_paint.h"
#include "gt2formats/car_params.h"
#include "gt2formats/gtmode_tables.h"
#include "gt2vfs/gtfs.h"
#include "gt2view/menu_view.h"
#include "page_window.h"
#include "platform/os/keys.h"
#include "showroom_page.h"
#include "wheel_screen.h"

namespace gt2game {

void RunBodyShop(GameWindow& window, gt2::career::CareerState& state, const gt2::career::CareerData& data, const gt2::MenuPages& pages, const gt2::GtfsVolume& vol, const gt2::GuestImage& exe, const PartsShopSound& sound) {
    namespace ps = gt2::input::ps1;
    namespace keys = gt2::keys;
    namespace menu = gt2::menu;
    const int slot = state.garage.currentCar;
    if (slot < 0) return;
    std::optional<gt2::CarColorNames> colours;
    try {
        colours = gt2::CarColorNames::Load(vol);
    } catch (const std::exception& e) {
        std::printf("body shop: colour names: %s\n", e.what());
    }
    BodyShop shop(state.garage, slot, data, pages, colours ? &*colours : nullptr);
    const menu::MenuWheelFiles files = menu::LoadMenuWheelFiles(vol, exe);

    const PageWindow restore(window);
    auto& renderer = window.Renderer();
    const auto prepare = [&] {
        std::fill_n(renderer.clearColor, 3, 0.f);
        window.SetTitle("Body Shop");
    };
    prepare();
    auto carView = std::make_unique<gt2view::MenuCarView>(renderer, vol);
    constexpr int kSettle = 12; // fields the choice must rest before another body is read
    bool dirty = true, shown = false;
    double sway = 0; // the camera before a part at the car's nose
    int rest = kSettle, yaw = 0, hold = 0, held = 0;
    uint32_t model = 0, asked = 0, look = 0, askedLook = 0;
    const auto lookOf = [&] { return uint32_t(gt2::HasCarbonBonnet(data.tables, gt2::career::GarageCarAt(state.garage, slot).config)) | (shop.Styling() & gt2::styling::kModelBits) << gt2::kLookStyling; };
    const auto show = [&] {
        model = shop.Model(), look = lookOf(), shown = false;
        try {
            const auto& config = gt2::career::GarageCarAt(state.garage, slot).config;
            shown = carView->Use(model, true, look, true);
            if (shown) shop.SetStylingKinds(model, carView->StylingKinds()), shop.SetTakesIconic(model, carView->TakesSpecial()), dirty = true;
            carView->SetStance(gt2::CarStanceOf(data.tables, config));
            const uint32_t word = config.word00;
            const bool ours = gt2::rims::Ours(word);
            std::optional<menu::MenuWheelTexture> picture;
            if (const int file = menu::MenuWheelFile(files, word); file >= 0) picture = menu::LoadMenuWheelTexture(vol, files.paths[size_t(file)]);
            if (shown && (gt2::rims::Dressed(word) || picture)) carView->SetWheels(picture ? &*picture : nullptr, ours ? int(menu::MenuWheelDish(exe, int(word >> 8 & 3))) : -1, word);
        } catch (const std::exception& e) {
            std::printf("body shop: car %08X: %s\n", model, e.what());
        }
        window.ResetPacing();
    };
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
        if (now && (hold == 0 || (hold >= 20 && hold % 5 == 0)) && shop.Move(moves[now - 1].dx, moves[now - 1].dy)) sound.effect(menu::kSoundListMove), dirty = true;
        if (const int turn = press('E', ps::kR1) ? 1 : press('Q', ps::kL1) ? -1 : 0; turn && shop.TurnTab(turn)) sound.effect(menu::kSoundListMove), dirty = true;
        if (LeavePressed(window)) {
            sound.effect(menu::kSoundBack);
            if (!shop.Leave()) break;
            dirty = true;
        } else if (press(keys::kReturn, ps::kCross)) {
            const bool doors = shop.Where() == BodyShop::kDoors;
            const int had = state.garage.money;
            const auto room = shop.Accept();
            if (state.garage.currentCar >= 0) gt2::career::feats::Spent(gt2::career::GarageCarAt(state.garage, state.garage.currentCar), had - state.garage.money, true);
            sound.effect(shop.Refused() ? menu::kSoundBuzzer : menu::kSoundAccept);
            dirty = true;
            if (doors && room == BodyShop::kStyling) sway = 0;
            if (doors && room == BodyShop::kPaint) { // a page with a 3D car of its own
                carView.reset();
                const bool taken = RunWheelShop(window, state, data, vol, exe, sound, true);
                if (window.Closed()) return;
                prepare();
                carView = std::make_unique<gt2view::MenuCarView>(renderer, vol);
                shop.Refresh();
                if (!taken) shop.Refuse("These wheels take no paint. The Wheel Shop has new ones."), sound.effect(menu::kSoundBuzzer);
                model = 0, held = 0;
                continue;
            }
        }
        sound.field();

        const uint32_t wanted = shop.Model(), wantedLook = lookOf();
        if (wanted != asked || wantedLook != askedLook) asked = wanted, askedLook = wantedLook, rest = model ? 0 : kSettle;
        else if (rest < kSettle) rest++;
        if (rest >= kSettle && (wanted != model || wantedLook != look)) show();
        yaw = (yaw + kPreviewTurn) & 0xFFF;
        // The camera stays with the part: at the nose, or at the tail.
        using gt2::styling::Kind;
        const Kind kind = shop.Where() == BodyShop::kStyling ? shop.Part().kind : Kind::kCount;
        const bool nose = kind == Kind::kAngelEyes || kind == Kind::kLampColour, front = nose || kind == Kind::kStrip, tail = kind == Kind::kSpoiler || kind == Kind::kRearLamps;
        if (front || tail) sway += .009, yaw = (front ? 2048 : 4096) + int((nose ? 360 : 520) * std::cos(sway));
        if (dirty) {
            const auto pixels = shop.Draw();
            renderer.UploadExternalTexture(gt2view::MovieView::kTexelBase, uint32_t(pixels.size()), pixels.data());
            dirty = false;
        }
        auto items = PageItems(renderer);
        const double aspect = renderer.AspectRatio();
        if (shown) carView->SetStyling(uint16_t(shop.Styling()), shop.Where() == BodyShop::kStyling);
        if (shown && model == wanted) carView->Append(items, nose ? BodyShopNoseView(aspect, yaw) : BodyShopView(aspect, yaw), shop.Paint(), float(aspect), false);
        window.EndFrame(items, {}, std::chrono::nanoseconds(16'683'333));
    }
}

} // namespace gt2game

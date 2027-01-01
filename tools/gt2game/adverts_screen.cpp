#include "adverts_screen.h"

#include <chrono>
#include <cstdio>
#include <exception>

#include "adverts_page.h"
#include "game/career/tuning.h"
#include "game/menu/menu_runtime.h"
#include "gt2vfs/gtfs.h"
#include "gt2view/menu_view.h"
#include "page_window.h"
#include "parts_page.h"
#include "platform/os/keys.h"
#include "showroom_page.h"

namespace gt2game {

void RunAdverts(GameWindow& window, gt2::career::CareerState& state, const gt2::career::CareerData& data, const gt2::MenuPages& pages, const gt2::GtfsVolume& vol, const PartsShopSound& sound,
                const TestDrive& drive) {
    namespace ps = gt2::input::ps1;
    namespace keys = gt2::keys;
    AdvertsPage page(state.garage, state.record.days, data, pages, [&](uint32_t car, int kind) {
        const auto* text = pages.PartTextOf(car, kind);
        return text ? text->name : CommonPartName(kind);
    });

    CarTexts texts;
    try {
        texts = gt2::ParseUniStrDb(vol.Read(gt2::RegionalDataPath(vol, "carparam/usa_unistrdb.dat", "carparam/eng_unistrdb.dat")));
        page.UseTexts(&texts);
    } catch (const std::exception& e) {
        std::printf("adverts: texts: %s\n", e.what());
    }

    for (bool drives = true; drives && !window.Closed();) {
    drives = false;
    {
    const PageWindow restore(window);
    auto& renderer = window.Renderer();
    std::fill_n(renderer.clearColor, 3, 0.f);
    window.SetTitle("Used cars");
    gt2view::MenuCarView carView(renderer, vol);
    constexpr int kSettle = 12; // fields the list must rest before the car is read
    bool dirty = true, shown = false;
    int rest = kSettle, yaw = 0, hold = 0, held = 0;
    uint32_t car = 0, asked = 0;
    while (window.BeginFrame()) {
        const auto press = [&](int key, uint16_t button) { return window.Pressed(key) || window.PadPressed(button); };
        const auto down = [&](int key, uint16_t button) { return window.Held(key) || (window.Pad().buttons & button) != 0; };
        const struct { int key; uint16_t button; int cars, makes; } moves[] = {
            {keys::kDown, ps::kDown, 1, 0}, {keys::kUp, ps::kUp, -1, 0}, {keys::kPageDown, ps::kR2, AdvertsPage::kRows, 0},
            {keys::kPageUp, ps::kL2, -AdvertsPage::kRows, 0}, {'E', ps::kR1, 0, 1}, {'Q', ps::kL1, 0, -1}};
        int now = 0;
        for (int i = 0; i < 6 && !now; i++)
            if (press(moves[i].key, moves[i].button) || (held == i + 1 && down(moves[i].key, moves[i].button))) now = i + 1;
        hold = now && now == held ? hold + 1 : 0, held = now;
        if (now && (hold == 0 || (hold >= 20 && hold % 5 == 0)))
            if (const auto& m = moves[now - 1]; m.makes ? page.MoveMake(m.makes) : page.Move(m.cars)) sound.effect(gt2::menu::kSoundListMove), dirty = true;
        const bool start = press('O', ps::kStart); // the window also gives the pad's Start as the key S
        if (start) page.NextSort(), sound.effect(gt2::menu::kSoundListMove), dirty = true;
        if (press('D', ps::kSelect)) page.NextShow(), sound.effect(gt2::menu::kSoundListMove), dirty = true;
        if (const int by = int(press(keys::kRight, ps::kRight)) - int(press(keys::kLeft, ps::kLeft)); by && !page.InWanted()) page.MoveOffer(by), sound.effect(gt2::menu::kSoundListMove), dirty = true;
        if (!page.InWanted() && press('N', ps::kCircle)) { // before the way out, which it is on the other pages
            page.OpenWanted(), sound.effect(gt2::menu::kSoundAccept), dirty = true;
            continue;
        }
        if (LeavePressed(window, false)) {
            sound.effect(gt2::menu::kSoundBack);
            if (!page.CloseWanted()) break;
            dirty = true;
        }
        if (drive && !page.InWanted() && press('T', ps::kR3)) {
            dirty = true;
            if (page.CanDrive()) {
                drives = true;
                break;
            }
            if (page.Refused()) sound.effect(gt2::menu::kSoundBuzzer);
        }
        const bool inspect = !start && press('S', ps::kTriangle);
        if (inspect || press(keys::kReturn, ps::kCross)) {
            if (inspect) page.Inspect();
            else page.Accept();
            gt2::career::MarkGarageForDyno(state.garage, data.tables);
            sound.effect(page.Refused() ? gt2::menu::kSoundBuzzer : gt2::menu::kSoundAccept);
            dirty = true;
        }
        sound.field();

        const uint32_t wanted = page.ShownCar();
        if (wanted != asked) asked = wanted, rest = 0;
        else if (rest < kSettle) rest++;
        if (rest >= kSettle && wanted != car) {
            car = wanted, shown = false;
            try {
                shown = car && carView.Use(car);
            } catch (const std::exception& e) {
                std::printf("adverts: car %08X: %s\n", car, e.what());
            }
            window.ResetPacing();
        }
        yaw = (yaw + kPreviewTurn) & 0xFFF;
        if (dirty) {
            const auto pixels = page.Draw();
            renderer.UploadExternalTexture(gt2view::MovieView::kTexelBase, uint32_t(pixels.size()), pixels.data());
            dirty = false;
        }
        auto items = PageItems(renderer);
        const double aspect = renderer.AspectRatio();
        if (shown && car == wanted) carView.Append(items, ShowroomView(aspect, yaw, {.h = AdvertsPage::kCarH}), page.ShownPaint(), float(aspect), false);
        window.EndFrame(items, {}, std::chrono::nanoseconds(16'683'333));
    }
    }
    if (drives) page.Driven(drive(*page.Current())), window.BlockMenuInputUntilRelease();
    }
}

} // namespace gt2game

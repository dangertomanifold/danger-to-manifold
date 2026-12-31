#pragma once
// Ours: the window side of car_review.h, the loop with the 3D car and the buttons.
#include <chrono>
#include <exception>

#include "car_review.h"
#include "game/menu/menu_runtime.h"
#include "gt2view/menu_view.h"
#include "page_window.h"
#include "platform/os/keys.h"

namespace gt2game::review {
template <class Sound> void Run(GameWindow& window, const gt2::career::CareerData& data, const gt2::MenuPages& pages, const gt2::GtfsVolume& vol, const Sound& sound) {
    namespace ps = gt2::input::ps1;
    namespace keys = gt2::keys;
    static uint32_t last = 0;
    static int lastFilter = kAll;
    List list(data, pages);
    for (int i = 0; i < lastFilter; i++) list.NextFilter();
    for (size_t i = 0; i < list.shown.size(); i++) if (list.cars[size_t(list.shown[i])].id == last) list.at = int(i);
    window.BlockMenuInputUntilRelease();
    auto& renderer = window.Renderer();
    gt2view::MenuCarView view(renderer, vol);
    constexpr int kSettle = 12;
    bool dirty = true, shown = false;
    int rest = kSettle, yaw = 0, hold = 0, held = 0, paint = 0;
    uint32_t car = 0, asked = 0;
    while (window.BeginFrame()) {
        const auto press = [&](int key, uint16_t button) { return window.Pressed(key) || window.PadPressed(button); };
        const auto down = [&](int key, uint16_t button) { return window.Held(key) || (window.Pad().buttons & button) != 0; };
        const struct { int key; uint16_t button; int by; } moves[] = {{keys::kDown, ps::kDown, 1}, {keys::kUp, ps::kUp, -1}, {keys::kPageDown, ps::kR2, kRows}, {keys::kPageUp, ps::kL2, -kRows}};
        int now = 0;
        for (int i = 0; i < 4 && !now; i++)
            if (press(moves[i].key, moves[i].button) || (held == i + 1 && down(moves[i].key, moves[i].button))) now = i + 1;
        hold = now && now == held ? hold + 1 : 0;
        held = now;
        const auto moved = [&](bool yes) { if (yes) sound.effect(gt2::menu::kSoundListMove), paint = 0, dirty = true; };
        if (now && (hold == 0 || (hold >= 20 && hold % 4 == 0))) moved(list.Move(moves[now - 1].by));
        const int dx = int(press(keys::kRight, ps::kRight)) - int(press(keys::kLeft, ps::kLeft));
        if (const Entry* e = list.Current(); e && dx && e->paints > 1) paint = (paint + dx + e->paints) % e->paints, sound.effect(gt2::menu::kSoundListMove), dirty = true;
        if (press('N', ps::kStart)) moved(list.NextUnmarked());
        if (press('F', ps::kSelect)) list.NextFilter(), moved(true);
        // not W: the window gives R1 as that key too
        const struct { int key; uint16_t button; Mark mark; } marks[] = {{'R', ps::kTriangle, kRemove}, {keys::kReturn, ps::kCross, kImprove}, {'K', ps::kR1, kKeep}};
        for (const auto& m : marks)
            if (press(m.key, m.button)) {
                sound.effect(list.Set(m.mark) && !list.failed ? gt2::menu::kSoundAccept : gt2::menu::kSoundBuzzer), dirty = true;
                break;
            }
        if (LeavePressed(window, false)) {
            sound.effect(gt2::menu::kSoundBack);
            break;
        }
        sound.field();
        const uint32_t wanted = list.Current() ? list.Current()->id : 0;
        if (wanted != asked) asked = wanted, rest = 0;
        else if (rest < kSettle) rest++;
        if (rest >= kSettle && wanted != car) {
            car = wanted, shown = false;
            try {
                shown = car && view.Use(car);
            } catch (const std::exception& e) {
                std::printf("car review: %08X: %s\n", car, e.what());
            }
            window.ResetPacing();
        }
        yaw = (yaw + kPreviewTurn) & 0xFFF;
        if (dirty) {
            const auto pixels = Draw(list, data, paint);
            renderer.UploadExternalTexture(gt2view::MovieView::kTexelBase, uint32_t(pixels.size()), pixels.data());
            dirty = false;
        }
        auto items = PageItems(renderer);
        const double aspect = renderer.AspectRatio();
        if (shown && car == wanted) view.Append(items, ShowroomView(aspect, yaw), paint, float(aspect), false);
        window.EndFrame(items, {}, std::chrono::nanoseconds(16'683'333));
    }
    if (const Entry* e = list.Current()) last = e->id;
    lastFilter = list.filter;
    window.BlockMenuInputUntilRelease();
}
} // namespace gt2game::review

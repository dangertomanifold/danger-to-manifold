#include "showroom_screen.h"

#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <memory>
#include <optional>
#include <utility>

#include "game/career/tuning.h"
#include "game/menu/menu_runtime.h"
#include "gt2formats/gtmode_tables.h"
#include "gt2vfs/gtfs.h"
#include "gt2view/menu_view.h"
#include "car_review_screen.h"
#include "driver_choice.h"
#include "page_window.h"
#include "platform/os/keys.h"
#include "showroom_page.h"

namespace gt2game {

void RunShowroom(GameWindow& window, gt2::career::CareerState& state, const gt2::career::CareerData& data, const gt2::MenuPages& pages, const gt2::GtfsVolume& vol, bool own, const gt2::MenuPages::Dealer* dealer, ShowroomPlace& place, const PartsShopSound& sound) {
    namespace ps = gt2::input::ps1;
    namespace keys = gt2::keys;
    std::optional<gt2::CarColorNames> colours;
    try {
        colours = gt2::CarColorNames::Load(vol);
    } catch (const std::exception& e) {
        std::printf("showroom: colour names: %s\n", e.what());
    }
    CarTexts texts;
    try {
        texts = gt2::ParseUniStrDb(vol.Read(gt2::RegionalDataPath(vol, "carparam/usa_unistrdb.dat", "carparam/eng_unistrdb.dat")));
    } catch (const std::exception& e) {
        std::printf("showroom: texts: %s\n", e.what());
    }
    std::optional<Showroom> open;
    // The dealer's new, checked used and special cars; Start goes round the ones it has. A sign without cars today opens the next.
    constexpr const char* kLines[] = {"new cars", "used cars", "special cars"};
    std::array<ShowroomPlace, 3> places;
    std::array<bool, 3> has{};
    const auto lineOf = [&](int line) {
        gt2::MenuPages::Dealer d = *dealer;
        d.used = line == 1, d.special = line == 2;
        return d;
    };
    const int sign = !dealer ? 0 : dealer->used ? 1 : dealer->special ? 2 : 0;
    int line = sign;
    if (dealer) {
        for (int i = 0; i < 3; i++) {
            const auto d = lineOf(i);
            has[size_t(i)] = Showroom(state.garage, data, pages, own, &d, nullptr, {}, state.record.days).Listed() > 0;
        }
        for (int i = 0; i < 3 && !has[size_t(line)]; i++) line = (line + 1) % 3;
    }
    const auto next = [&] { // the other cars, or the same when there are none
        int to = line;
        if (dealer) do to = (to + 1) % 3; while (to != line && !has[size_t(to)]);
        return to;
    };
    std::optional<gt2::MenuPages::Dealer> shownDealer;
    const auto enter = [&](const ShowroomPlace& at) {
        if (dealer) shownDealer = lineOf(line);
        open.emplace(state.garage, data, pages, own, shownDealer ? &*shownDealer : nullptr, colours ? &*colours : nullptr, at, state.record.days);
        open->UseTexts(&texts);
        if (next() != line) open->OfferOther(kLines[next()]);
    };
    places[size_t(sign)] = place;
    enter(places[size_t(line)]);
    if (line != sign && sign != 2) open->Instead(sign == 1);

    const PageWindow restore(window);
    auto& renderer = window.Renderer();
    std::fill_n(renderer.clearColor, 3, 0.f);
    window.SetTitle("Showroom");
    std::optional<gt2view::MenuCarView> carView(std::in_place, renderer, vol);
    // Our garage is dark when the door opens: its lamps flicker, then stay on.
    constexpr int kLampsOn = 34;
    constexpr int kTurn = 480; // fields a car stands in the hall before the make's next one takes its place
    const auto lamps = [](int age) { return age < 8 ? .06f : age < 11 ? .7f : age < 17 ? .12f : age < 20 ? .85f : age < 27 ? .3f : std::min(1.f, .75f + float(age - 27) * .035f); };
    int age = open->OwnGarage() ? 0 : kLampsOn, stood = 0;
    constexpr int kSettle = 12; // fields the list must rest before the car is read, so that it scrolls freely
    bool dirty = true, shown = false;
    int rest = kSettle, yaw = 0, hold = 0, held = 0;
    uint32_t car = 0, asked = 0;
    while (window.BeginFrame()) {
        Showroom& room = *open;
        const auto press = [&](int key, uint16_t button) { return window.Pressed(key) || window.PadPressed(button); };
        const auto down = [&](int key, uint16_t button) { return window.Held(key) || (window.Pad().buttons & button) != 0; };
        // One of the list's moves at a time, repeated while it is held.
        const struct { int key; uint16_t button; int cars, makes; } moves[] = {
            {keys::kDown, ps::kDown, 1, 0}, {keys::kUp, ps::kUp, -1, 0}, {keys::kPageDown, ps::kR2, Showroom::Rows(), 0},
            {keys::kPageUp, ps::kL2, -Showroom::Rows(), 0}, {'E', ps::kR1, 0, 1}, {'Q', ps::kL1, 0, -1}};
        int now = 0;
        const bool hall = room.InHall();
        for (int i = 0; i < 6 && !now && !hall; i++)
            if (press(moves[i].key, moves[i].button) || (held == i + 1 && down(moves[i].key, moves[i].button))) now = i + 1;
        hold = now && now == held ? hold + 1 : 0;
        held = now;
        if (now && (hold == 0 || (hold >= 20 && hold % 4 == 0))) {
            const auto& m = moves[now - 1];
            const bool listOnly = room.InSheet() && (m.makes || std::abs(m.cars) > 1); // the page has one car at a time
            if (!listOnly && (m.makes ? room.MoveMake(m.makes) : room.MoveCar(m.cars))) sound.effect(gt2::menu::kSoundListMove), dirty = true;
        }
        const int dy = int(press(keys::kDown, ps::kDown)) - int(press(keys::kUp, ps::kUp));
        const int dx = int(press(keys::kRight, ps::kRight)) - int(press(keys::kLeft, ps::kLeft));
        if (hall && (dx || dy) && room.MoveTile(dx, dx ? 0 : dy)) sound.effect(gt2::menu::kSoundListMove), dirty = true;
        if (!hall && dx && room.MovePaint(dx)) sound.effect(gt2::menu::kSoundListMove), dirty = true;
        if (hall && own && press('X', ps::kTriangle)) {
            sound.effect(gt2::menu::kSoundAccept);
            RunDriverProfile(window, vol);
            dirty = true;
            continue;
        }
        if (hall && own && review::kOn && press('F', ps::kSelect)) {
            sound.effect(gt2::menu::kSoundAccept);
            carView.reset(); // one car at a time in the renderer
            review::Run(window, data, pages, vol, sound);
            if (window.Closed()) break;
            carView.emplace(renderer, vol);
            car = 0, shown = false, dirty = true;
            window.SetTitle("Showroom");
            continue;
        }
        // Before the sort: the window also gives the pad's Start as the key S.
        if (next() != line && !room.InSheet() && press('U', ps::kStart)) {
            places[size_t(line)] = room.Where();
            line = next();
            enter(places[size_t(line)]);
            sound.effect(gt2::menu::kSoundAccept);
            dirty = true;
            continue;
        }
        if (!hall && !room.InSheet() && press('S', ps::kTriangle)) room.NextSort(), sound.effect(gt2::menu::kSoundListMove), dirty = true;
        if (!hall && !room.InSheet() && press('D', ps::kSelect)) room.NextDrive(), sound.effect(gt2::menu::kSoundListMove), dirty = true;
        if (LeavePressed(window, false)) {
            sound.effect(gt2::menu::kSoundBack);
            if (!room.Leave()) break;
            dirty = true;
        }
        if (hall && press(keys::kReturn, ps::kCross)) {
            if (room.Current()) room.Enter(), sound.effect(gt2::menu::kSoundAccept), dirty = true;
        } else if (press(keys::kReturn, ps::kCross) && !room.InSheet()) {
            sound.effect(room.OpenSheet() ? gt2::menu::kSoundAccept : gt2::menu::kSoundBuzzer);
            dirty = true;
        } else if (press(keys::kReturn, ps::kCross)) {
            room.Accept();
            gt2::career::MarkGarageForDyno(state.garage, data.tables); // a bought car can go on the dyno
            sound.effect(room.Refused() ? gt2::menu::kSoundBuzzer : gt2::menu::kSoundAccept);
            dirty = true;
        }
        sound.field();

        const uint32_t wanted = room.Current() ? room.Current()->id : 0;
        if (wanted != asked) asked = wanted, rest = 0;
        else if (rest < kSettle) rest++;
        if (rest >= kSettle && wanted != car) {
            car = wanted;
            shown = false;
            try {
                shown = car && carView->Use(car);
            } catch (const std::exception& e) {
                std::printf("showroom: car %08X: %s\n", car, e.what());
            }
            window.ResetPacing();
        }
        yaw = (yaw + kPreviewTurn) & 0xFFF;
        if (age < kLampsOn) age++;
        stood = room.InHall() && !dirty && shown && car == wanted ? stood + 1 : 0;
        if (stood >= kTurn) stood = 0, dirty = room.ShowNext();
        if (dirty) {
            const auto pixels = room.Draw();
            renderer.UploadExternalTexture(gt2view::MovieView::kTexelBase, uint32_t(pixels.size()), pixels.data());
            dirty = false;
        }
        auto items = PageItems(renderer, lamps(age));
        const double aspect = renderer.AspectRatio();
        if (shown && car == wanted && age >= 27) carView->Append(items, ShowroomView(aspect, yaw, room.CarCell()), room.Paint(), float(aspect), false);
        window.EndFrame(items, {}, std::chrono::nanoseconds(16'683'333));
    }
    places[size_t(line)] = open->Where();
    place = places[size_t(sign)];
}

} // namespace gt2game

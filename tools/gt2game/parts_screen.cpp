#include "parts_screen.h"
#include "achievements_page.h"
#include "pc_overlay.h"
#include "units_page.h"
#include "game/career/achievements.h"
#include "game/career/car_history.h"
#include "gt2formats/manual_swap.h"
#include "gt2formats/chassis_wear.h"
#include "gt2formats/car_wear.h"

#include <chrono>
#include <cstdio>
#include <exception>

#include "game/menu/menu_runtime.h"
#include "gt2formats/png_reader.h"
#include "gt2vfs/gtfs.h"
#include "page_window.h"
#include "race_options.h"
#include "backyard_page.h"
#include "workshop_page.h"
#include "gt2formats/backyard_art.h"
#include "gt2formats/brake_badge_art.h"
#include "gt2formats/engine_extra_art.h"
#include "parts_page.h"
#include "platform/os/keys.h"

namespace gt2game {
namespace {
// The caliper on the photograph of the brakes carries its maker's name. It is painted over, for parts of other makers; `badge`: ours goes on.
void PaintCaliper(PartPicture& p, bool badge) {
    if (p.width != 600 || p.height != 450) return;
    constexpr double kX = 126, kY = 197, kAlongX = .3584, kAlongY = -.9336; // the middle of the emblem, and where the name runs
    constexpr double kFrom = -25, kTo = 157, kHalf = 24, kSoft = 4;
    const auto at = [&](double along, double across) -> double { // the grey of the metal there
        const int x = int(kX + along * kAlongX - across * kAlongY + .5), y = int(kY + along * kAlongY + across * kAlongX + .5);
        return double(p.px[size_t(y) * 600 + size_t(x)] & 0xFF);
    };
    std::vector<double> shade; // along the name, from its right side: bare metal, no edge of the caliper
    for (int i = int(kFrom); i <= int(kTo); i++) {
        std::array<double, 5> v;
        for (int k = 0; k < 5; k++) v[size_t(k)] = at(i, 19 + k);
        std::nth_element(v.begin(), v.begin() + 2, v.end()), shade.push_back(v[2]);
    }
    std::vector<double> smooth(shade.size());
    for (size_t i = 0; i < shade.size(); i++) {
        double sum = 0, n = 0;
        for (size_t k = i < 12 ? 0 : i - 12; k < std::min(shade.size(), i + 13); k++) sum += std::min(shade[k], 24.), n++;
        smooth[i] = sum / n;
    }
    for (int y = 0; y < 450; y++) for (int x = 0; x < 600; x++) {
        const double along = (x - kX) * kAlongX + (y - kY) * kAlongY, across = -(x - kX) * kAlongY + (y - kY) * kAlongX;
        const double inside = std::min({along - kFrom, kTo - along, kHalf - std::abs(across)});
        if (inside <= 0) continue;
        uint32_t& px = p.px[size_t(y) * 600 + size_t(x)];
        const double share = std::min(1., inside / kSoft);
        const auto grey = uint32_t(double(px & 0xFF) * (1 - share) + smooth[size_t(along - kFrom)] * share + .5);
        px = 0xFF000000u | grey * 0x010101u;
    }
    if (!badge) return;
    namespace art = gt2::brake_badge_art;
    const gt2::PngImage ink = gt2::DecodePng({std::begin(art::kPng), std::end(art::kPng)});
    for (int y = 0; y < int(ink.height); y++) for (int x = 0; x < int(ink.width); x++) {
        uint32_t& px = p.px[size_t(y + art::kTop) * 600 + size_t(x + art::kLeft)];
        const uint32_t share = ink.rgba[(size_t(y) * ink.width + size_t(x)) * 4];
        px = 0xFF000000u | (((px & 0xFF) * (255 - share) + 236 * share + 127) / 255) * 0x010101u;
    }
}
} // namespace

PartPicture LoadPartPicture(const gt2::GtfsVolume& vol, const std::string& name) {
    if (name == "brakes-bembro") {
        PartPicture bare = LoadPartPicture(vol, "brakes");
        PaintCaliper(bare, true);
        return bare;
    }
    PartPicture out;
    try {
        const auto* file = vol.Find("carparam/parts/" + name + ".png");
        auto built = file ? std::span<const unsigned char>{} : gt2::backyard_art::Find(name); // in the program itself
        if (!file && built.empty()) built = gt2::engine_extra_art::Find(name);
        if (!file && built.empty()) return out;
        const gt2::PngImage png = file ? gt2::DecodePng(vol.Read(*file)) : gt2::DecodePng({built.begin(), built.end()});
        out.width = png.width, out.height = png.height;
        out.px.resize(size_t(png.width) * size_t(png.height));
        for (size_t i = 0; i < out.px.size(); i++)
            out.px[i] = uint32_t(png.rgba[i * 4]) | uint32_t(png.rgba[i * 4 + 1]) << 8 | uint32_t(png.rgba[i * 4 + 2]) << 16 | 0xFF000000u;
        if (name == "brakes") PaintCaliper(out, false);
    } catch (const std::exception& e) {
        std::printf("parts shop: picture %s: %s\n", name.c_str(), e.what());
        out = {};
    }
    return out;
}

void RunPartsShop(GameWindow& window, gt2::career::CareerState& state, const gt2::career::CareerData& data, const gt2::MenuPages& names, const gt2::GtfsVolume& vol, int kind, const PartsShopSound& sound,
                  const std::function<GripFigures(const gt2::CarConfig&, bool)>& grip) {
    namespace ps = gt2::input::ps1;
    namespace keys = gt2::keys;
    auto& garage = state.garage;
    const int slot = garage.currentCar;
    if (slot < 0) return;
    const auto* info = data.cars.Find(gt2::career::GarageCarAt(garage, slot).carId);
    PartsShop shop(garage, slot, kind, data, names, info ? info->name : "?", [&](const std::string& name) { return LoadPartPicture(vol, name); }, grip);

    const PageWindow restore(window);
    auto& renderer = window.Renderer();
    std::fill_n(renderer.clearColor, 3, 0.f);
    window.SetTitle(kind == PartsShop::kAll ? "Tuning Shop" : "Parts shop");
    bool dirty = true;
    while (window.BeginFrame()) {
        const auto press = [&](int key, uint16_t button) { return window.Pressed(key) || window.PadPressed(button); };
        const int dy = int(press(keys::kDown, ps::kDown)) - int(press(keys::kUp, ps::kUp));
        if (dy && shop.Move(dy)) sound.effect(gt2::menu::kSoundListMove), dirty = true;
        const int dx = int(press(keys::kRight, ps::kRight)) - int(press(keys::kLeft, ps::kLeft));
        if (dx && shop.Resize(dx)) sound.effect(gt2::menu::kSoundListMove), dirty = true;
        const int group = int(press('E', ps::kR1)) - int(press('Q', ps::kL1));
        if (group && shop.MoveGroup(group)) sound.effect(gt2::menu::kSoundListMove), dirty = true;
        if (LeavePressed(window)) {
            sound.effect(gt2::menu::kSoundBack);
            break;
        }
        if (press(keys::kReturn, ps::kCross)) {
            const int had = state.garage.money;
            shop.Accept();
            if (state.garage.currentCar >= 0) gt2::career::feats::Spent(gt2::career::GarageCarAt(state.garage, state.garage.currentCar), had - state.garage.money, false);
            sound.effect(shop.Refused() ? gt2::menu::kSoundBuzzer : gt2::menu::kSoundAccept);
            dirty = true;
        }
        sound.field();
        if (dirty) {
            const auto pixels = shop.Draw();
            renderer.UploadExternalTexture(gt2view::MovieView::kTexelBase, uint32_t(pixels.size()), pixels.data());
            dirty = false;
        }
        window.EndFrame(PageItems(renderer), {}, std::chrono::nanoseconds(16'683'333));
    }
}

void RunAchievements(GameWindow& window, const gt2::career::CareerState& state, const PartsShopSound& sound) {
    namespace ps = gt2::input::ps1;
    namespace keys = gt2::keys;
    AchievementsPage page(state.garage.money, int(state.record.days));
    const PageWindow restore(window);
    auto& renderer = window.Renderer();
    std::fill_n(renderer.clearColor, 3, 0.f);
    window.SetTitle("Achievements");
    bool dirty = true;
    while (window.BeginFrame()) {
        const auto press = [&](int key, uint16_t button) { return window.Pressed(key) || window.PadPressed(button); };
        const int side = int(press('E', ps::kR1) || press(keys::kRight, ps::kRight)) - int(press('Q', ps::kL1) || press(keys::kLeft, ps::kLeft));
        const int down = int(press(keys::kDown, ps::kDown)) - int(press(keys::kUp, ps::kUp));
        if ((side && page.Category(side)) || (down && page.Move(down))) sound.effect(gt2::menu::kSoundListMove), dirty = true;
        if (LeavePressed(window)) {
            sound.effect(gt2::menu::kSoundBack);
            break;
        }
        sound.field();
        if (std::exchange(dirty, false)) {
            const auto pixels = page.Draw();
            renderer.UploadExternalTexture(gt2view::MovieView::kTexelBase, uint32_t(pixels.size()), pixels.data());
        }
        window.EndFrame(PageItems(renderer), {}, std::chrono::nanoseconds(16'683'333));
    }
}

void RunUnits(GameWindow& window, const PartsShopSound& sound) {
    namespace ps = gt2::input::ps1;
    namespace keys = gt2::keys;
    UnitsPage page(OverlayUnits());
    const PageWindow restore(window);
    auto& renderer = window.Renderer();
    std::fill_n(renderer.clearColor, 3, 0.f);
    window.SetTitle("Units");
    bool dirty = true;
    while (window.BeginFrame()) {
        const auto press = [&](int key, uint16_t button) { return window.Pressed(key) || window.PadPressed(button); };
        const int side = int(press(keys::kRight, ps::kRight)) - int(press(keys::kLeft, ps::kLeft));
        const int down = int(press(keys::kDown, ps::kDown)) - int(press(keys::kUp, ps::kUp));
        if (down) page.Move(down);
        if (side) page.Change(side), SetOverlayUnits(page.Choice());
        if (side || down) sound.effect(gt2::menu::kSoundListMove), dirty = true;
        if (press(keys::kReturn, ps::kCross)) { // OK: the choice is kept already
            sound.effect(gt2::menu::kSoundAccept);
            break;
        }
        if (LeavePressed(window)) {
            sound.effect(gt2::menu::kSoundBack);
            break;
        }
        sound.field();
        if (std::exchange(dirty, false)) {
            const auto pixels = page.Draw();
            renderer.UploadExternalTexture(gt2view::MovieView::kTexelBase, uint32_t(pixels.size()), pixels.data());
        }
        window.EndFrame(PageItems(renderer), {}, std::chrono::nanoseconds(16'683'333));
    }
}

void RunWorkshop(GameWindow& window, gt2::career::CareerState& state, const gt2::career::CareerData& data, int slot, const PartsShopSound& sound, bool scanner) {
    namespace ps = gt2::input::ps1;
    namespace keys = gt2::keys;
    if (slot < 0 || slot >= state.garage.count) return;
    const auto* info = data.cars.Find(gt2::career::GarageCarAt(state.garage, slot).carId);
    WorkshopPage page(state.garage, slot, data, info ? gt2::manual::NameOf(data.tables, info->carId, gt2::career::GarageCarAt(state.garage, slot).config, info->name) : "?", scanner, state.record.days);
    const PageWindow restore(window);
    auto& renderer = window.Renderer();
    std::fill_n(renderer.clearColor, 3, 0.f);
    window.SetTitle(scanner ? "OBD scanner" : "Workshop");
    bool dirty = true;
    while (window.BeginFrame()) {
        const auto press = [&](int key, uint16_t button) { return window.Pressed(key) || window.PadPressed(button); };
        const int dy = int(press(keys::kDown, ps::kDown)) - int(press(keys::kUp, ps::kUp));
        if (dy && page.Move(dy)) sound.effect(gt2::menu::kSoundListMove), dirty = true;
        if (LeavePressed(window, false)) {
            sound.effect(gt2::menu::kSoundBack);
            break;
        }
        const bool fresh = press('Y', ps::kTriangle);
        if (fresh || press(keys::kReturn, ps::kCross)) {
            const auto before = gt2::wear::Of(gt2::career::GarageCarAt(state.garage, slot).config);
            const int had = state.garage.money;
            const bool changed = page.Accept(fresh);
            if (changed && !scanner) {
                namespace feats = gt2::career::feats;
                const auto& car = gt2::career::GarageCarAt(state.garage, slot);
                if (had != state.garage.money || !(gt2::wear::Of(car.config) == before)) {
                    const std::string mended = feats::CarNote("repairs", car);
                    feats::SetNote(mended, feats::Note(mended) + 1), feats::Reach(feats::kBestFriend, feats::Note(mended));
                }
                const auto parts = gt2::DynoPartsOf(data.tables, car.config);
                if (feats::Note(feats::CarNote("beater", car)) > 0 && gt2::wear::FaultsOf(gt2::wear::Of(car.config), parts).empty() && !gt2::wear::NoStart(gt2::wear::Of(car.config)) &&
                    gt2::chassis::NotesOf(gt2::career::history::ChassisOf(car), parts.diesel).empty()) feats::Unlock(feats::kGoodAsNew);
                feats::Save();
            }
            sound.effect(page.Refused() ? gt2::menu::kSoundBuzzer : gt2::menu::kSoundAccept);
            dirty = true;
        }
        sound.field();
        if (dirty) {
            const auto pixels = page.Draw();
            renderer.UploadExternalTexture(gt2view::MovieView::kTexelBase, uint32_t(pixels.size()), pixels.data());
            dirty = false;
        }
        window.EndFrame(PageItems(renderer), {}, std::chrono::nanoseconds(16'683'333));
    }
}

void RunBackyard(GameWindow& window, gt2::career::CareerState& state, const gt2::career::CareerData& data, int slot, const PartsShopSound& sound) {
    namespace ps = gt2::input::ps1;
    namespace keys = gt2::keys;
    if (slot < 0 || slot >= state.garage.count) return;
    const auto* info = data.cars.Find(gt2::career::GarageCarAt(state.garage, slot).carId);
    BackyardPage page(state.garage, slot, data, info ? gt2::manual::NameOf(data.tables, info->carId, gt2::career::GarageCarAt(state.garage, slot).config, info->name) : "?", state.record.days, backyardEvents);
    const PageWindow restore(window);
    auto& renderer = window.Renderer();
    std::fill_n(renderer.clearColor, 3, 0.f);
    window.SetTitle("Backyard Mods");
    bool dirty = true;
    while (window.BeginFrame()) {
        const auto press = [&](int key, uint16_t button) { return window.Pressed(key) || window.PadPressed(button); };
        const int dy = int(press(keys::kDown, ps::kDown)) - int(press(keys::kUp, ps::kUp));
        if (dy && page.Move(dy)) sound.effect(gt2::menu::kSoundListMove), dirty = true;
        const int dx = int(press(keys::kRight, ps::kRight)) - int(press(keys::kLeft, ps::kLeft));
        if (dx && page.Turn(dx)) sound.effect(gt2::menu::kSoundListMove), dirty = true;
        if (LeavePressed(window)) {
            if (page.Back()) { sound.effect(gt2::menu::kSoundAccept), dirty = true; continue; }
            sound.effect(gt2::menu::kSoundBack);
            break;
        }
        if (press(keys::kReturn, ps::kCross)) {
            page.Accept();
            sound.effect(page.Refused() ? gt2::menu::kSoundBuzzer : gt2::menu::kSoundAccept);
            dirty = true;
        }
        sound.field();
        if (dirty) {
            const auto pixels = page.Draw();
            renderer.UploadExternalTexture(gt2view::MovieView::kTexelBase, uint32_t(pixels.size()), pixels.data());
            dirty = false;
        }
        window.EndFrame(PageItems(renderer), {}, std::chrono::nanoseconds(16'683'333));
    }
}

} // namespace gt2game

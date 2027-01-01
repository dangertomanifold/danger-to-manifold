#include "car_sheet_screen.h"

#include <chrono>
#include <cstdio>
#include <exception>
#include <optional>

#include "car_sheet.h"
#include "game/career/car_history.h"
#include "game/menu/menu_car.h"
#include "game/menu/menu_runtime.h"
#include "gt2export/fitted_rims.h"
#include "gt2formats/manual_swap.h"
#include "gt2formats/special_paint.h"
#include "gt2formats/car_params.h"
#include "gt2formats/styling.h"
#include "gt2formats/gtmode_tables.h"
#include "gt2vfs/gtfs.h"
#include "gt2view/menu_view.h"
#include "page_window.h"
#include "platform/os/keys.h"
#include "showroom_page.h"
#include "gt2formats/car_versions.h"

namespace gt2game {

void RunCarSheet(GameWindow& window, const gt2::career::CareerState& state, const gt2::career::CareerData& data, const gt2::MenuPages& pages, const gt2::GtfsVolume& vol, const gt2::GuestImage& exe, int index, const PartsShopSound& sound) {
    namespace ps = gt2::input::ps1;
    namespace keys = gt2::keys;
    namespace menu = gt2::menu;
    const auto& car = gt2::career::GarageCarAt(state.garage, index);
    const auto* body = data.cars.Find(car.modelId);
    const int paint = body ? int(body->ShownPaint(car.paint)) : 0;

    CarSheet sheet;
    sheet.id = car.carId, sheet.place = "My garage";
    for (const auto& s : pages.ShowroomCars())
        if (s.id == car.carId) {
            for (const char ch : s.name) if (ch != ' ' || (!sheet.whole.empty() && sheet.whole.back() != ' ')) sheet.whole += ch; // GT4 pads some names
            const bool ours = s.make == pages.ShowroomOwnBrand();
            sheet.make = ours ? sheet.whole.substr(0, sheet.whole.find(' ')) : s.make, sheet.gt4 = !ours, sheet.year = s.year;
        }
    if (sheet.whole.empty())
        if (const auto* info = data.cars.Find(car.carId)) sheet.whole = info->name, sheet.make = info->name.substr(0, info->name.find(' '));
    sheet.name = sheet.whole.starts_with(sheet.make + " ") ? sheet.whole.substr(sheet.make.size() + 1) : sheet.whole;
    if (const auto row = gt2::FindCatalogueRow(data.tables, car.carId); row && !sheet.year) sheet.year = gt2::CarCatalogueAt(data.tables, *row).year;
    if (sheet.year && sheet.year < 100) sheet.year += sheet.year < 30 ? 2000 : 1900;
    sheet.year = gt2::CarYear(car.carId, sheet.whole, sheet.year);
    if (const std::string full = gt2::manual::Converted(data.tables, car.config) ? gt2::PlainCarName(gt2::FullCarName(car.carId, sheet.whole)) : gt2::FullCarName(car.carId, sheet.whole); full != sheet.whole) sheet.name = full.starts_with(sheet.make + " ") ? full.substr(sheet.make.size() + 1) : full;
    CarTexts texts;
    try {
        texts = gt2::ParseUniStrDb(vol.Read(gt2::RegionalDataPath(vol, "carparam/usa_unistrdb.dat", "carparam/eng_unistrdb.dat")));
        const auto colours = gt2::CarColorNames::Load(vol);
        if (body) {
            const auto names = colours.NameIndices(size_t(data.cars.IndexOf(car.modelId)), body->paintIds.size());
            if (size_t(paint) < names.size() && names[size_t(paint)] < colours.NameCount()) sheet.paintName = colours.Name(names[size_t(paint)]);
        }
    } catch (const std::exception& e) {
        std::printf("car sheet: texts: %s\n", e.what());
    }
    if (const uint32_t iconic = gt2::special::IndexNumber(uint32_t(paint))) sheet.chips = {gt2::special::Chip(gt2::special::Of(iconic).rgb)}, sheet.paintName = gt2::special::Of(iconic).name;
    else if (body && size_t(paint) < body->chipColors.size()) sheet.chips = {body->chipColors[size_t(paint)]};
    if (const auto stock = gt2::CatalogueCarConfig(data.tables, car.carId))
        if (auto figures = FiguresOf(data, *stock, &texts)) sheet.factory = std::move(*figures);
    sheet.mine = FiguresOf(data, car.config, &texts);
    if (!sheet.mine) sheet.mine = sheet.factory;
    sheet.km = int(gt2::career::history::Km(car)), sheet.turnedBack = gt2::career::history::TurnedBack(car);
    if (const auto best = gt2::career::history::BestQuarter(car)) sheet.quarterMs = best->value;
    sheet.price = gt2::career::CataloguePrice(data.tables, car.carId), sheet.worth = gt2::career::SalePrice(data.tables, car), sheet.money = state.garage.money;
    sheet.hints = "{X}back";

    const PageWindow restore(window);
    auto& renderer = window.Renderer();
    std::fill_n(renderer.clearColor, 3, 0.f);
    window.SetTitle("Car");
    gt2view::MenuCarView carView(renderer, vol);
    const auto pixels = DrawCarSheet(sheet);
    renderer.UploadExternalTexture(gt2view::MovieView::kTexelBase, uint32_t(pixels.size()), pixels.data());
    bool shown = false;
    try { // as it stands in the garage: its rims, its stance, its bonnet
        shown = carView.Use(car.modelId, true, gt2::LookOf(data.tables, car.config));
        const uint32_t word = car.config.word00;
        const bool ours = gt2::rims::Ours(word);
        std::optional<menu::MenuWheelTexture> picture;
        const auto files = menu::LoadMenuWheelFiles(vol, exe);
        if (const int file = menu::MenuWheelFile(files, word); file >= 0) picture = menu::LoadMenuWheelTexture(vol, files.paths[size_t(file)]);
        if (shown && (ours || picture)) carView.SetWheels(picture ? &*picture : nullptr, ours ? int(menu::MenuWheelDish(exe, int(word >> 8 & 3))) : -1, word);
        if (shown) carView.SetStance(gt2::CarStanceOf(data.tables, car.config));
    } catch (const std::exception& e) {
        std::printf("car sheet: car %08X: %s\n", car.modelId, e.what());
    }
    window.ResetPacing();
    int yaw = 0;
    while (window.BeginFrame()) {
        if (LeavePressed(window) || window.Pressed(keys::kReturn) || window.PadPressed(ps::kCross)) {
            sound.effect(menu::kSoundBack);
            break;
        }
        sound.field();
        yaw = (yaw + kPreviewTurn) & 0xFFF;
        auto items = PageItems(renderer);
        const double aspect = renderer.AspectRatio();
        if (shown) carView.Append(items, ShowroomView(aspect, yaw, Showroom::kSheetCell), paint, float(aspect), false);
        window.EndFrame(items, {}, std::chrono::nanoseconds(16'683'333));
    }
}

} // namespace gt2game

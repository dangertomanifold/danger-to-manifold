// The Car Setup page (tools/gt2game/setup_page.h) on real cars: gt2setuppagechecks <disc> [out folder for pictures]
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>

#include "game/career/garage.h"
#include "game/career/tuning.h"
#include "gt2export/png_writer.h"
#include "gt2formats/car_info.h"
#include "gt2formats/car_params.h"
#include "gt2formats/gtmode_tables.h"
#include "gt2vfs/disc_image.h"
#include "gt2vfs/gtfs.h"
#include "setup_page.h"

using namespace gt2;
using namespace gt2::career;
using gt2game::CarSetupPage;

static int failures = 0;
static void Check(bool ok, const char* what, const std::string& who = "") {
    if (!ok) failures++, std::printf("FAILED: %s %s\n", what, who.c_str());
}

// The figures on the page: they follow the settings, and nothing moves by itself.
static void CheckFigures(const DiscImage& disc, const GtfsVolume& vol, const CareerData& data, const char* folder) {
    gt2game::GripPad pad(disc, vol, data.tables);
    const auto measured = [&](const CarConfig& c) { gt2game::SetupFigures f{pad.Of(c)}; f.top = pad.TopSpeed(c); return f; };
    std::vector<uint8_t> scratch(0x400);
    const BuildScratch work{scratch.data()};
    for (const char* id : {"zbc3n", "n234n", "zft6n"}) {
        auto save = std::make_unique<CareerState>(NewCareer({}));
        auto& g = save->garage;
        g.money = 99999999;
        TuneSheet sheet;
        if (BuyCar(g, PackCarId(id), 0, 0, data, sheet, work) < 0) { std::printf("no %s\n", id); continue; }
        auto& car = GarageCarAt(g, 0);
        std::memset(car.partsOwned, 0xFF, sizeof car.partsOwned);
        for (const int kind : {0x25, 0x0F, 0x18}) FitPartToCar(g, 0, kind, car.paint, 1, data, work);
        CarSetupPage page(car, data, id, [](int kind) { return "part " + std::to_string(kind); }, measured);
        const auto before = page.FiguresBefore();
        Check(before.pad.measured && before.top > 80 && before.top < 450, "no figures", id);
        page.Measure();
        Check(page.FiguresNow().top == before.top && page.FiguresNow().pad.corner[0] == before.pad.corner[0], "the figures moved by themselves", id);
        const auto to = [&](int setting, int entry) {
            for (size_t t = 0; t <= page.Tabs().size(); t++, page.MoveTab(1))
                for (size_t i = 0; i < page.Tabs()[size_t(page.CurrentTab())].rows.size(); i++, page.Move(1))
                    if (page.Current()->setting == setting && page.Current()->entry == entry) return true;
            return false;
        };
        const auto set = [&](int setting, int entry, int by) {
            Check(to(setting, entry) && page.Change(by), "a setting is missing", id);
            page.Measure();
            return page.FiguresNow();
        };
        const auto lean = set(kSettingCamber, 0, 10000);
        Check(lean.pad.corner[0] < before.pad.corner[0] - .05 && lean.pad.braking > before.pad.braking + 1, "the most front camber costs nothing", id);
        page.Default();
        const auto low = set(kSettingGearAuto, 0, -10000);
        Check(low.top < before.top - 5, "the shortest gearbox is as fast", id);
        Check(page.FiguresBefore().top == before.top, "the figures before moved", id);
        page.Default();
        page.Measure();
        page.Change(10000);
        if (folder) {
            page.Measure();
            const auto pixels = page.Draw();
            WritePngRgba(std::string(folder) + "/setup-" + id + ".png", 1280, 720, {reinterpret_cast<const uint8_t*>(pixels.data()), pixels.size() * 4});
        }
    }
}

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    const DiscImage disc(argv[1]);
    const GtfsVolume vol(disc);
    const CareerData data = CareerData::Load(disc, vol);
    const auto& t = data.tables;
    std::vector<uint8_t> scratch(0x400);
    const BuildScratch work{scratch.data()};
    const auto name = [](int kind) { return "part " + std::to_string(kind); };
    int cars = 0, sliders = 0;
    const size_t step = std::max<size_t>(1, data.cars.Count() / 150); // a look at every kind of car
    for (size_t i = 0; i < data.cars.Count(); i += step) {
        const auto& info = data.cars.BaseAt(i);
        const auto stock = CatalogueCarConfig(t, info.carId);
        if (!stock) continue;
        auto save = std::make_unique<CareerState>(NewCareer({}));
        auto& g = save->garage;
        const std::array<uint8_t, 7> none{};
        const std::string who = UnpackCarId(info.carId);
        if (!AppendGarageCar(g, info.carId, 0, *stock, 1000, false, false, none.data(), t, work)) { Check(false, "no garage car", who); continue; }
        cars++;
        auto& car = GarageCarAt(g, 0);
        const auto came = car;
        { // looking changes nothing
            CarSetupPage page(car, data, "x", name);
            for (size_t k = 0; k < page.Tabs().size(); k++) page.MoveTab(1);
            Check(!page.Changed(), "the page changed a car by itself", who);
            page.Commit();
            Check(!std::memcmp(&came, &car, sizeof car), "leaving wrote the car", who);
        }
        car.config.byte7B = 5; // a gauge and a drift part: neither the parts nor the gears may touch them
        std::memset(car.partsOwned, 0xFF, sizeof car.partsOwned);
        for (const int kind : {0x25, 2, 15, 0x19, 0x26, 0, 0x22}) FitPartToCar(g, 0, kind, car.paint, 1, data, work);
        CarSetupPage page(car, data, "x", name);
        for (size_t tab = 0; tab < page.Tabs().size(); tab++, page.MoveTab(1)) {
            const size_t rows = page.Tabs()[tab].rows.size();
            for (size_t row = 0; row < rows; row++, page.Move(1)) {
                const auto r = *page.Current();
                if (r.Locked()) { Check(!page.Change(1) && !page.Default(), "a locked setting moved", who); continue; }
                if (r.Fixed()) continue;
                sliders++;
                page.Change(-10000);
                Check(page.Current()->at == r.low, "the slider does not reach its lower end", who + " " + r.name);
                page.Change(10000);
                Check(page.Current()->at == r.high, "the slider does not reach its upper end", who + " " + r.name);
                Check(!page.Change(1), "the slider leaves its range", who);
                page.Default();
                Check(page.Current()->at == page.Current()->usual, "the default is not the usual value", who + " " + r.name + r.side);
            }
        }
        // The race menu's way gives the same car, and what is saved is what the page showed.
        CarSetupPage again(car, data, "x", name);
        if (again.Current() && !again.Current()->Fixed()) {
            auto twin = std::make_unique<CareerState>(*save);
            again.Change(-3);
            const auto shown = again.Stance();
            again.Commit();
            AdjustSetting(twin->garage, 0, again.Current()->setting, again.Current()->entry, -3, data, work);
            Check(!std::memcmp(&GarageCarAt(twin->garage, 0), &car, sizeof car), "not as the race menu sets it", who);
            const auto saved = CarStanceOf(t, car.config);
            Check(shown.drop == saved.drop && shown.wheels.camber == saved.wheels.camber, "the saved car stands differently", who);
        }
        page.Commit();
        Check(car.config.byte7B == 5, "the gauges and drift parts changed", who);
    }
    CheckFigures(disc, vol, data, argc > 2 ? argv[2] : nullptr);
    Check(cars > 50 && sliders > 500, "too few cars or sliders");
    for (const double aspect : {4.0 / 3, 16.0 / 9, 21.0 / 9}) { // the cell stays on the screen
        const auto v = gt2game::SetupView(aspect, {});
        Check(v.w > 0 && v.h > 0 && v.x0 >= 0 && v.x0 + v.w <= 256 + 256 * std::max(1.0, aspect * .75), "the car's cell leaves the page");
    }
    std::printf("%d cars, %d sliders, %d failures\n", cars, sliders, failures);
    return failures ? 1 : 0;
}

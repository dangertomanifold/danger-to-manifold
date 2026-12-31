// The power cap of a race (car_params.h SetPowerCap): the capped curve, the pits, the replay, who may, the pages. argv: assets, a folder for the pictures.
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
#include <stdexcept>

#include "../tools/gt2game/driver_choice.h"
#include "../tools/gt2game/events_page.h"
#include "game/career/garage.h"
#include "game/career/tuning.h"
#include "game/sim/fixed.h"
#include "game/sim/race_sim.h"
#include "gt2export/png_writer.h"
#include "gt2formats/car_info.h"
#include "gt2formats/car_wear.h"
#include "gt2formats/dyno_tune.h"
#include "gt2formats/replay.h"
using namespace gt2;
static void Check(bool ok, const std::string& what) { if (!ok) throw std::runtime_error(what); }

struct Built { sim::CarParams record{}; int power = 0; std::unique_ptr<sim::CarBody> body = std::make_unique<sim::CarBody>(); };
static Built Build(const CarParamTables& t, CarConfig c) {
    Built b;
    career::BuildMenuRecord(t, c, b.record);
    uint8_t figures[0x200]{};
    auto copy = b.record;
    b.power = career::CarPowerFigures(copy, figures);
    std::memset(static_cast<void*>(b.body.get()), 0, sizeof(sim::CarBody));
    copy = b.record;
    sim::SetupEngine(*b.body, copy, 0);
    return b;
}

int main(int argc, char** argv) {
    try {
        Check(argc > 2, "assets, a folder");
        const std::string assets = argv[1], out = argv[2];
        std::ifstream f(assets + "/carparam/usa_gtmode_data.dat.gz", std::ios::binary), n(assets + "/.carinfoa", std::ios::binary);
        const CarParamTables t(std::vector<uint8_t>{std::istreambuf_iterator<char>(f), {}});
        const CarInfoDirectory cars(std::vector<uint8_t>(std::istreambuf_iterator<char>(n), {}));
        int all = 0, open = 0, stock = 0, none = 0;
        double worst = 0;
        for (size_t i = 0; i < t.RowCount(kCarCatalogueTable); i++) {
            uint32_t id = 0;
            std::memcpy(&id, t.Row(kCarCatalogueTable, i).data(), 4);
            const auto sold = id ? CatalogueCarConfig(t, id) : std::nullopt;
            if (!sold) continue;
            const std::string name = UnpackCarId(id);
            CarConfig c = *sold;
            Check(PowerCapOf(c) == 0, name + ": sold with a cap");
            const auto fit = [&](int kind, uint16_t& to) { if (const int row = career::PartRow(t, kind, id); row >= 0) to = uint16_t(row); };
            if (all % 2) fit(6, c.computer), fit(0x2F, c.turboKit), fit(0x10, c.intercooler); // every other car with a turbo
            const Built full = Build(t, c);
            all++;
            const auto ecu = PowerCapEcuOf(t, c);
            (ecu == PowerCapEcu::kOpen ? open : ecu == PowerCapEcu::kStock ? stock : none)++;
            for (const int cap : {full.power + 10, full.power * 95 / 100, full.power * 7 / 10, full.power / 2}) {
                CarConfig capped = c;
                SetPowerCap(capped, cap);
                Check(PowerCapOf(capped) == cap, name + ": the cap is not kept");
                const Built b = Build(t, capped);
                Check(b.power <= cap, name + ": " + std::to_string(b.power) + " PS over the cap of " + std::to_string(cap));
                if (cap < full.power && cap > 40) {
                    worst = std::max(worst, double(cap - b.power));
                    Check(b.power >= cap - 5 && b.power >= cap * .93, name + ": far under the cap");
                }
                for (int k = 0; k < full.body->engineTorqueCount; k++) {
                    Check(b.body->engineTorqueYs[k] <= full.body->engineTorqueYs[k] && b.body->engineTorqueYs[k] > 0, name + ": more torque than before");
                    if (cap > full.power) Check(b.body->engineTorqueYs[k] == full.body->engineTorqueYs[k], name + ": a cap above its power changes it");
                }
                if (cap < full.power) Check(b.body->engineTorqueYs[0] == full.body->engineTorqueYs[0] || int64_t(full.body->engineTorqueYs[0]) * (full.body->engineTorqueXs[0] * 60ll >> 12) / 28067 > cap * 95 / 100, name + ": low revs are held down too");
            }
        }
        std::cout << all << " cars; open ECU " << open << ", stock " << stock << ", none " << none << "; at most " << worst << " PS under the cap\n";

        const auto of = [&](const char* id) { return *CatalogueCarConfig(t, PackCarId(id)); };
        CarConfig bmw = of("zbc3n");
        bmw.pad82 = dyno::kNoMap;
        Check(PowerCapEcuOf(t, bmw) == PowerCapEcu::kStock, "a stock ECU can be capped");
        bmw.computer = uint16_t(career::PartRow(t, 6, PackCarId("zbc3n")));
        Check(PowerCapEcuOf(t, bmw) == PowerCapEcu::kOpen, "a bought ECU cannot be capped");
        Check(PowerCapEcuOf(t, of("zvg1n")) == PowerCapEcu::kNone && PowerCapEcuOf(t, of("zhc3n")) == PowerCapEcu::kNone, "carburettors have an ECU");
        std::cout << "AE86 N2: " << int(PowerCapEcuOf(t, of("zto2n"))) << " (0 = open)\n";

        // A worn turbo, repaired in the pits: the race's cap still holds, and what is below it comes back.
        bmw.turboKit = uint16_t(career::PartRow(t, 0x2F, PackCarId("zbc3n"))), bmw.intercooler = uint16_t(career::PartRow(t, 0x10, PackCarId("zbc3n")));
        const auto parts = DynoPartsOf(t, bmw);
        const auto map = dyno::RunningMap(bmw, parts);
        const Built fresh = Build(t, bmw);
        CarConfig worn = bmw;
        wear::Put(worn, {.3, .3, .9, .1});
        const int cap = fresh.power * 8 / 10;
        SetPowerCap(worn, cap);
        Built race = Build(t, worn);
        sim::RaceSim::PitWork work{};
        work.clutch = 0x1000, work.boost = 0x1000;
        for (size_t k = 0; k < work.torque.size(); k++) work.torque[k] = int32_t(4096 / wear::PowerLeft(wear::Of(worn), parts, map, race.body->engineTorqueXs[k] * 60 / 4096.0));
        const auto peak = [](const sim::CarBody& b) {
            int most = 0;
            for (int rpm = 1000; rpm <= b.revLimitRpm; rpm += 50) most = std::max(most, int(int64_t(sim::Interpolate(b.engineTorqueXs, b.engineTorqueYs, b.engineTorqueCount, (rpm << 12) / 60)) * rpm / 28067));
            return most;
        };
        const int before = peak(*race.body);
        sim::RaceSim::Refit(*race.body, race.record, work);
        std::cout << "330Ci turbo " << fresh.power << " PS, cap " << cap << ": worn " << before << ", repaired " << peak(*race.body) << "\n";
        Check(peak(*race.body) <= cap + 1 && peak(*race.body) >= before && peak(*race.body) > cap * 95 / 100, "the repair and the cap");

        // The replay keeps the race's configuration: written, read, built again.
        ReplayFile replay;
        ReplayEntry entry;
        CarConfig raced = bmw;
        SetPowerCap(raced, cap);
        std::memcpy(entry.slot.data() + 8, &raced, sizeof raced);
        CarConfig back;
        std::memcpy(&back, entry.slot.data() + 8, sizeof back);
        const Built live = Build(t, raced), again = Build(t, back);
        Check(std::memcmp(&live.record, &again.record, sizeof live.record) == 0 && again.power <= cap && Build(t, bmw).power == fresh.power, "the replay's car");

        const auto save = [&](const std::vector<uint32_t>& px, const char* name) {
            std::vector<uint8_t> bytes(px.size() * 4);
            std::memcpy(bytes.data(), px.data(), bytes.size());
            WritePngRgba(out + "/" + name, 1280, 720, bytes);
        };
        save(gt2game::DrawPowerCap("BMW 330Ci '00", 412, 295, PowerCapEcu::kOpen), "power-cap.png");
        save(gt2game::DrawPowerCap("BMW 330Ci '00", 412, 295, PowerCapEcu::kStock), "power-cap-stock.png");
        save(gt2game::DrawPowerCap("Volkswagen Golf I GTI '76", 160, 148, PowerCapEcu::kNone), "power-cap-none.png");

        auto garage = std::make_unique<career::GarageBlock>();
        garage->currentCar = 0, garage->count = 1;
        auto& car = career::GarageCarAt(*garage, 0);
        car.carId = PackCarId("zbc3n"), car.powerFlags = 700;
        gt2game::EventsPage page(*garage, [&](uint32_t id) { const auto* info = cars.Find(id); return info ? info->name : std::string("?"); }, [](const std::string&) { return true; }, 0);
        bool asked = false, wrong = false;
        do {
            const bool ok = page.Accept();
            const auto* e = page.Current();
            if (!e) continue;
            const auto check = career::SpecialCheck(*e, cars.Find(car.carId)->name, 700);
            Check(ok == (check == career::SpecialEntry::kOk) && (page.OverLimit() == (check == career::SpecialEntry::kTooStrong ? e->maxPower : 0)), "when CIRCUITS asks");
            asked |= page.OverLimit() > 0, wrong |= check == career::SpecialEntry::kWrongCar;
        } while (page.Move(1));
        Check(asked && wrong, "both refusals");
        std::cout << "power cap checks passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL " << e.what() << "\n";
        return 1;
    }
}

// Cars of the GT4 import among the opponents of the career: fair, allowed by the event, never twice.
#include "game/career/events.h"
#include "game/career/garage.h"
#include "game/career/tuning.h"
#include "gt2formats/car_info.h"
#include "gt2vfs/disc_image.h"
#include "gt2vfs/gtfs.h"
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <stdexcept>
using namespace gt2;
using namespace gt2::career;
namespace {
void Check(bool ok, const std::string& what) { if (!ok) throw std::runtime_error(what); }
struct Figures { double ratio = 0, power = 0; int drive = 0; };
Figures Of(const CareerData& d, CarConfig c) {
    sim::CarParams p{};
    BuildMenuRecord(d.tables, c, p);
    uint8_t f[0x200]{};
    const double power = CarPowerFigures(p, f);
    return {power / p.weightKg, power, p.driveType};
}
} // namespace
int main(int argc, char** argv) try {
    Check(argc > 1, "career_guests_checks <disc folder> [print]");
    DiscImage disc(argv[1]);
    GtfsVolume vol(disc);
    auto d = CareerData::Load(disc, vol);
    d.strict = false;
    const auto guests = GridGuests(d, kLanguageUsa, [&](const std::string& id) { return vol.IsImportedGt4Car(id); });
    std::set<uint32_t> ids;
    for (const auto& g : guests) ids.insert(g.carId);
    std::printf("%zu guests\n", guests.size());
    Check(guests.size() > 100, "the test pack holds the GT4 cars");
    double worst = 0;
    int total = 0, places = 0, withGuests = 0, events = 0;
    for (size_t row = 0; row < d.race.EventCount(); ++row) {
        const auto event = d.race.EventAt(row);
        if (event.CarListIndex() || event.DirtTyresRequired()) { // one make events and rallies keep their cars
            for (const auto& g : guests) Check(!EventTakesGuests(d, event, g), event.name + ": no guests here");
            continue;
        }
        if (!event.OpponentCount()) continue;
        gt2::career::GarageCar player{};
        player.powerFlags = 260, player.modelId = guests[row % guests.size()].carId;
        int invited = 0, slots = 0;
        std::set<uint32_t> seen;
        for (uint32_t seed = 1; seed <= 6; ++seed) {
            uint32_t pick = seed * 977;
            const auto original = PickCareerGrid(d, event, kLanguageUsa, pick, 6, &player);
            for (const bool all : {false, true}) {
                auto grid = original, again = original;
                const int n = InviteGuests(grid, d, event, guests, seed, all, player.modelId);
                Check(InviteGuests(again, d, event, guests, seed, all, player.modelId) == n, "same seed, same grid");
                std::set<uint32_t> used{player.modelId};
                int count = 0;
                for (size_t i = 0; i < grid.size(); ++i) {
                    Check(grid[i].carId == again[i].carId && grid[i].paint == again[i].paint, "same seed, same cars");
                    if (!ids.contains(grid[i].carId) || grid[i].carId == original[i].carId) { Check(grid[i].carId == original[i].carId, "an original opponent stays as it is"); continue; }
                    ++count;
                    Check(i > 0, "slot 0 is the player's");
                    Check(used.insert(grid[i].carId).second, event.name + ": a guest twice");
                    Check(grid[i].config.flags & 0x40, "opponent flag");
                    const auto a = Of(d, original[i].config), b = Of(d, grid[i].config);
                    const double off = std::abs(b.ratio / a.ratio / (event.name.starts_with("GT3") || event.name.starts_with("GT5") ? 1.12 : 1) - 1);
                    worst = std::max(worst, off);
                    Check(off < .04, event.name + " " + UnpackCarId(grid[i].carId) + ": power per weight off by " + std::to_string(off));
                    Check(a.drive == b.drive, event.name + ": drive train");
                    if (event.DriveRestriction()) Check(b.drive == a.drive, event.name + ": drive rule");
                    const auto* info = d.cars.Find(grid[i].carId);
                    Check(info && info->PaintIndex(uint8_t(grid[i].paint)) >= 0, "paint");
                    seen.insert(grid[i].carId);
                }
                Check(count == n, "count");
                if (!all) invited += n, slots += int(grid.size()) - 1;
            }
        }
        ++events, withGuests += invited > 0, total += invited, places += invited ? slots : 0;
        if (argc > 2) {
            std::printf("%-14s %2d%% ", event.name.c_str(), 100 * invited / std::max(1, slots));
            int k = 0;
            for (const uint32_t id : seen) if (k++ < 7) std::printf(" %s;", d.cars.Find(id)->rawName.c_str());
            std::puts("");
        }
    }
    Check(withGuests > 40, "too few events take guests");
    std::printf("%d of %d events take guests, %d%% of their rivals, power per weight within %.1f%%\ncareer guests checks passed\n", withGuests, events, 100 * total / places, worst * 100);
} catch (const std::exception& e) { std::fprintf(stderr, "FAILED: %s\n", e.what()); return 1; }

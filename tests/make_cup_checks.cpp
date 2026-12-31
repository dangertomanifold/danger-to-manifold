// The makes' own cups take the added cars of their family, and nothing else changes: make_cup_checks <disc folder> [print]
#include "game/career/events.h"
#include "game/career/garage.h"
#include "gt2formats/car_info.h"
#include "gt2vfs/disc_image.h"
#include "gt2vfs/gtfs.h"
#include <algorithm>
#include <cstdio>
#include <stdexcept>
using namespace gt2;
using namespace gt2::career;
int main(int argc, char** argv) try {
    const auto check = [](bool ok, const std::string& what) { if (!ok) throw std::runtime_error(what); };
    check(argc > 1, "usage: make_cup_checks <disc folder> [print]");
    DiscImage disc(argv[1]);
    GtfsVolume vol(disc);
    auto d = CareerData::Load(disc, vol);
    d.strict = false;
    const EventMenuData menu = EventMenuData::Load(LoadOverlayImage(disc, 4));
    const EventInfoTable infos = BuildEventInfos(d, menu);
    const auto name = [&](uint32_t id) { const auto* c = d.cars.Find(id); return UnpackCarId(id) + " " + (c ? c->name : "?"); };
    int checked = 0, cups = 0, untouched = 0;
    bool threeSeries = false, golf = false;
    for (size_t i = 0; i < menu.events.size(); i++) {
        const auto event = d.race.EventAt(size_t(d.race.FindEvent(menu.events[i])));
        const auto old = d.race.CarList(event.CarListIndex());
        const EventInfo& info = infos.infos[i];
        const std::vector<uint32_t> now(infos.carListPool.begin() + info.carListStart, infos.carListPool.begin() + info.carListStart + info.carListCount);
        check(std::ranges::all_of(old, [&](uint32_t id) { 
            const uint32_t next = StandInFor(id, StandIn::kRival);
            if (std::ranges::find(now, id) != now.end() || std::ranges::find(now, next) != now.end()) return true;
            const auto from = FindCatalogueRow(d.tables, id), to = FindCatalogueRow(d.tables, next); // another make's car does not enter a cup of one make
            return from && to && CarCatalogueAt(d.tables, *from).maker != CarCatalogueAt(d.tables, *to).maker;
        }), menu.events[i] + ": the cars of the disc stay, or the ones in their place");
        check(std::ranges::none_of(now, [&](uint32_t id) { return WithdrawnCar(id) && StandInFor(id, StandIn::kRival) != id && d.cars.FindBase(StandInFor(id, StandIn::kRival)); }), menu.events[i] + ": no withdrawn car");
        if (old.empty()) { check(now.empty(), menu.events[i] + ": an open race stays open"); continue; }
        (now.size() > old.size() ? cups : untouched)++;
        const auto has = [&](const char* id) { return std::find(now.begin(), now.end(), PackCarId(id)) != now.end(); };
        if (has("zbc3n")) {
            threeSeries = true;
            for (const char* id : {"zbc3r", "zbe8n", "zbt6n", "zbddn"}) check(has(id), std::string(id) + " is a 3 Series");
            for (const char* id : {"zbh5n", "zbn3n", "zbq7n", "zvg1n"}) check(!has(id), std::string(id) + " is no 3 Series");
        }
        if (has("zvg1n")) golf = true, check(has("zvgsn") && !has("zvl7n"), "Golfs only");
        const auto cup = [&](const char* event, const char* car) { if (menu.events[i] == event) checked++, check(has(car) || !d.cars.Find(PackCarId(car)), std::string(event) + " takes " + name(PackCarId(car))); };
        cup("HRN0001", "z0204"), cup("NGN0001", "z0716"), cup("NGR0001", "z0773"), cup("TLN0001", "z0436"), cup("XCN0001", "z0779"), cup("SIN0001", "zsu1n"), cup("HCN0001", "zhc3n"), cup("FPN0001", "zpa6n"), cup("IAN0001", "zia4n");
        if (argc > 2) {
            std::printf("%s limit %d, %zu + %zu\n   ", menu.events[i].c_str(), info.powerLimit, old.size(), now.size() - old.size());
            for (size_t k = 0; k < now.size(); k++) std::printf("%s%s", k == old.size() ? "\n  + " : "; ", name(now[k]).c_str());
            std::printf("\n");
        }
    }
    std::printf("make cups: %d with added cars, %d lists as on the disc\n", cups, untouched);
    if (!d.cars.Find(PackCarId("zbc3n"))) return std::puts("no added cars in this game: their cups were not looked at"), 0;
    check(checked == 9, "every cup looked at was there");
    check(threeSeries && golf, "the 3 Series Cup and the Golf Cup take our cars");
    return 0;
} catch (const std::exception& e) {
    std::fprintf(stderr, "make cup checks: %s\n", e.what());
    return 1;
}

// Backyard Mods (gt2formats/backyard_mods.h) on every car of the catalogue: gt2backyardchecks <assets> [folder for pictures]
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>

#include "backyard_page.h"
#include "game/audio/turbo_sounds.h"
#include "game/career/garage.h"
#include "gt2export/png_writer.h"
#include "game/career/tuning.h"
#include "game/sim/car_setup.h"
#include "game/career/car_history.h"
#include "gt2formats/backyard_events.h"
#include "gt2formats/backyard_mods.h"
#include "gt2formats/car_info.h"
#include "gt2formats/car_prices.h"
#include "gt2formats/car_wear.h"
#include "gt2formats/dyno_tune.h"
#include "gt2formats/fuel_parts.h"
#include "gt2formats/gtmode_tables.h"

using namespace gt2;
using namespace gt2::backyard;
static int failures = 0;
static void Check(bool ok, const std::string& what) { if (!ok && ++failures < 40) std::printf("FAILED: %s\n", what.c_str()); }
static int Power(const CarParamTables& t, CarConfig c, int* nm = nullptr, sim::CarParams* out = nullptr) {
    sim::CarParams r{};
    career::BuildMenuRecord(t, c, r);
    if (out) *out = r;
    uint8_t f[0x200]{};
    career::CarPowerFigures(r, f);
    if (nm) *nm = int((f[4] | f[5] << 8) * .980665 + .5);
    return f[0] | f[1] << 8;
}

static std::vector<uint8_t> EmptyRaces() { // a GTDT file with one empty table of each kind
    const uint8_t sizes[6] = {0, 0, 0, 2, 2, 2};
    std::vector<uint8_t> file(8 + 6 * 8, 0);
    std::memcpy(file.data(), "GTDT", 4);
    file[6] = 6;
    for (size_t i = 0; i < 6; i++) file[8 + i * 8] = uint8_t(file.size()), file[12 + i * 8] = sizes[i], file.resize(file.size() + sizes[i], 0);
    return file;
}
int main(int argc, char** argv) {
    if (argc < 2) return 2;
    std::ifstream f(std::string(argv[1]) + "/carparam/usa_gtmode_data.dat.gz", std::ios::binary);
    const CarParamTables t(std::vector<uint8_t>{std::istreambuf_iterator<char>(f), {}});
    const char* names[kMods] = {"resistor", "fuel screw", "timing", "tee", "boost screw", "lid", "airbox", "silencer", "springs", "interior", "map", "drilled", "egr", "cat", "weld", "fan switch", "bricks", "cherry bomb", "cone", "tuning box", "fake valve", "magnets", "sticker", "nitro", "fan", "covers"};
    int beaters = 0, sold[kMods]{};
    for (uint32_t i = 0; i < CarCatalogueCount(t); i++) {
        const auto row = CarCatalogueAt(t, i);
        const uint32_t id = row.spec.carId;
        const auto stock = CatalogueCarConfig(t, id);
        const std::string who = UnpackCarId(id) + " ";
        if (!stock) continue;
        Check(!Fitted(t, *stock) && MakerOf(*stock) == stock->byte79, who + "comes with mods");
        if (dyno::Diesel(id) && argc > 2) std::printf("diesel %s beater %d, used $%d, year %d\n", who.c_str(), Beater(t, id), prices::Used(id, int(row.price)), row.year);
        if (!Beater(t, id)) continue;
        beaters++;
        CarConfig base = *stock;
        base.pad82 = dyno::kNoMap; // of the garage
        sim::CarParams was;
        int nm = 0;
        const int ps = Power(t, base, &nm, &was);
        const uint32_t can = Sold(t, base);
        const auto parts = DynoPartsOf(t, base);
        const auto map = dyno::RunningMap(base, parts);
        const auto show = argc > 2 && std::string(argv[2]).find(UnpackCarId(id)) != std::string::npos;
        const auto afr = dyno::Read(parts, map, parts.ZoneRpm(3), dyno::RaceHeat(map));
        const auto wearOf = [&](const CarConfig& c) { const auto p = DynoPartsOf(t, c); const auto m = dyno::RunningMap(c, p); return wear::After({}, p, &m, {100, nm * 1.0}); };
        const auto plain = wearOf(base);
        if (show) std::printf("%s %d PS %d Nm, AFR %.1f, %.0f C, knock %.1f, 100 km: engine %.1f%% turbo %.1f%%\n", who.c_str(), ps, nm, afr.afr, afr.exhaustTemp, afr.knock, plain.engine * 100, plain.turbo * 100);
        for (int m = 0; m < kMods; m++) {
            if (!(can & Bit(m))) continue;
            sold[m]++;
            if (m >= kMagnets) continue;
            CarConfig c = base;
            Fit(t, c, m, true);
            Check(Fitted(t, c) == Bit(m), who + names[m] + ": other marks come with it");
            const auto p = DynoPartsOf(t, c);
            Check(p.backyard == Bit(m), who + names[m] + " does not work");
            Check(p.Key() == parts.Key() && MakerOf(c) == stock->byte79, who + names[m] + " changes the car's parts");
            sim::CarParams now;
            int nm2 = 0;
            const int ps2 = Power(t, c, &nm2, &now);
            const auto r = dyno::Read(p, dyno::RunningMap(c, p), p.ZoneRpm(3), dyno::RaceHeat(map));
            const auto worn = wearOf(c);
            if (show) std::printf("  %-11s %d PS %d Nm, AFR %.1f, %.0f C, knock %.1f, luck %d, engine %.1f%% turbo %.1f%%\n", names[m], ps2, nm2, r.afr, r.exhaustTemp, r.knock, p.luck, worn.engine * 100, worn.turbo * 100);
            if (m == kInterior) Check(now.weightKg == was.weightKg - kSeatsKg, who + "weighs the same");
            if (m == kSprings) Check(now.rideHeightMm[0] < was.rideHeightMm[0] && now.tyreGripPercent[0] < (was.tyreGripPercent[0] ? was.tyreGripPercent[0] : 100), who + "stands as high");
            if (m == kSilencer) Check((ExhaustSound(c) & 3) == 3 && (ExhaustSound(*stock) & 4) == (ExhaustSound(c) & 4), who + "sounds the same");
            if (m == kResistor || m == kBox || m == kFuelScrew || m == kTee || m == kBoostScrew) Check(ps2 >= ps && nm2 > nm && ps2 < ps * 1.2 + 3 && worn.engine > plain.engine, who + names[m] + " " + std::to_string(ps) + " > " + std::to_string(ps2));
            if (m == kBox) Check(!(can & (Bit(kResistor) | Bit(kFuelScrew))) && worn.injectors > plain.injectors * 2.5, who + "tuning box");
            if (m == kEgr) Check(nm2 >= nm && wear::FaultsOf({}, p).size() == size_t(p.luck != kGood), who + "EGR " + std::to_string(nm) + " > " + std::to_string(nm2));
            if (m == kCat) Check(ps2 >= ps && ExhaustSound(c) & 3, who + "cat");
            if (m == kWeld) Check(now.diffTypeCode[1] == 1, who + "is not welded");
            if (m == kSwitch) Check(ps2 <= ps && worn.engine < plain.engine, who + "fan");
            if (m == kBricks) Check(now.weightKg == was.weightKg + kBricksKg && now.frontWeightPercent < was.frontWeightPercent, who + "bricks");
            if (m == kDrilled) Check(now.brakeFront >= was.brakeFront && now.brakeRear >= was.brakeRear && (now.brakeFront > was.brakeFront || was.brakeFront < 13), who + "brakes");
            if (m == kCherry) Check((ExhaustSound(c) & 3) == 3 && ps2 >= ps && ps2 <= ps + 3 + ps / 100, who + "cherry bomb");
            if (m == kCone) Check(ps2 <= ps && nm2 < nm, who + "cone");
            if (m == kFake) {
                const auto fit = audio::TurboFitOf(p, dyno::RunningMap(c, p));
                Check(fit.fake && fit.sound < 0 && ps2 == ps && nm2 == nm && !audio::TurboFitOf(parts, map).fake, who + "speaker");
                if (const int kit = career::PartRow(t, 0x2E, id); kit >= 0) { CarConfig real = c; real.turboKit = uint16_t(kit); Check(!audio::TurboFitOf(DynoPartsOf(t, real), map).fake, who + "speaker beside a turbo"); }
            }
            // The way through the sheet of the Tuning Shop, as every other part goes.
            auto car = std::make_unique<career::GarageCar>();
            car->carId = car->modelId = id, car->config = c;
            auto sheet = std::make_unique<career::TuneSheet>();
            std::vector<uint8_t> scratch(0x400, 0);
            career::LoadCarSheet(*sheet, *car, t);
            career::StoreCarSheet(*car, *sheet, t, career::BuildScratch{scratch.data()});
            Check(Fitted(t, car->config) == Bit(m), who + names[m] + " is lost on the sheet");
            Fit(t, c, m, false);
            sim::CarParams back;
            Power(t, c, nullptr, &back);
            Check(!Fitted(t, c) && !std::memcmp(&back, &was, sizeof was), who + names[m] + " does not come off");
            CarConfig rival = base;
            rival.flags |= 1;
            Fit(t, rival, m, true);
            Check(!Fitted(t, rival), who + "a rival has it");
            if (const int ecu = career::PartRow(t, 6, id); ecu >= 0 && (m == kResistor || m == kTee || m == kBoostScrew || m == kMap)) {
                Fit(t, c, m, true), c.computer = uint16_t(ecu);
                Check(!DynoPartsOf(t, c).backyard, who + names[m] + " fools an open ECU");
            }
        }
    }
    std::printf("%d beaters;", beaters);
    for (int m = 0; m < kMods; m++) std::printf(" %s %d%s", names[m], sold[m], m + 1 < kMods ? "," : "\n");
    for (const char* id : {"zaa9n", "zse1n", "zvgsn", "zvl7n"}) Check(Beater(t, PackCarId(id)) && Sold(t, *CatalogueCarConfig(t, PackCarId(id))) & Bit(kResistor), std::string(id) + " gets no resistor");
    int cracked = 0;
    for (uint32_t i = 0; i < 1000; i++) cracked += DiscsCrack(20, i * 40503u);
    std::printf("drilled discs: %d of 1000 crack in a race of 20 km\n", cracked);
    Check(cracked > 150 && cracked < 300 && !DiscsCrack(0, 7), "drilled discs");
    for (int m = 0; m < kMods; m++) Check(sold[m] > 0, std::string(names[m]) + " fits nothing");
    // The page: everything on, everything off, and a car that is too good.
    std::ifstream f2(std::string(argv[1]) + "/carparam/usa_gtmode_data.dat.gz", std::ios::binary);
    const career::CareerData data{CarParamTables(std::vector<uint8_t>{std::istreambuf_iterator<char>(f2), {}}), CarInfoDirectory({'C', 'A', 'R', 0, 0, 0, 0, 0}), GtModeRaceData(EmptyRaces()), {}, {}, {}, false};
    for (const char* id : {"zaa9n", "zpd3n", "n230n", "zhc3n", "zbcdn"}) {
        auto save = std::make_unique<career::CareerState>(career::NewCareer({}));
        auto& g = save->garage;
        g.money = 1000;
        std::vector<uint8_t> scratch(0x400);
        const std::array<uint8_t, 7> none{};
        const uint32_t car = PackCarId(id);
        if (!career::AppendGarageCar(g, car, 0, *CatalogueCarConfig(t, car), 0, false, false, none.data(), t, career::BuildScratch{scratch.data()})) { Check(false, std::string("no ") + id); continue; }
        const auto shot = [&](const gt2game::BackyardPage& page, const std::string& name) {
            const auto px = page.Draw();
            Check(px.size() == 1280 * 720, name + " picture");
            if (argc > 3) WritePngRgba(std::string(argv[3]) + "/" + id + name + ".png", 1280, 720, std::span(reinterpret_cast<const uint8_t*>(px.data()), px.size() * 4));
        };
        gt2game::BackyardPage page(g, 0, data, id);
        Check(page.Welcome() == Beater(t, car), std::string(id) + " welcome");
        shot(page, "");
        if (!page.Welcome()) continue;
        { // the MOT tester talks after some of the fittings, never when a mod comes off, and changes nothing
            const auto was = career::GarageCarAt(g, 0);
            int said = 0;
            for (int i = 0; i < 60; i++) {
                Check(page.Accept(), "fitting: " + page.Message()), said += !page.Mot().empty();
                if (said == 1 && !page.Mot().empty()) shot(page, "-mot");
                Check(page.Accept() && page.Mot().empty(), "he talks when it comes off");
                g.money = 1000;
            }
            Check(said > 15 && said < 55, "the tester said " + std::to_string(said) + " of 60");
            Check(!std::memcmp(&was, &career::GarageCarAt(g, 0), sizeof was), "the car is not as it was");
        }
        const uint8_t parts0 = career::GarageCarAt(g, 0).partsOwned[6];
        const auto config0 = career::GarageCarAt(g, 0).config;
        for (size_t i = 0; i < page.Items().size(); i++) Check(page.Accept(), std::string(id) + " refuses " + gt2game::BackyardPage::Name(page.Items()[i].mod)), page.Move(1);
        for (const auto& it : page.Items()) Check(it.on || RivalOf(it.mod) > it.mod, std::string(id) + " lost " + gt2game::BackyardPage::Name(it.mod));
        shot(page, "-on");
        page.Move(-3), shot(page, "-on2");
        while (page.Move(-1)) {}
        for (size_t i = 0; i < page.Items().size(); i++) { if (page.Items()[i].on) page.Accept(); page.Move(1); }
        Check(career::GarageCarAt(g, 0).partsOwned[6] == parts0, std::string(id) + " keeps a placebo");
        (void)config0;
        Check(!Fitted(t, career::GarageCarAt(g, 0).config), std::string(id) + " keeps a mod");
        shot(page, "-off");
    }
    { // The random events: the odds, never the same twice in a row, the dice fall once, and everything can be put right.
        namespace history = career::history;
        const auto plain = [&](const words::Say& say) {
            for (const char* l : say.lines) {
                if (!l) continue;
                Check(std::string(l).size() <= 150, std::string("too long: ") + l);
                for (const char ch : std::string(l)) Check(ch >= 32 && ch < 127, std::string("a letter the font may not have: ") + l);
            }
        };
        plain(kPutRightWords);
        for (const auto& e : kEvents) { plain(e.text), Check(words::Count(e.text) >= 3, e.title); for (const auto& c : e.choices) plain(c.good), plain(c.bad); }
        int hits[kEventLevels]{}, n = 0, bad[2]{}, kinds[kTroubles]{};
        for (uint32_t day = 0; day < 400; day++)
            for (int m = 0; m < kEventMods; m++, n++) {
                const uint32_t id = PackCarId("zaa9n");
                for (int level = 0; level < kEventLevels; level++) hits[level] += EventFor(id, m, day, level, -1) >= 0;
                for (int last = 0; last < kEventCount; last++) Check(EventFor(id, m, day, kEventsChaos, last) != last, "the same event twice");
                bad[0] += TroubleOf(kEvents[0].choices[0], m, id, day) != kFine;
                const auto t2 = TroubleOf(kEvents[1].choices[1], m, id, day);
                bad[1] += t2 != kFine, kinds[t2]++;
            }
        std::printf("events: normal %.1f%%, chaos %.1f%%, backwards %.1f%%, bolts %.1f%% (%d rattle, %d brakes)\n", 100. * hits[1] / n, 100. * hits[2] / n, 100. * bad[0] / n, 100. * bad[1] / n, kinds[kRattle], kinds[kBadBrakes]);
        Check(!hits[0] && std::abs(100. * hits[1] / n - 20) < 2 && std::abs(100. * hits[2] / n - 50) < 2 && std::abs(100. * bad[0] / n - 30) < 2 && std::abs(100. * bad[1] / n - 40) < 2 && kinds[kRattle] > n / 10 && kinds[kBadBrakes] > n / 10, "the odds");

        const std::string file = std::string(argc > 3 ? argv[3] : "/tmp") + "/events-history.txt";
        std::remove(file.c_str()), history::SetStore(file);
        auto save = std::make_unique<career::CareerState>(career::NewCareer({}));
        auto& g = save->garage;
        std::vector<uint8_t> scratch(0x400);
        const std::array<uint8_t, 7> none{};
        const uint32_t id = PackCarId("zaa9n");
        career::AppendGarageCar(g, id, 0, *CatalogueCarConfig(t, id), 0, false, false, none.data(), t, career::BuildScratch{scratch.data()});
        auto& car = career::GarageCarAt(g, 0);
        history::KeepChassis(car, {}, 0), history::Add(car, {}); // it has its number
        const auto shot = [&](const gt2game::BackyardPage& page, const char* name) {
            const auto px = page.Draw();
            if (argc > 3) WritePngRgba(std::string(argv[3]) + "/" + name + ".png", 1280, 720, std::span(reinterpret_cast<const uint8_t*>(px.data()), px.size() * 4));
        };
        const auto on = [](const gt2game::BackyardPage& page) { return page.Items()[size_t(page.Selected())].on; };
        std::string lastTitle;
        int seen[5]{}, shots = 0; // beer good, beer backwards, by himself, taken apart, driven
        for (uint32_t day = 1; day < 260; day++) {
            const int choice = int(day / 2 % 3 != 0); // mostly the second
            const auto before = std::make_unique<career::CareerState>(*save);
            g.money = before->garage.money = 1000;
            gt2game::BackyardPage page(g, 0, data, "Audi S4", day, kEventsChaos);
            for (uint32_t k = 0; k < day * 5 % page.Items().size(); k++) page.Move(1);
            const int item = page.Selected(), mod = std::min(page.Items()[size_t(item)].mod, int(kMods)), price = gt2game::BackyardPage::Price(page.Items()[size_t(item)].mod);
            if (on(page) || !page.Items()[size_t(item)].works || mod == kMods) continue;
            page.Accept();
            if (!page.Asking()) { Check(on(page), "not fitted"); page.Accept(), Check(!on(page), "still on"); continue; }
            const std::string title = page.Asked().title;
            const bool beer = title == "HOLD MY BEER";
            Check(title != lastTitle, "twice in a row: " + title), lastTitle = title;
            Check(on(page) != beer && !page.Move(1) && page.Asked().count == 2, title + " window");
            if (shots < 2 && beer == !(shots & 1)) shot(page, beer ? "event-beer" : "event-bolts"), shots++;
            const bool second = beer ? choice && day % 5 == 0 : choice;
            if (second) page.Turn(1);
            Check(page.Accept() && on(page), title + " choice");
            const int paid = 1000 - g.money, want = beer ? second ? price : (price + 1) / 2 : price + (second ? 0 : 15);
            Check(paid == want, title + " costs " + std::to_string(paid) + ", not " + std::to_string(want));
            const auto loose = history::LooseNow(t, car);
            Check(history::HadEvent(car, mod, day) && history::LastEvent() == (beer ? 0 : 1) && loose.size() <= 1, title + " is not written");
            if (beer) seen[second ? 2 : loose.empty() ? 0 : 1]++; else seen[second ? 4 : 3]++;
            Check(loose.empty() || (beer && !second && loose[0].known && loose[0].trouble == kBackwards[mod]) || (!beer && second && !loose[0].known), title + " trouble");
            Check(!page.Asking() == (beer && second), title + " result");
            if (beer && !loose.empty() && seen[1] == 1) shot(page, "event-backwards");
            if (beer && loose.empty() && !second && seen[0] == 1) shot(page, "event-good");
            if (!beer && second && seen[4] == 1) shot(page, "event-drive");
            if (!loose.empty() && day % 2) { // the save from before is loaded: nothing is thrown again
                std::memcpy(&car, &career::GarageCarAt(before->garage, 0), sizeof car);
                gt2game::BackyardPage again(g, 0, data, "Audi S4", day, kEventsChaos);
                again.Move(item), again.Accept();
                Check(!again.Asking() && on(again) && history::LooseNow(t, car) == loose, title + ": the dice fell twice");
            }
            history::SetStore(file); // the game starts again
            Check(history::LooseNow(t, car) == loose, title + " is forgotten");
            if (!loose.empty()) {
                auto known = loose;
                known[0].known = true, history::KeepLoose(car, known, day); // after the race
                gt2game::BackyardPage home(g, 0, data, "Audi S4", day, kEventsChaos);
                home.Move(item), g.money = 14;
                if (beer && seen[1] == 1) shot(home, "event-row");
                Check(home.Items()[size_t(item)].trouble == loose[0].trouble && !home.Accept() && home.Asking(), "no repair offered");
                if (beer && seen[1] == 1) shot(home, "event-repair");
                Check(!home.Accept() && home.Refused() && home.Asking(), "repaired on credit"), g.money = 100;
                if (day % 4 < 2) Check(home.Accept() && g.money == 85 && on(home) && history::LooseNow(t, car).empty(), "not put right");
                else home.Turn(1), Check(home.Accept() && g.money == 100 && !on(home) && history::LooseNow(t, car).empty(), "does not come off");
            }
            std::memcpy(&car, &career::GarageCarAt(before->garage, 0), sizeof car); // the next day without it
            history::KeepLoose(car, {}, day);
        }
        std::printf("beer %d good, %d backwards, %d himself; bolts %d taken apart, %d driven\n", seen[0], seen[1], seen[2], seen[3], seen[4]);
        for (const int s : seen) Check(s > 0, "an ending nobody saw");
        Check(history::Of(car).size() == 1, "the events show in the history of the car");
        OddFit odd;
        for (int m = 0; m < kEventMods; m++) AddTrouble(odd, kBackwards[m]);
        Check(odd.power == 10 && odd.brakes == 35, "a car full of mistakes");
        history::SetStore("");
    }
    // The real thing: a turbo without an ECU. The spring holds the boost until a controller is on the car.
    for (const char* id : {"z0173", "z0960", "z0652", "z0394", "zpd3n"}) {
        const uint32_t car = PackCarId(id);
        CarConfig c = *CatalogueCarConfig(t, car);
        const auto spring = DynoPartsOf(t, c);
        FitScrew(c, true);
        const auto screw = DynoPartsOf(t, c);
        Check(spring.springOnly && !screw.springOnly && screw.boostCap10 == spring.boostCap10 + 3, std::string(id) + " controller");
        Check(!(Sold(t, c) & Bit(kBoostScrew)) && !(Fitted(t, c) & Bit(kBoostScrew)), std::string(id) + " has the backyard one too");
        const auto a = dyno::BaseMap(spring, 5), b = dyno::BaseMap(screw, 5);
        const auto best = dyno::BestMap(spring, 5), safe = dyno::SafeMap(spring, 5, 0);
        Check(a.boost10 == b.boost10 && best.boost10 == a.boost10 && safe.boost10 == a.boost10, std::string(id) + ": somebody moved the spring");
        double most[2]{}, base[2]{};
        for (int z = 1; z < dyno::kZones; z++)
            for (int k : {0, 1}) {
                const auto& p = k ? screw : spring;
                most[k] = std::max(most[k], dyno::Read(p, dyno::BestCleanMap(p, 5), p.ZoneRpm(z), 1).multiplier), base[k] = std::max(base[k], dyno::Read(p, dyno::BaseMap(p, 5), p.ZoneRpm(z), 1).multiplier);
            }
        Check(std::abs(base[0] - base[1]) < .02 && most[1] >= most[0], std::string(id) + " gains nothing");
        std::printf("%s spring %.1f bar, limit with the controller %.1f; best %.3f > %.3f\n", id, a.boost10[3] / 10., screw.boostCap10 / 10., most[0], most[1]);
    }
    Check(!DynoPartsOf(t, *CatalogueCarConfig(t, PackCarId("zaa9n"))).springOnly && !DynoPartsOf(t, *CatalogueCarConfig(t, PackCarId("n230n"))).springOnly, "an ECU holds its own boost");
    std::printf(failures ? "%d failures\n" : "backyard: all good\n", failures);
    return failures != 0;
}

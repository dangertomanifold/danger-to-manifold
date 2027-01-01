// The Workshop and the faults (gt2formats/car_wear.h): gt2workshopchecks <assets> [folder for pictures]
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <string>

#include "game/career/adverts.h"
#include "game/career/car_history.h"
#include "game/career/garage.h"
#include "game/career/tuning.h"
#include "game/sim/car_setup.h"
#include "gt2export/png_writer.h"
#include "gt2formats/garage_words.h"
#include "page_canvas.h"
#include "gt2formats/car_info.h"
#include "gt2formats/car_params.h"
#include "game/sim/car_body.h"
#include "gt2formats/car_wear.h"
#include "gt2formats/dyno_tune.h"
#include "gt2formats/fuel_parts.h"
#include "gt2formats/gtmode_tables.h"
#include "gt2formats/pit_work.h"
#include "gt2formats/race_faults.h"
#include "race_notes.h"
#include "workshop_page.h"
using namespace gt2;
using namespace gt2::career;
static int failures = 0;
static void Check(bool ok, const std::string& what) { if (!ok && ++failures < 40) std::printf("FAILED: %s\n", what.c_str()); }
static int Power(const CarParamTables& t, CarConfig c, sim::CarParams* out = nullptr) {
    sim::CarParams r{};
    BuildMenuRecord(t, c, r);
    if (out) *out = r;
    uint8_t f[0x200]{};
    CarPowerFigures(r, f);
    return f[0] | f[1] << 8;
}
static CarConfig With(CarConfig c, const wear::Wear& w) { return wear::Put(c, w), c; }

// Every line of garage_words.h fits its place on the page, and no list gives a line twice in a row.
static void CheckWords() {
    using namespace gt2::words;
    const auto rows = [](std::string_view s, int width) {
        const auto& f = gt2game::page::font::kSmall;
        int n = 0;
        for (; !s.empty(); n++) {
            size_t end = s.size();
            while (end != std::string_view::npos && end > 0 && gt2game::page::Canvas::Width(f, s.substr(0, end)) > width) end = s.rfind(' ', end - 1);
            if (end == std::string_view::npos || end == 0) return 99;
            s.remove_prefix(std::min(s.size(), end + 1));
        }
        return n;
    };
    int lines = 0;
    const auto list = [&](const Say& say, int width, int most, int least) {
        const int n = Count(say);
        Check(n >= least, std::string("a short list: ") + (n ? say.lines[0] : "empty"));
        lines += n;
        for (int i = 0; i < n; i++) {
            const std::string line = std::string("\"") + say.lines[i] + "\"";
            Check(rows(line, width) <= most, "too long: " + line);
            for (const char ch : line) Check(ch >= 32 && ch < 127, "a letter the font may not have: " + line);
        }
        std::string last;
        for (unsigned i = 0; i < 40 && n > 1; i++) { const std::string now = Pick(say, i * i); Check(now != last, "twice in a row: " + now); last = now; }
    };
    for (const Say& s : kMot) list(s, 512, 2, 4);
    for (const JobWords& j : kWorkshop) Check(rows(j.text, 376) <= 5, std::string("too long: ") + j.text), list(j.fine, 376, 5, 3), list(j.worn, 376, 5, 3), list(j.done, 376, 5, 3);
    for (const Say& s : kTunerMod) list(s, 486, 4, 3);
    for (const Say& s : kTunerRefuses) list(s, 486, 3, 3);
    for (const Say& s : kTunerCar) list(s, 486, 4, 3);
    for (const Say* s : {&kTunerGood, &kTunerBest, &kTunerBeaten, &kTunerBroke, &kTunerAmends}) list(*s, 486, 4, 3);
    list(kWorkshopUsed, 376, 5, 3);
    for (const char* s : kWorkshopBroke.lines) if (s) Check(gt2game::page::Canvas::Width(gt2game::page::font::kSmall, s) < 740, std::string("too long: ") + s);
    std::printf("garage words: %d lines\n", lines + Count(kWorkshopBroke));
}

int main(int argc, char** argv) {
    CheckWords();
    if (argc < 2) return 2;
    const auto read = [&](const char* name) { std::ifstream f(std::string(argv[1]) + "/carparam/" + name, std::ios::binary); return std::vector<uint8_t>{std::istreambuf_iterator<char>(f), {}}; };
    const CarParamTables t(read("usa_gtmode_data.dat.gz"));
    int cars = 0, limps = 0;
    for (uint32_t i = 0; i < CarCatalogueCount(t); i++) {
        const uint32_t id = CarCatalogueAt(t, i).spec.carId;
        const auto stock = CatalogueCarConfig(t, id);
        const std::string who = UnpackCarId(id) + ": ";
        if (!stock) continue;
        Check(stock->steering == 0, who + "comes with faults");
        CarConfig base = *stock;
        base.pad82 = dyno::kNoMap; // of the garage
        sim::CarParams was, now;
        const int ps = Power(t, base, &was);
        if (!ps) continue; // no engine in the tables
        cars++;
        const auto parts = DynoPartsOf(t, base);
        wear::Wear dead, dirty, worn;
        dead.coils = parts.diesel ? 0 : 1, dirty.injectors = 1, worn.engine = .8;
        const int misfiring = Power(t, With(base, dead), &now), old = was.revLimitRpm100;
        Check(parts.diesel ? misfiring == ps : misfiring < ps * .9 && misfiring > ps * .05, who + "a dead coil " + std::to_string(ps) + " > " + std::to_string(misfiring));
        const bool limp = wear::LimpMode(dead, parts);
        limps += limp, Check(limp == (!parts.diesel && !parts.carburettor && !parts.pump), who + "limp mode");
        if (old) Check(limp ? now.revLimitRpm100 == old && now.reserved1B2[1] == sim::kLimpMark && (now.reserved1B2[0] < old * .8 || old <= 43) && now.reserved1B2[0] >= std::min(parts.diesel ? 25 : 35, old) : now.reserved1B2[1] == 0, who + "revs " + std::to_string(old) + " > " + std::to_string(now.reserved1B2[0]));
        Check(Power(t, With(base, dirty)) < ps * .85, who + "dead injectors cost nothing");
        Check(wear::Lamp({}, parts, 1) == 0 && wear::Lamp(worn, parts, wear::EnginePower(worn)) == 2 && wear::Lamp(dirty, parts, .7) == 1, who + "lamp");
        if (!parts.diesel) Check(wear::Lamp(dead, parts, .4) == 1 || !limp, who + "limp lamp");
        // The way through the sheet of the shops.
        auto car = std::make_unique<gt2::career::GarageCar>();
        car->carId = car->modelId = id, car->config = With(base, {.2, .3, .4, .1, 1, .6});
        const uint16_t word = car->config.steering;
        auto sheet = std::make_unique<TuneSheet>();
        std::vector<uint8_t> scratch(0x400, 0);
        LoadCarSheet(*sheet, *car, t);
        StoreCarSheet(*car, *sheet, t, BuildScratch{scratch.data()});
        Check(word && car->config.steering == word && SheetRowsConfig(*sheet, sheet->stage[kTuneTyresFront], sheet->stage[kTuneTyresRear]).steering == word, who + "faults are lost on the sheet");
        for (int kind = wear::kService; kind < wear::kService + wear::kRepairs; kind++)
            for (const double used : {.3, .6, .84}) {
                const wear::Wear w{used, used, used, used, used, used};
                const int mended = wear::RebuildPrice(kind, 30000, parts, w), fresh = wear::NewPrice(kind, 30000, parts);
                Check(fresh > 0 && mended < fresh, who + "a rebuild costs as much as a new part, kind " + std::to_string(kind));
            }
    }
    Check(cars > 1000 && limps > 500, "cars");

    dyno::Parts plain;
    plain.computer = true, plain.clutchNm = 390;
    const auto map = dyno::FactoryMap(plain);
    int races = 0, burnt = 0;
    double dirt = 0;
    int lived = 0;
    for (uint32_t seed = 1; seed <= 200; seed++) { // how long coils live, in races of 10 km
        wear::Wear w;
        int n = 0;
        for (; n < 1000 && w.coils < 1; n++) {
            const auto next = wear::Settled(w, wear::After(w, plain, &map, {10, 200}), plain, 10, seed * 7919 + uint32_t(n));
            Check(next.coils >= w.coils && next.injectors >= w.injectors && next.coils * 15 - std::floor(next.coils * 15 + 1e-6) < 1e-6, "steps");
            w = next, w.oil = 0;
            if (n == 49) dirt += w.injectors, lived++;
        }
        races += n, burnt += w.coils >= 1;
    }
    std::printf("coils last %d races of 10 km, injectors %.0f%% after 50\n", races / 200, 100 * dirt / lived);
    Check(burnt == 200 && races / 200 > 50 && races / 200 < 160 && dirt / lived > .15 && dirt / lived < .25, "life of the coils");

    { // a coil on the road, in races of 20 km
        dyno::Parts carb = plain, diesel = plain;
        carb.computer = false, carb.carburettor = true, diesel.diesel = true;
        struct Tally { int bursts = 0, codes = 0, deaths = 0, cuts = 0; };
        const auto drive = [&](const dyno::Parts& parts, double worn, bool scan) {
            Tally t;
            for (uint32_t seed = 1; seed <= 200; seed++) {
                wear::RoadTrouble a({.coils = worn}, parts, seed), b({.coils = worn}, parts, seed);
                for (int step = 0; step < 15000; step++) {
                    const bool was = a.Dead(), limp = a.Limp();
                    const auto now = a.Step(step * 20 / 15000., step % 9 < 7), same = b.Step(step * 20 / 15000., step % 9 < 7);
                    Check(now.cut == same.cut && now.changed == same.changed && now.began == same.began, "the same seed, the same race");
                    Check(now.changed == (was != a.Dead() || limp != a.Limp()), "every change is told");
                    Check(!now.cut || (!a.Dead() && !a.Limp()), "a misfire of a dead coil");
                    t.bursts += now.began, t.cuts += now.cut, t.codes += now.changed && a.Limp(), t.deaths += now.changed && a.Dead() && !was;
                    if (scan && a.Limp() && step % 300 == 0) a.Clear(), b.Clear();
                }
            }
            std::printf("coil %.0f%%%s: %.1f misfires, %.2f codes, %.2f deaths a race\n", worn * 100, parts.carburettor ? " carburettor" : "", t.bursts / 200., t.codes / 200., t.deaths / 200.);
            return t;
        };
        const auto fresh = drive(plain, .4, true), half = drive(plain, .6, true), old = drive(plain, .93, true), jets = drive(carb, .93, true), glow = drive(diesel, .93, true);
        Check(!fresh.bursts && !fresh.codes && !fresh.deaths && !glow.bursts && !glow.codes && !glow.deaths, "a good coil or a diesel misfires");
        Check(half.bursts > 200 && old.bursts > half.bursts * 1.5 && old.codes > half.codes * 2 && old.deaths > half.deaths && half.deaths > 0 && old.deaths < 100, "it gets worse and worse");
        Check(jets.bursts > 200 && !jets.codes && jets.deaths > 0, "a carburettor has no limp mode");
        wear::RoadTrouble dead({.coils = .8}, plain, 3, 0);
        Check(dead.Step(0, true).changed && dead.Dead() && dead.Limp() && dead.On({.coils = .8}).coils == 1, "dead at once");
        for (int n = 0; n < 50; n++) {
            Check(dead.Clear() && !dead.Limp() && !wear::LimpMode(dead.On({.coils = .8}), plain) && wear::PowerLeft(dead.On({}), plain, map, 4000) < 1, "cleared, one cylinder less");
            int back = 1;
            while (!dead.Step(1, true).changed) back++;
            Check(dead.Limp() && back >= 149 && back <= 1801, "the limp mode comes back");
        }
        wear::RoadTrouble mended({.code = true}, plain, 4);
        Check(mended.Limp() && mended.Clear(), "a stored code");
        for (int step = 0; step < 9000; step++) Check(!mended.Step(step / 500., true).changed, "good parts and it comes back");
        const auto after = wear::Settled({.coils = .8}, {.oil = .2, .coils = .99}, {.live = true}, 5), burnt = wear::Settled({.coils = .8}, {.coils = .82}, {.live = true, .coil = true, .code = true}, 5);
        Check(after.coils < 1 && !after.code && burnt.coils == 1 && burnt.code, "what is left after the race");
        wear::PitCar car;
        car.parts = plain, car.map = map, car.price = 30000, car.money = 90000;
        const auto worse = wear::PitCrew::Changed(car, {.coils = .8}, {.coils = 1, .code = true}), better = wear::PitCrew::Changed(car, {.coils = 1, .code = true}, {.coils = 1, .cleared = true});
        Check(worse.power < .75 && !worse.limpEnds && better.power > 1.1 && better.limpEnds, "what the engine loses");

        // Injectors and turbos.
        dyno::Parts turbo = plain, tdi = plain;
        turbo.turboStage = 2, tdi.diesel = true, tdi.turboStage = 1;
        struct Seen { int bursts = 0, falls = 0, codes = 0, deaths = 0, cuts = 0; };
        const auto race = [&](const char* name, const dyno::Parts& parts, const wear::Wear& w) {
            Seen t;
            for (uint32_t seed = 1; seed <= 200; seed++) {
                wear::RoadTrouble a(w, parts, seed);
                for (int step = 0; step < 15000; step++) {
                    const bool was = a.Dead();
                    const auto now = a.Step(step * 20 / 15000., step % 9 < 7);
                    Check(!now.changed || now.what != wear::RoadTrouble::kNone, "a fault has a name");
                    Check(!a.Limp() || a.Surge() == 0, "no boost in limp mode, so nothing wavers");
                    t.bursts += now.began && now.what != wear::RoadTrouble::kTurbo, t.falls += now.began && now.what == wear::RoadTrouble::kTurbo, t.cuts += now.cut;
                    t.codes += now.changed && a.Limp(), t.deaths += a.Dead() && !was;
                    if (a.Limp() && step % 300 == 0) a.Clear();
                }
            }
            std::printf("%s: %.1f misfires, %.1f falls of the boost, %.2f codes, %.2f deaths a race\n", name, t.bursts / 200., t.falls / 200., t.codes / 200., t.deaths / 200.);
            return t;
        };
        const auto good = race("good parts", turbo, {.turbo = .4, .injectors = .4}), dirty = race("injectors 60%", plain, {.injectors = .6}), done = race("injectors 93%", plain, {.injectors = .93}), nozzles = race("diesel injectors 93%", tdi, {.injectors = .93});
        const auto tired = race("turbo 60%", turbo, {.turbo = .6}), gone = race("turbo 93%", turbo, {.turbo = .93}), none = race("no turbo", plain, {.turbo = .93});
        Check(!good.bursts && !good.falls && !good.codes && !none.falls && !none.codes, "good parts give up");
        Check(dirty.bursts > 100 && done.bursts > dirty.bursts && done.deaths > dirty.deaths && dirty.deaths > 0 && done.codes > dirty.codes && nozzles.bursts > 100 && nozzles.deaths > 0, "injectors get worse and worse");
        Check(tired.falls > 100 && gone.falls > tired.falls * 1.5 && gone.codes > tired.codes * 2 && !gone.deaths, "a turbo gets worse and worse");
        int cutsOut = 0, pours = 0;
        for (uint32_t seed = 1; seed <= 200; seed++) {
            wear::RoadTrouble a({.injectors = .8}, tdi, seed, 0);
            Check(a.Step(0, true).what == wear::RoadTrouble::kInjector && a.Dead() && a.Limp(), "an injector dead at once");
            const auto w = a.On({.injectors = .8});
            CarConfig config{};
            wear::Put(config, wear::Settled({.injectors = .8}, {.injectors = .82}, a.End(), seed));
            const auto kept = wear::Of(config);
            Check(w.injectors == 1 && kept.injectors == 1 && kept.code && kept.drops == w.drops && wear::Of(config) == kept, "how it died is kept");
            Check(wear::RoadTrouble(kept, tdi, seed + 9).End().drops == w.drops, "and is the same in the next race");
            const double off = wear::MixtureOff(w, tdi), petrol = wear::MixtureOff(w, plain);
            Check(w.drops ? off > 0 && petrol > 0 && wear::ExhaustHotter(w) == 0 : off < -3 && petrol > 2 && wear::ExhaustHotter(w) > 60, "rich in a diesel, lean in a petrol engine");
            (w.drops ? cutsOut : pours)++;
            int cuts = 0;
            for (int step = 0; step < 3000; step++) cuts += a.Step(1, true).cut;
            Check((cuts > 0) == w.drops, "only one that cuts out does");
        }
        Check(cutsOut > 40 && pours > 80, "both ways to die");
        const auto label = [](const wear::Wear& w, const dyno::Parts& parts) { return std::string(wear::FaultsOf(w, parts).at(0).label); };
        Check(label({.injectors = 1, .code = true}, tdi) == "INJECTOR LEAKS" && label({.injectors = 1, .code = true, .drops = true}, plain) == "INJECTOR CUTS OUT" && label({.turbo = .8, .code = true}, turbo) == "TURBO WORN" && std::string(wear::FaultsOf({.turbo = .8, .code = true}, turbo).at(1).label) == "BOOST DEVIATION" && label({.code = true}, plain) == "LIMP MODE", "the names of the faults");
        wear::PitCar long_{.wear = {.turbo = .9, .injectors = .8}, .parts = turbo, .map = dyno::FactoryMap(turbo), .price = 30000, .money = 90000};
        wear::PitCrew crew(long_);
        crew.Change({.injectors = 1, .code = true, .drops = true});
        Check(crew.At(5).injectors == 1 && crew.Raced().drops, "the crew knows");
        crew.Repair(1u << 2 | 1u << 5, 5);
        wear::RoadTrouble fixed({.turbo = .9, .injectors = 1, .code = true}, turbo, 3);
        fixed.Mended(crew.Raced());
        Check(!fixed.Limp() && !fixed.Dead() && fixed.Surge() == 0 && wear::Surge(long_.wear, turbo) > 30, "mended in the pits");
    }

    // The page.
    const auto gtdt = [](std::vector<uint8_t> sizes) { // a file with one empty table of each kind
        std::vector<uint8_t> file(8 + sizes.size() * 8, 0);
        std::copy_n("GTDT", 4, file.begin()), file[6] = uint8_t(sizes.size());
        for (size_t i = 0; i < sizes.size(); i++) file[8 + i * 8] = uint8_t(file.size()), file[12 + i * 8] = sizes[i], file.resize(file.size() + sizes[i], 0);
        return file;
    };
    CareerData data{CarParamTables(read("usa_gtmode_data.dat.gz")), CarInfoDirectory({'C', 'A', 'R', 0, 0, 0, 0, 0}), GtModeRaceData(gtdt({0, 0, 0, 2, 2, 2}))};
    data.strict = false;
    { // the pits: a dead coil and clogged jets are mended on the way
        wear::PitCar start;
        start.wear = {.1, .1, 0, .1, 1, .6}, start.parts = plain, start.map = map, start.price = 30000, start.money = 90000;
        wear::PitCrew crew(start);
        const auto choices = crew.Choices(5);
        Check(choices.size() == 2 && choices[1].parts == (1u << 4 | 1u << 5) && choices[1].cost > 0, "what the crew mends");
        Check(!crew.Gains(1u << 5).limpEnds && crew.Gains(1u << 4).limpEnds && crew.Gains(1u << 4).power > 1.4 && !crew.Gains(1).limpEnds && crew.WorthStop(5, 40), "limp mode ends in the pits");
        crew.Repair(choices[1].parts, 5);
        Check(wear::Settled(start.wear, crew.At(10), plain, 10, 5).coils < .2 && !wear::LimpMode(crew.At(10), plain), "mended for good");
    }
    auto garage = std::make_unique<GarageBlock>();
    garage->count = 1, garage->currentCar = 0, garage->money = 31400;
    gt2::career::GarageCar& car = gt2::career::GarageCarAt(*garage, 0);
    car.carId = car.modelId = PackCarId("zbc3n");
    car.config = *CatalogueCarConfig(t, car.carId), car.config.pad82 = dyno::kNoMap, car.value = 28000;
    history::Entry came;
    came.kind = history::Entry::kArrived, came.laps = 2314;
    const int32_t clean = SalePrice(t, car);
    history::Add(car, came);
    came.kind = history::Entry::kRace, came.value = 123;
    history::Add(car, came);
    Check(std::abs(history::Km(car) - 231412.3) < .01 && SalePrice(t, car) < clean && SalePrice(t, car) > clean * .7, "mileage");
    wear::Put(car.config, {.8, .75, 0, .9, 1, .53});
    const auto save = [&](const std::vector<uint32_t>& px, const std::string& name) {
        if (argc < 3) return;
        WritePngRgba(std::string(argv[2]) + "/" + name, 1280, 720, {reinterpret_cast<const uint8_t*>(px.data()), px.size() * 4});
    };
    gt2game::WorkshopPage page(*garage, 0, data, "BMW 330Ci");
    save(page.Draw(), "w1.png");
    Check(page.Items().size() == 16 && page.Items()[size_t(page.Selected())].kind == wear::kService + 3, "it opens on the worst fault");
    const int power = page.PowerNow();
    for (const wear::Wear& w : {wear::Wear{}, {0, .8}, {0, 0, 0, 0, 1}, {0, 0, 0, 0, 0, .53}}) std::printf("330Ci %d PS\n", Power(t, With(car.config, w)));
    const auto pay = [&](bool fresh) { const auto money = garage->money; const int price = fresh ? page.Items()[size_t(page.Selected())].fresh : page.Items()[size_t(page.Selected())].rebuild; const bool first = page.Accept(fresh); Check(!first && garage->money == money && page.Accept(fresh) && garage->money == money - price && price > 0, "payment: " + page.Message()); };
    pay(false);
    Check(std::abs(wear::Of(car.config).engine - .05) < .003 && wear::Of(car.config).oil == 0 && page.PowerNow() > power, "engine rebuilt");
    page.Move(-9);
    Check(!page.Accept(false) && page.Refused(), "coils cannot be rebuilt");
    save(page.Draw(), "w2.png");
    pay(true);
    Check(wear::LimpMode(wear::Of(car.config), DynoPartsOf(t, car.config)), "limp mode stays with a new coil");
    page.Move(1), pay(false);
    Check(wear::Of(car.config).coils == 0 && wear::Of(car.config).injectors < .1, "coils and injectors");
    page.Move(2);
    Check(page.Items()[size_t(page.Selected())].kind == wear::kService + 1 && !page.Accept(false) && page.Refused(), "a clutch at 10 % cannot be rebuilt");
    pay(true);
    save(page.Draw(), "w3.png");
    page.Move(99);
    save(page.Draw(), "w4.png");
    const int held = page.PowerNow();
    Check(page.Accept(false) && !wear::Of(car.config).code && page.PowerNow() > held * 1.2 && !page.Accept(false) && page.Refused(), "the scanner ends the limp mode");
    page.Move(-11);
    Check(page.Items()[size_t(page.Selected())].kind == wear::kService && !page.Accept(true) && page.Refused() && wear::FaultsOf(wear::Of(car.config), DynoPartsOf(t, car.config)).empty(), "all is well");
    page.Move(-2), garage->money = 1, wear::Put(car.config, {0, .5, 0, 0});
    gt2game::WorkshopPage poor(*garage, 0, data, "BMW 330Ci");
    poor.Move(2);
    Check(!poor.Accept(false) && !poor.Accept(false) && garage->money == 1, "on credit");
    { // a checked used car: the dealer pays for what breaks, for so many km and as long as nobody tunes it
        garage->count = 2, garage->money = 5000;
        auto& used = GarageCarAt(*garage, 1);
        used = {}, used.carId = used.modelId = PackCarId("zbc3n"), used.config = *CatalogueCarConfig(t, used.carId), used.config.pad82 = dyno::kNoMap, used.value = 20000;
        Check(WarrantyOf(used, data).left == 0, "a new car has a warranty");
        history::Entry e;
        e.kind = history::Entry::kArrived, e.laps = 300, e.text = kWarrantyMark;
        history::Add(used, e);
        e.kind = history::Entry::kRace, e.value = 1234, e.text = "";
        history::Add(used, e);
        Check(WarrantyOf(used, data).left == 377 && !WarrantyOf(used, data).lost && WarrantyOf(car, data).left == 0, "the km of the warranty");
        wear::Put(used.config, {.5, .3, 0, .9, 1, .2, true});
        gt2game::WorkshopPage w(*garage, 1, data, "BMW 330Ci");
        const auto item = [&](int kind) { return *std::ranges::find(w.Items(), kind, &gt2game::WorkshopPage::Item::kind); };
        Check(item(wear::kService + 4).covered && !item(wear::kService + 5).covered && !item(wear::kService + 1).covered && !item(wear::kService).covered && !item(wear::kService + 3).covered, "what the warranty covers");
        save(w.Draw(), "warranty.png");
        Check(!w.Accept(true) && w.Accept(true) && garage->money == 5000 && wear::Of(used.config).coils == 0, "the dealer does not pay: " + w.Message());
        save(w.Draw(), "warranty-done.png");
        // Its fault code goes at home, for nothing.
        gt2game::WorkshopPage home(*garage, 1, data, "BMW 330Ci", true);
        save(home.Draw(), "scanner.png");
        Check(home.Accept(false) && !wear::Of(used.config).code && !home.Accept(false) && home.Refused() && garage->money == 5000, "the scanner at home");
        wear::Put(used.config, {.5, .3, 0, .9, 1, .2, true});
        gt2game::WorkshopPage dead(*garage, 1, data, "BMW 330Ci", true);
        Check(!dead.Accept(true) && !dead.Accept(true) && wear::Of(used.config).coils == 1 && wear::Of(used.config).code && garage->money == 5000, "the scanner repairs");
        save(dead.Draw(), "scanner-dead.png");
        used.config.steering |= uint16_t(1 << 9);
        const auto tinkered = WarrantyOf(used, data);
        gt2game::WorkshopPage gone(*garage, 1, data, "BMW 330Ci");
        Check(DynoPartsOf(t, used.config).backyard == 0 || (tinkered.lost && std::ranges::none_of(gone.Items(), &gt2game::WorkshopPage::Item::covered)), "a tinkered car is covered");
        std::printf("with a backyard mod the warranty is %s\n", tinkered.lost ? "void" : "good");
        save(gone.Draw(), "warranty-void.png");
        e.value = 4000, history::Add(used, e);
        Check(WarrantyOf(used, data).left == 0, "the warranty never ends");
        garage->count = 1;
    }
    { // Cleaned injectors are not offered another cleaning.
        auto& mine = GarageCarAt(*garage, 0);
        wear::Put(mine.config, {.5, .5, .5, .5, 0, .6}), garage->money = 50000;
        gt2game::WorkshopPage shop(*garage, 0, data, "BMW 330Ci");
        while (shop.Move(-1)) {}
        { // what the mechanic says stays until the part is mended, and he praises only what is over 80%
            const auto says = [](const gt2::words::Say& list, const std::string& q) { return std::ranges::any_of(list.lines, [&](const char* l) { return l && q == l; }); };
            wear::Put(mine.config, {.5, .36, .1, .5, 0, .6});
            gt2game::WorkshopPage talk(*garage, 0, data, "BMW 330Ci");
            std::map<int, std::string> heard;
            for (int round = 0; round < 4; round++) {
                while (talk.Move(-1)) {}
                do {
                    const auto& it = talk.Items()[size_t(talk.Selected())];
                    Check(!talk.Quote().empty() && heard.try_emplace(it.kind, talk.Quote()).first->second == talk.Quote(), "he changed his mind: " + talk.Quote());
                    Check(says(gt2::words::kWorkshopUsed, talk.Quote()) == (it.used > .2 && it.used <= .4 && it.kind != wear::kScanner), "wrong words for " + std::to_string(it.used) + ": " + talk.Quote());
                } while (talk.Move(1));
            }
            while (talk.Items()[size_t(talk.Selected())].kind != wear::kService + 1 && talk.Move(-1)) {}
            save(talk.Draw(), "used.png");
            talk.Accept(false), Check(talk.Accept(false) && talk.Quote() != heard[wear::kService + 1], "no word about the repair");
            const std::string after = talk.Quote();
            talk.Move(1), talk.Move(-1), Check(talk.Quote() == after, "he forgot the repair");
            wear::Put(mine.config, {.5, .5, .5, .5, 0, .6}), garage->money = 50000;
        }
        for (int i = 0; i < 6; i++, shop.Move(1)) {
            const auto it = shop.Items()[size_t(shop.Selected())];
            if (!it.rebuild) continue;
            shop.Accept(false);
            if (it.kind == wear::kService + 5) save(shop.Draw(), "clean.png");
            Check(shop.Accept(false) && !shop.Items()[size_t(shop.Selected())].rebuild, "it sells the same rebuild twice: " + std::to_string(it.kind));
        }
    }
    { // Tyres and brakes: they wear, belong to the set that is on the car, and the Workshop replaces them.
        auto& mine = GarageCarAt(*garage, 0);
        const std::string history_file = std::string(argc > 2 ? argv[2] : "/tmp") + "/chassis-history.txt";
        std::remove(history_file.c_str()), history::SetStore(history_file), mine.config.word7E = 0;
        const auto kit = ChassisKitOf(t, mine);
        chassis::Wear w;
        double bald = 0, thin = 0, warped = 0;
        for (int race = 1; race <= 200 && !(bald && thin && warped); race++) {
            w = chassis::After(w, kit, 12, 12);
            if (!bald && std::max(w.front, w.rear) >= chassis::kBald) bald = race;
            if (!thin && w.pads >= chassis::kThinPads) thin = race;
            if (!warped && w.discs >= chassis::kWarped) warped = race;
        }
        std::printf("tyres worn after %.0f races of 12 km, pads %.0f, discs %.0f; a set $%d, pads $%d, discs $%d, turned $%d\n", bald, thin, warped, ChassisPrice(t, mine, chassis::kTyres), ChassisPrice(t, mine, chassis::kPads), ChassisPrice(t, mine, chassis::kDiscs), TurnedDiscsPrice(t, mine));
        Check(bald >= 12 && bald <= 40 && thin >= 10 && warped > thin, "the lives of tyres and brakes");
        Check(chassis::GripLoss(0, false) == 0 && chassis::GripLoss(.6, false) <= 4 && chassis::GripLoss(1, false) == 20 && chassis::GripLoss(0, true) == 9 && chassis::BrakeLoss({}) == 0 && chassis::Judder({}) == 0, "the losses");
        const size_t shown = history::Of(mine).size();
        const chassis::Wear worn{.85, .92, .8, .75, false};
        history::KeepChassis(mine, worn, 7), history::KeepChassis(mine, worn, 7);
        history::SetStore(history_file);
        Check(std::abs(history::ChassisOf(mine).rear - .92) < .001 && std::abs(history::ChassisOf(mine).discs - .75) < .001 && history::Of(mine).size() == shown, "tyres and brakes in the file");
        const uint16_t row = mine.config.tyresFront;
        mine.config.tyresFront = uint16_t(row + 1);
        Check(history::ChassisOf(mine).rear == 0 && history::ChassisOf(mine).pads > .7, "another set of tyres is worn");
        mine.config.tyresFront = row;
        garage->money = 50000;
        wear::Put(mine.config, {});
        gt2game::WorkshopPage shop(*garage, 0, data, "BMW 330Ci", false, 8);
        const auto at = [&](int kind) { while (shop.Move(-1)) {} while (shop.Items()[size_t(shop.Selected())].kind != kind && shop.Move(1)) {} return shop.Items()[size_t(shop.Selected())]; };
        Check(shop.Items()[size_t(shop.Selected())].kind == chassis::kTyres, "it opens on the worn tyres");
        save(shop.Draw(), "chassis-tyres.png");
        at(chassis::kDiscs), save(shop.Draw(), "chassis-discs.png");
        const auto discs = at(chassis::kDiscs);
        Check(discs.rebuild && discs.rebuild < discs.fresh && !shop.Accept(false) && shop.Accept(false) && std::abs(history::ChassisOf(mine).discs - .1) < .001 && garage->money == 50000 - discs.rebuild, "turned discs");
        const auto pads = at(chassis::kPads);
        Check(!pads.rebuild && !shop.Accept(false) && shop.Refused() && !shop.Accept(true) && shop.Accept(true) && history::ChassisOf(mine).pads == 0 && history::ChassisOf(mine).rear > .9, "new pads");
        at(chassis::kTyres);
        Check(!shop.Accept(true) && shop.Accept(true) && history::ChassisOf(mine).rear == 0 && history::ChassisOf(mine).discs > .05 && chassis::NotesOf(history::ChassisOf(mine)).empty(), "new tyres");
        const chassis::Wear was{.7, .72, .6, .3}, now{.76, .82, .66, .32};
        save(gt2game::DrawRaceNotes("BMW 330Ci", {.1, .2, .3, .31, .4, .47}, {.16, .22, .35, .40, 1, .53}, [&] { auto p = plain; p.turboStage = 1; return p; }(), 12.4, 231412, {"NEW FAULT: Rear tyres worn. The Workshop fits a new set."}, &was, &now), "raport-opony.png");
    }
    { // The other parts: the shops' ones wear, the Workshop mends them, another part on the car is another state.
        auto& mine = GarageCarAt(*garage, 0);
        const auto kit = ChassisKitOf(t, mine);
        Check(kit.Has(chassis::kGearbox) && kit.Has(chassis::kDampers) && kit.Has(chassis::kPump) && kit.Has(chassis::kPlugs), "what a 330Ci has");
        chassis::Wear w;
        std::array<int, chassis::kMore> races{};
        for (int race = 1; race <= 400; race++) {
            w = chassis::After(w, kit, 12, 0);
            for (int i = 0; i < chassis::kMore; i++) if (!races[size_t(i)] && w.more[size_t(i)] >= chassis::kTired) races[size_t(i)] = race;
        }
        for (int i = 0; i < chassis::kMore; i++) {
            std::printf("%s: %d races of 12 km, new $%d, rebuilt $%d\n", chassis::MoreName(i, false), races[size_t(i)], MorePrice(t, mine, chassis::kFirstMore + i, false), MorePrice(t, mine, chassis::kFirstMore + i, true));
            Check(kit.Has(i) ? races[size_t(i)] >= 10 && races[size_t(i)] <= 120 : !races[size_t(i)], std::string("the life of ") + chassis::MoreName(i, false));
            chassis::Wear one;
            Check(chassis::SymptomsOf(one, kit) == chassis::Symptoms{}, "new parts have symptoms");
            one.more[size_t(i)] = 1;
            Check((chassis::SymptomsOf(one, kit) == chassis::Symptoms{}) != kit.Has(i) && chassis::NotesOf(one).size() == 1, std::string("no symptom of ") + chassis::MoreName(i, false));
        }
        w = {.1, .1, .1, .1};
        for (int i = 0; i < chassis::kMore; i++) w.more[size_t(i)] = kit.Has(i) ? .72 + i * .03 : 0;
        history::KeepChassis(mine, w, 9);
        Check(std::abs(history::ChassisOf(mine).more[chassis::kPlugs] - .93) < .001, "the others in the file");
        const uint16_t row = mine.config.gearbox;
        mine.config.gearbox = uint16_t(row + 1);
        Check(history::ChassisOf(mine).more[chassis::kGearbox] == 0 && history::ChassisOf(mine).more[chassis::kDampers] > .7, "another gearbox is worn");
        mine.config.gearbox = row, garage->money = 50000;
        gt2game::WorkshopPage shop(*garage, 0, data, "BMW 330Ci", false, 10);
        while (shop.Move(-1)) {}
        save(shop.Draw(), "more-top.png");
        for (size_t i = 0; i < shop.Items().size(); i++, shop.Move(1)) {
            const auto it = shop.Items()[size_t(shop.Selected())];
            if (it.kind < chassis::kFirstMore) continue;
            if (it.kind == chassis::kFirstMore + chassis::kDampers) save(shop.Draw(), "more-dampers.png");
            const size_t part = size_t(it.kind - chassis::kFirstMore);
            Check(it.fresh > 0 && it.rebuild < it.fresh, "prices of " + std::string(chassis::MoreName(int(part), false)));
            if (it.rebuild) Check(!shop.Accept(false) && shop.Accept(false) && std::abs(history::ChassisOf(mine).more[part] - .1) < .001 && !shop.Items()[size_t(shop.Selected())].rebuild, "a rebuild");
            Check(!shop.Accept(true) && shop.Accept(true) && history::ChassisOf(mine).more[part] == 0, "a new one");
        }
        save(shop.Draw(), "more-bottom.png");
        history::KeepChassis(mine, w, 9);
        save(gt2game::WorkshopPage(*garage, 0, data, "BMW 330Ci", true).Draw(), "more-scanner.png");
        auto later = w;
        for (double& v : later.more) if (v) v += .02;
        auto turbo = kit;
        turbo.has = 255;
        save(gt2game::DrawRaceNotes("BMW 330Ci", {.1, .2, .3, .31, .4, .47}, {.16, .22, .35, .40, 1, .53}, [&] { auto p = plain; p.turboStage = 1; return p; }(), 12.4, 231412, {"NEW FAULT: Dampers worn. The Workshop mends it."}, &w, &later, &turbo), "more-report.png");
    }
    { // Nothing is free, not even in the cheapest car: the page takes a price of 0 for a part that is as good as new.
        int cars = 0, cheap = 0;
        for (size_t i = 0; i < CarCatalogueCount(t); i++) {
            const auto& row = CarCatalogueAt(t, i);
            const auto config = CatalogueCarConfig(t, row.spec.carId);
            if (!config) continue;
            career::GarageCar one{};
            one.carId = one.modelId = row.spec.carId, one.config = *config, one.config.pad82 = dyno::kNoMap;
            const auto kit = ChassisKitOf(t, one);
            const auto parts = DynoPartsOf(t, one.config);
            const std::string id = UnpackCarId(row.spec.carId);
            for (int k = 0; k < chassis::kMore; k++) Check(!kit.Has(k) || MorePrice(t, one, chassis::kFirstMore + k, false) > 0, id + ": free " + chassis::MoreName(k, kit.diesel));
            for (const int k : {chassis::kTyres, chassis::kPads, chassis::kDiscs}) Check(ChassisPrice(t, one, k) > 0, id + ": free tyres or brakes");
            for (int k = wear::kService; k <= wear::kService + 5; k++)
                if ((k != wear::kService + 2 || parts.Turbo()) && (k != wear::kService + 4 || !parts.diesel)) Check(wear::NewPrice(k, row.price, parts, 0) > 0, id + ": free part " + std::to_string(k));
            cars++, cheap += MorePrice(t, one, chassis::kFirstMore + chassis::kPlugs, false) == 50;
        }
        std::printf("%d cars, nothing free; plugs for $50 in %d\n", cars, cheap);
        auto& mine = GarageCarAt(*garage, 0);
        const auto before = mine;
        mine.carId = mine.modelId = PackCarId("z0682"), mine.config = *CatalogueCarConfig(t, mine.carId), mine.config.pad82 = dyno::kNoMap, garage->money = 1000;
        chassis::Wear w;
        w.more[chassis::kPlugs] = .54;
        history::KeepChassis(mine, w, 11);
        gt2game::WorkshopPage shop(*garage, 0, data, "Honda CIVIC 1500 3door CX '79", false, 12);
        while (shop.Items()[size_t(shop.Selected())].kind != chassis::kFirstMore + chassis::kPlugs && shop.Move(1)) {}
        save(shop.Draw(), "civic-plugs.png");
        Check(!shop.Accept(true) && shop.Accept(true) && history::ChassisOf(mine).more[chassis::kPlugs] == 0 && garage->money == 950, "new plugs for the Civic of 1979");
        mine = before;
    }
    { // A little wear is no news: 97% of the power says nothing, and only an engine with low oil pressure is sent to be rebuilt.
        const auto engine = [](double v) { wear::Wear w; w.engine = v; return wear::EngineNote(w); };
        const auto turbo = [](double v) { wear::Wear w; w.turbo = v; return wear::TurboNote(w); };
        Check(engine(0).empty() && engine(.17).empty() && engine(.4).empty() && engine(.45) == "The engine is worn and makes 89% of its power.", "an engine hardly worn");
        Check(engine(.7).find("Workshop") == std::string::npos && engine(.75) == "The engine is worn and makes 77% of its power. The Workshop rebuilds it.", "an engine to rebuild");
        Check(turbo(.3).empty() && turbo(.4) == "The turbo is worn and makes 86% of its boost." && turbo(.6).ends_with("The Workshop rebuilds it."), "the turbo's note");
    }
    plain.turboStage = 1;
    save(gt2game::DrawRaceNotes("BMW 330Ci", {.1, .2, .3, .31, .4, .47}, {.16, .22, .35, .40, 1, .53}, plain, 12.4, 231412, {"NEW FAULT: Ignition coil dead. The Workshop fits a new one.", "NEW FAULT: Injectors clogged. The Workshop cleans or replaces them.", "The clutch slipped and wore down.", "Your driver is now level 4."}), "raport.png");
    std::printf(failures ? "%d FAILURES\n" : "workshop checks passed, %d cars\n", failures ? failures : cars);
    return failures != 0;
}

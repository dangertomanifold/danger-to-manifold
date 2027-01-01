// The Banger Cup (game/career/banger_cup.h, gt2formats/banger_wear.h): gt2bangercupchecks <assets> [folder for pictures [disc]]
// With the disc the whole race is driven by the AI on both courses, and the wear's figures are printed.
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <set>
#include <string>

#include "banger_page.h"
#include "game/career/banger_cup.h"
#include "game/career/car_history.h"
#include "game/career/tuning.h"
#include "game/sim/banger_race.h"
#include "game/sim/simulation_mode.h"
#include "gt2export/png_writer.h"
#include "gt2formats/backyard_mods.h"
#include "gt2formats/car_wear.h"
#include "gt2formats/gtmode_tables.h"
#include "gt2formats/race_faults.h"
#include "gt2formats/translate.h"
#include "gt2vfs/disc_image.h"
#include "gt2vfs/gtfs.h"
#include "race_common.h"
#include "race_options.h"

using namespace gt2;
namespace cup = career::banger;
namespace {
int failures = 0;
void Check(bool ok, const std::string& what) { if (!ok && ++failures < 40) std::printf("FAILED: %s\n", what.c_str()); }
std::vector<uint8_t> Read(const std::string& path) { std::ifstream f(path, std::ios::binary); return {std::istreambuf_iterator<char>(f), {}}; }
std::vector<uint8_t> EmptyRaces() { // a GTDT file with one empty table of each kind
    const uint8_t sizes[6] = {0, 0, 0, 2, 2, 2};
    std::vector<uint8_t> file(8 + 6 * 8, 0);
    std::memcpy(file.data(), "GTDT", 4);
    file[6] = 6;
    for (size_t i = 0; i < 6; i++) file[8 + i * 8] = uint8_t(file.size()), file[12 + i * 8] = sizes[i], file.resize(file.size() + sizes[i], 0);
    return file;
}
void Save(const std::vector<uint32_t>& p, const std::string& path) { WritePngRgba(path, 1280, 720, std::span(reinterpret_cast<const uint8_t*>(p.data()), p.size() * 4)); }

career::GarageCar Bought(const CarParamTables& t, uint32_t id) {
    career::GarageCar car{};
    car.carId = car.modelId = id, car.config = *CatalogueCarConfig(t, id), car.config.pad82 = dyno::kNoMap, car.config.word7E = 1;
    auto sheet = std::make_unique<career::TuneSheet>();
    std::vector<uint8_t> scratch(0x400, 0);
    career::LoadCarSheet(*sheet, car, t);
    career::StoreCarSheet(car, *sheet, t, career::BuildScratch{scratch.data()});
    return car;
}

// The share of cars that stop, and the average of every part at the end, for a way of driving that alternates full throttle up to `revs` with braking.
struct Fleet { double dead = 0; double used[banger::kParts]{}; double when = 0; };
Fleet Drive(double revs, double throttle, double brake, double slide, int steps, double worn = .4) {
    Fleet f;
    constexpr int kCars = 400;
    for (uint32_t n = 0; n < kCars; n++) {
        banger::Car car({{worn, worn, worn, worn, worn}, 1.2}, n * 7919 + 13);
        for (int i = 0; i < steps && !car.Dead(); i++) {
            const bool brakes = i % 100 < 14;
            banger::Driving d{1. / steps, brakes ? .6 : .72 + (revs - .72) * (i % 25 / 24.), brakes ? 0 : throttle, brakes ? brake : 0, brakes ? slide : slide / 3, i % 25 == 0};
            if (i % 25 == 0) d.revs = revs;
            car.Step(d);
            if (car.Dead()) f.when += double(i) / steps;
        }
        f.dead += car.Dead();
        for (int p = 0; p < banger::kParts; p++) f.used[p] += car.Used(p) / kCars;
    }
    f.when /= std::max(1., f.dead), f.dead /= kCars;
    return f;
}

void Races(const char* image, const CarParamTables& t, const CarInfoDirectory& cars) {
    using namespace gt2game;
    DiscImage disc(image);
    GtfsVolume vol(disc);
    for (int g = 0; g < 2; g++) {
        RaceData course;
        LoadRaceTrack(disc, vol, cup::kGroups[size_t(g)].track, {}, course);
        course.originalCatalogueOpponents = true;
        int started = 0, out = 0, home = 0;
        double sum[banger::kParts]{}, seconds = 0;
        std::map<std::string, int> places;
        constexpr int kRaces = 3;
        for (uint32_t seed = 1; seed <= kRaces; seed++) {
            RaceData d = course;
            auto field = cup::Rivals(t, cars, g, 0, g ? 170 : 80, 12, seed * 31337);
            std::erase_if(field, [&](const auto& r) { return !vol.Has("carobj/" + UnpackCarId(r.id) + ".cdo"); }); // bodies that are not on the disc
            if (field.size() > 6) field.resize(6);
            for (const auto& r : field) AddCarRecord(vol, t, r.id, r.config, 0, d), d.gridSlots.push_back(uint8_t(d.gridSlots.size()));
            RaceOptions o;
            o.laps = cup::kLaps, o.countdown = false, o.aiPlayer = true;
            sim::RaceSim race;
            SetupRace(race, d, field.size(), o);
            race.SetStreetPhysics(true);
            std::vector<banger::Racer> racers(field.size());
            for (size_t i = 0; i < racers.size(); i++) {
                const double w = .3 + .05 * double(i);
                racers[i].car = banger::Car({{w, w, w, .6, w}, 1.3}, seed * 991 + uint32_t(i)), racers[i].base = racers[i].now = {11, 12, 6, 0, 90, {}};
                race.SetChassis(i, racers[i].base);
            }
            std::vector<sim::PadRecord> pads(field.size());
            int step = 0;
            for (; step < 30 * 60 * 20; step++) {
                race.Step(pads.data());
                bool over = true;
                for (size_t i = 0; i < racers.size(); i++) {
                    const auto news = banger::Step(racers[i], race.CarAt(i).body, course.extras.courseLength, cup::kLaps);
                    if (news.changed) race.SetChassis(i, racers[i].now);
                    if (news.died) race.CutFuel(i), std::printf("  %s seed %u: %s stops after %.0f%%\n", cup::kGroups[size_t(g)].track, seed, d.carIds[i].c_str(), racers[i].share * 100);
                    over &= racers[i].stopped || race.CarAt(i).body.finishFlag != 0;
                }
                if (over) break;
            }
            for (size_t i = 0; i < racers.size(); i++) {
                started++, out += racers[i].stopped && !race.CarAt(i).body.finishFlag, home += race.CarAt(i).body.finishFlag != 0;
                for (int p = 0; p < banger::kParts; p++) sum[p] += racers[i].car.Gained(p);
            }
            seconds += step / 30.;
        }
        std::printf("%s: %.0f m, %d cars, %d out, %d home, %.0f s a race; taken: engine %.2f, gearbox %.2f, brakes %.2f, tyres %.2f, exhaust %.2f\n", cup::kGroups[size_t(g)].track, course.extras.courseLength / 65536., started, out, home,
                    seconds / kRaces, sum[0] / started, sum[1] / started, sum[2] / started, sum[3] / started, sum[4] / started);
        Check(out + home == started, "every car either gets home or stops");
        Check(out > 0 && out < started * 2 / 3, "some do not get home, most do");
    }
}
} // namespace

int main(int argc, char** argv) try {
    if (argc < 2) return 2;
    const std::string assets = argv[1];
    const CarParamTables t(Read(assets + "/carparam/usa_gtmode_data.dat.gz"));
    const CarInfoDirectory cars(Read(std::filesystem::exists(assets + "/carparam/.carinfoa") ? assets + "/carparam/.carinfoa" : assets + "/.carinfoa"));
    const career::CareerData data{CarParamTables(Read(assets + "/carparam/usa_gtmode_data.dat.gz")), cars, GtModeRaceData(EmptyRaces()), {}, {}, {}, false};
    career::history::SetStore(std::filesystem::temp_directory_path() / "banger-cup-checks.txt");

    std::vector<uint32_t> in[2];
    for (size_t row = 0; row < CarCatalogueCount(t); row++) {
        const uint32_t id = CarCatalogueAt(t, row).spec.carId;
        if (!cup::Eligible(t, id)) continue;
        in[cup::GroupOf(t, id)].push_back(id);
        const std::string who = UnpackCarId(id) + " ";
        Check(cup::ValueOf(t, id) <= 2500 && backyard::Beater(t, id), who + "is a banger");
        career::GarageBlock g{};
        g.count = 1, g.currentCar = 0, g.money = 1000, g.cars[0] = Bought(t, id);
        auto& car = g.cars[0];
        Check(!cup::FromShop(t, id, car.config), who + "has nothing from the shop as it is sold");
        const auto before = cup::Check(t, car);
        Check(before.size() == 4 && before[0].ok && before[1].ok && !before[2].ok && !before[3].ok, who + "needs the tyres and the mod");
        const int group = cup::GroupOf(t, id), bill = before[2].price + before[3].price;
        Check(bill == (before[3].mod == backyard::kMap ? 50 : 40), who + "pays 40 or 50 dollars");
        auto poor = g;
        poor.money = bill - 1;
        Check(!cup::FitTheLot(poor, 0, data, 1) && poor.money == bill - 1, who + "gets nothing without the money");
        Check(cup::FitTheLot(g, 0, data, 1) && g.money == 1000 - bill, who + "gets the lot");
        for (const auto& n : cup::Check(t, car)) Check(n.ok, who + "passes afterwards");
        Check(cup::GroupOf(t, car.carId) == group, who + "stays in its group");
        Check(cup::FitTheLot(g, 0, data, 1) && g.money == 1000 - bill, who + "pays once");
        auto worn = career::history::ChassisOf(car);
        worn.rear = .95, career::history::KeepChassis(car, worn, 2);
        Check(!cup::Check(t, car)[2].ok, who + "needs other tyres when they are bald");
        if (const int exhaust = career::PartRow(t, 0x1A, id); exhaust >= 0) { // a part of the shop
            auto tuned = Bought(t, id);
            tuned.config.muffler = uint16_t(exhaust);
            Check(cup::FromShop(t, id, tuned.config), who + "with a sports exhaust stays out");
        }
        auto dead = car;
        wear::Wear w = wear::Of(dead.config);
        w.engine = 1, wear::Put(dead.config, w);
        Check(std::ranges::any_of(cup::Check(t, dead), [](const cup::Need& n) { return n.what == cup::Need::kEngine && !n.ok; }), who + "with a dead engine stays out");
    }
    std::printf("%zu rusty, %zu rusty but quick\n", in[0].size(), in[1].size());
    Check(in[0].size() >= 12 && in[1].size() >= 12, "enough cars in both");
    Check(!cup::Eligible(t, PackCarId("zbc3n")), "a 330Ci is no banger");

    for (int g = 0; g < 2; g++)
        for (const uint32_t own : in[g]) {
            const auto config = Bought(t, own).config;
            const int power = cup::PowerOf(t, config);
            for (uint32_t seed = 1; seed < 4; seed++) {
                const auto field = cup::Rivals(t, cars, g, own, power, 5, seed * 77);
                Check(field.size() == 5, "five rivals for " + UnpackCarId(own));
                std::set<uint32_t> ids;
                int close = 0;
                for (const auto& r : field) {
                    ids.insert(r.id), close += r.power < power * 2 && r.power * 2 > power;
                    Check(r.id != own && cup::GroupOf(t, r.id) == g && cup::Eligible(t, r.id), "a rival of the group");
                    const int mod = cup::MustHave(t, r.config);
                    Check(mod >= 0 && backyard::Fitted(t, r.config) & backyard::Bit(mod), "with the same kind of mod");
                }
                Check(ids.size() == 5 && close >= 4, "five different ones, about as strong as " + UnpackCarId(own));
            }
        }

    const Fleet hard = Drive(1, 1, 1, .5, 6000), easy = Drive(.82, .85, .55, .15, 6000), shortRace = Drive(1, 1, 1, .5, 2500);
    const auto print = [](const char* how, const Fleet& f) { std::printf("%-8s %3.0f%% die at %.0f%% of the race; engine %.2f, gearbox %.2f, brakes %.2f, tyres %.2f, exhaust %.2f\n", how, f.dead * 100, f.when * 100, f.used[0], f.used[1], f.used[2], f.used[3], f.used[4]); };
    print("flat out", hard), print("gently", easy), print("short", shortRace);
    Check(hard.dead > .4 && hard.dead < .9, "who never lifts mostly does not get home");
    Check(easy.dead < .05 && easy.used[banger::kEngine] > .45, "who spares it nearly always does, with not much left");
    Check(std::abs(hard.dead - shortRace.dead) < .03, "a short course is as hard as a long one");
    Check(banger::Kept(.2, banger::Car({}, 1), banger::kEngine) == .2, "a car that has not raced keeps what it had");

    if (argc > 2) {
        const std::string out = argv[2];
        gt2game::BangerResult r;
        r.car = "Honda CR-X SiR '90", r.done = 3, r.money = 1790;
        r.events = {{2, "Engine runs hot", "It is losing power.", true}, {4, "Engine blown", "It went no further.", true}};
        r.parts = {{"Engine", .46, .996}, {"Gearbox", .38, .62}, {"Ignition coils", .1, .1}, {"Injectors", .3, .44}, {"Tyres", .6, .92}, {"Brake pads", .5, .86}};
        Save(r.Draw(), out + "/banger-out.png");
        lang::Use(lang::Language::kPolish);
        Save(r.Draw(), out + "/banger-out-pl.png");
        lang::Use(lang::Language::kEnglish);
    }
    if (argc > 3) Races(argv[3], t, cars);
    std::printf(failures ? "banger cup: %d failed\n" : "banger cup checks passed\n", failures);
    return failures != 0;
} catch (const std::exception& e) {
    std::printf("FAILED: %s\n", e.what());
    return 1;
}

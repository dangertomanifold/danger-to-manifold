// The B-Spec driver: what it learns, how it drives, its file. argv[1] = a folder for the file.
#include "no_drift.h"
#include "gt2formats/pit_work.h"
#include "notice_board.h"
#include "page_canvas.h"
#include "game/career/bspec.h"
#include "../tools/gt2game/events_page.h"
#include "../tools/gt2game/driver_choice.h"
#include "../tools/gt2game/race_notes.h"
#include "gt2export/png_writer.h"
#include "gt2formats/car_info.h"
#include <cstdlib>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
#include <set>
#include <stdexcept>
using namespace gt2;
using namespace gt2::career;
static void Check(bool ok, const char* what) { if (!ok) throw std::runtime_error(what); }
int main(int argc, char** argv) {
    gt2game::page::sonyPad = std::getenv("GT2_SONY_PAD") != nullptr;
    try {
        Check(argc > 2, "a folder, the assets");
        const auto path = std::filesystem::path(argv[1]) / "bspec-test.txt";
        std::filesystem::remove(path);
        bspec::SetStore(path);
        const uint32_t car = PackCarId("zbc3n"), other = PackCarId("zsu1n");
        auto skill = bspec::SkillOf(bspec::Get(), "Trial Mountain Circuit", car);
        Check(skill.level == 1 && skill.total == 0, "a new driver");
        auto last = bspec::PersonaOf(skill, 7);
        Check(last.pace < 0x1000 && last.consistency == 0x333 && last.error == 0x4CC, "a beginner");
        for (int race = 0; race < 60; race++) {
            bspec::Learn("Trial Mountain Circuit", car, 11.5, race % 3 + 1);
            skill = bspec::SkillOf(bspec::Get(), "Trial Mountain Circuit", car);
            const auto now = bspec::PersonaOf(skill, 7);
            Check(now.pace >= last.pace && now.consistency >= last.consistency && now.error <= last.error, "experience makes it worse");
            if (race % 10 == 0) std::cout << "  after race " << race + 1 << ": level " << skill.level << ", track " << int(skill.course * 100) << "%, car " << int(skill.car * 100) << "%, pace " << now.pace / 40.96 << "%\n";
            last = now;
        }
        Check(last.pace <= 0x1000 * 1.021 && last.error >= 0 && skill.level <= 50, "the best driver");
        const auto strange = bspec::SkillOf(bspec::Get(), "Laguna Seca", other);
        Check(strange.level == skill.level && strange.course == 0 && strange.car == 0 && strange.total < skill.total, "a course and a car it does not know");
        const auto before = bspec::Get();
        bspec::SetStore(path);
        const auto after = bspec::Get();
        Check(std::abs(after.km - before.km) < .01 && after.races == 60 && after.wins == 20 && after.courses.size() == 1 && after.cars.count(car) == 1 && after.log.size() == before.log.size() && after.log.size() == 60 && after.log.back().course == "Trial Mountain Circuit" && after.log.back().car == car, "the file");
        // The special events: names, entry, prizes, store and page. argv[2] = the pack's assets.
        const auto store = std::filesystem::path(argv[1]) / "events-test.txt";
        std::filesystem::remove(store);
        SetSpecialStore(store);
        std::ifstream in(std::string(argv[2]) + "/.carinfoa", std::ios::binary);
        const CarInfoDirectory cars(std::vector<uint8_t>(std::istreambuf_iterator<char>(in), {}));
        std::set<std::string> ids;
        for (const auto& e : SpecialEvents()) {
            Check(ids.insert(e.id).second && e.laps > 0 && e.prize > 0 && !e.field.empty(), "an event");
            for (const char* id : e.field) Check(cars.Find(PackCarId(id)) != nullptr, id);
        }
        const auto& civic = SpecialEvents()[0];
        Check(SpecialCheck(civic, "Honda CIVIC TYPE R", 185) == SpecialEntry::kOk && SpecialCheck(civic, "Honda CIVIC TYPE R", 201) == SpecialEntry::kTooStrong, "the power limit");
        Check(SpecialCheck(civic, "BMW 330Ci", 100) == SpecialEntry::kWrongCar && SpecialCheck(SpecialEvents()[1], cars.Find(PackCarId("zbt8n"))->name, 140) == SpecialEntry::kOk, "the cars");
        Check(SpecialPrize(civic, 1) == 4000 && SpecialPrize(civic, 6) == 200 && SpecialPrize(civic, 7) == 0, "prizes");
        SpecialResult(civic.id, 3), SpecialResult(civic.id, 1), SpecialResult(civic.id, 2);
        SetSpecialStore(store);
        Check(SpecialBest(civic.id) == 1 && SpecialBest("gt500-fuji") == 0, "the best place");
        auto garage = std::make_unique<GarageBlock>();
        garage->money = 123456, garage->currentCar = 0, garage->count = 1;
        GarageCarAt(*garage, 0).carId = car, GarageCarAt(*garage, 0).powerFlags = 231;
        gt2game::EventsPage page(*garage, [&](uint32_t id) { const auto* c = cars.Find(id); return c ? c->name : std::string("?"); }, [](const std::string&) { return true; });
        const auto save = [&](const char* name) {
            const auto px = page.Draw();
            std::vector<uint8_t> bytes(px.size() * 4);
            std::memcpy(bytes.data(), px.data(), bytes.size());
            WritePngRgba(std::string(argv[1]) + "/" + name, 1280, 720, bytes);
        };
        Check(page.Accept(), "the free course");
        save("events-free.png");
        page.Move(1);
        for (const int drive : {0, 2, 3, 4}) GarageCarAt(*garage, 0).weightDrive = uint16_t(drive << 13 | 1300), Check(page.Accept(), "the drift contest");
        GarageCarAt(*garage, 0).weightDrive = 1 << 13 | 1300;
        for (const char* name : {"drift-refused-1.png", "drift-refused-2.png"}) Check(!page.Accept(), "a front-driven car stays out of the drift contest"), save(name);
        Check(gt2game::NoDriftWords() != gt2game::NoDriftWords(), "two jokes in turns");
        page.Move(-1);
        Check(page.Accept(), "and drives on any course");
        page.Move(gt2game::EventsPage::kFirstEvent);
        Check(!page.Accept(), "a coupe in the compact cup");
        save("events-refused.png");
        page.Move(3);
        Check(page.Accept(), "the 330Ci at Laguna Seca");
        page.Move(8);
        save("events-long.png");
        page.Show({"Place 1, prize Cr 50000", "Your driver is now level 4.", "The oil is worn. The Workshop changes it."}, false);
        save("events-result.png");
        const auto choice = gt2game::DrawDriverChoice("driver level 4, track 35%, car 20%", gt2game::RaceDriver::kDrift);
        std::vector<uint8_t> picture(choice.size() * 4);
        std::memcpy(picture.data(), choice.data(), picture.size());
        WritePngRgba(std::string(argv[1]) + "/driver-choice.png", 1280, 720, picture);
        const auto refused = gt2game::DrawDriverChoice("driver level 4, track 35%, car 20%", gt2game::RaceDriver::kDrift, gt2game::NoDriftWords());
        std::memcpy(picture.data(), refused.data(), picture.size());
        WritePngRgba(std::string(argv[1]) + "/driver-refused.png", 1280, 720, picture);
        const auto notes = gt2game::DrawRaceNotes("BMW 330Ci", {.8, .2, .5, .3}, {.84, .22, .57, .31}, {}, 12, 50000, {"Your driver is now level 4.", "Repairs in the pits, Cr 1500", "The oil is worn. The Workshop changes it."});
        std::memcpy(picture.data(), notes.data(), picture.size());
        WritePngRgba(std::string(argv[1]) + "/race-notes.png", 1280, 720, picture);
        bspec::Driver known;
        for (int i = 0; i < 9; i++) {
            const char* const names[] = {"Tahiti Road", "Laguna Seca Raceway", "Nurburgring Nordschleife", "Suzuka Circuit", "Trial Mountain", "Grand Valley Speedway", "Rome Circuit"};
            known.km += 14, known.races++, known.wins += i % 3 == 0, known.courses[names[i % 7]] += 14, known.cars[PackCarId(i % 2 ? "zbt6n" : "zbc3n")] += 14;
            known.log.push_back({known.km, 1 + i % 3, PackCarId(i % 2 ? "zbt6n" : "zbc3n"), names[i % 7]});
        }
        for (int level = 1; level < 50; level++) Check(bspec::LevelAt(bspec::LevelKm(level) + .01) == level, "where a level begins");
        const auto named = [&](uint32_t id) { const auto* c = cars.Find(id); return c ? c->name : std::string("?"); };
        for (const bool fresh : {false, true}) {
            const auto profile = gt2game::DrawDriverProfile(fresh ? bspec::Driver{} : known, named);
            std::memcpy(picture.data(), profile.data(), picture.size());
            WritePngRgba(std::string(argv[1]) + (fresh ? "/driver-new.png" : "/driver-profile.png"), 1280, 720, picture);
        }
        { // the pit crew
            wear::PitCar start;
            start.wear = {.7, .1, .92, .1}, start.parts.turboStage = 3, start.parts.boostCap10 = 13, start.parts.computer = true, start.parts.intercooler = 1, start.price = 40000, start.money = 100000;
            start.map = dyno::CurrentMap({}, start.parts);
            wear::PitCrew crew(start);
            const auto choices = crew.Choices(20);
            Check(choices.size() == 3 && choices[0].parts == 0 && choices[0].cost == 0 && choices[1].parts == 1 && choices[2].parts == 5, "what the crew offers");
            Check(choices[1].seconds > 5 && choices[2].seconds > choices[1].seconds && choices[2].cost > choices[1].cost, "a longer stop for more work");
            Check(crew.Advised(20, 60) == 2, "a worn turbo is worth it with 60 km to go");
            Check(crew.Advised(20, 1) != 2, "not on the last km");
            Check(crew.Gains(4).power > 1.1 && crew.Gains(1).power == 1, "the power comes back");
            sim::CarParams worn{}, fresh{};
            worn.turboSpoolRpm100 = fresh.turboSpoolRpm100 = 35;
            wear::Apply(worn, start.wear, start.parts, start.map);
            Check(crew.Gains(4).spoolRpm == 700 && worn.turboSpoolRpm100 * 100 - crew.Gains(4).spoolRpm == fresh.turboSpoolRpm100 * 100 && crew.Gains(1).spoolRpm == 0, "the boost comes as early as with a new turbo");
            Check(crew.WorthStop(5, 60) && !crew.WorthStop(5, 3), "the driver comes in for a worn turbo, but not at the end");
            for (int z = 0; z < dyno::kZones; z++) {
                double last = 1;
                for (int w = 0; w <= 20; w++) {
                    const double left = wear::PowerLeft({0, 0, w / 20.0, 0}, start.parts, start.map, start.parts.ZoneRpm(z));
                    Check(w <= 4 ? left == 1 : left < last || start.map.boost10[size_t(z)] == 0, "a turbo is sound up to 20 %, then loses more and more");
                    last = left;
                }
            }
            Check(wear::TurboBoost({0, 0, 1, 0}) == 0 && wear::TurboBoost({0, 0, .2, 0}) == 1, "a dead turbo makes no boost");
            Check(wear::EngineLamp(1) == 0 && wear::EngineLamp(.86) == 0 && wear::EngineLamp(.84) == 1 && wear::EngineLamp(.71) == 1 && wear::EngineLamp(.69) == 2 && wear::EngineLamp(crew.Power()) == 2, "check engine from 15 %, stop engine from 30 %");
            wear::PitCar good = start;
            good.wear = {.5, .1, .1, .1};
            Check(!wear::PitCrew(good).WorthStop(5, 200), "a healthy car stays out");
            for (double left = 1; left < 100; left++) if (crew.WorthStop(5, left)) { std::cout << "worn turbo: worth a stop from " << left << " km to go\n"; break; }
            const double before = crew.Power();
            const auto untouched = crew.At(40);
            crew.Repair(choices[2].parts, 20);
            Check(crew.At(20).turbo == 0 && crew.At(20).oil == 0 && crew.At(40).turbo < untouched.turbo && crew.At(40).engine > 0 && crew.Cost() == choices[2].cost, "worn from the repair on");
            Check(wear::EngineLamp(crew.Power()) == 0, "the lamp goes out after the repair");
            Check(!crew.WorthStop(21, 200), "once is enough");
            std::cout << "power " << before << " -> " << crew.Power() << "\n";
            Check(before < .75 && crew.Power() > .97, "a worn turbo is felt, and so is a new one");
            Check(crew.Gains(4).power == 1 && crew.Gains(4).spoolRpm == 0 && crew.Choices(21).size() == 1, "nothing left to do");
            start.money = 0;
            Check(wear::PitCrew(start).Choices(20).size() == 1, "no money, tyres only");
            const auto notice = gt2game::NoticeBoard("PIT STOP     {S} " + choices[2].name + "     " + std::to_string(choices[2].seconds) + " s     Cr " + std::to_string(choices[2].cost), "Wear:   oil 70%   clutch 10%   turbo 92%   engine 10%");
            std::vector<uint8_t> bytes(notice.size() * 4);
            std::memcpy(bytes.data(), notice.data(), bytes.size());
            WritePngRgba(std::string(argv[1]) + "/pit-notice.png", 640, 64, bytes);
            const auto flag = gt2game::FlagBoard("YELLOW FLAG", "Accident in 240 m, no overtaking");
            std::memcpy(bytes.data(), flag.data(), bytes.size());
            WritePngRgba(std::string(argv[1]) + "/flag-notice.png", 640, 64, bytes);
        }
        std::cout << "b-spec checks passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL " << e.what() << "\n";
        return 1;
    }
}

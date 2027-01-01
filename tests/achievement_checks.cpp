#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <set>
#include <string>

#include "achievements_page.h"
#include "units_page.h"
#include "gt2formats/translate.h"
#include "game/career/achievements.h"
#include "game/career/car_history.h"
#include "game/career/career_state.h"
#include "gt2export/png_writer.h"

namespace feats = gt2::career::feats;
static int failures = 0, checks = 0;
static void Check(bool ok, const std::string& what) { checks++; if (!ok) failures++, std::printf("FAILED: %s\n", what.c_str()); }

int main(int argc, char** argv) {
    const std::string out = argc > 1 ? argv[1] : ".";
    const auto store = std::filesystem::path(out) / "achievements-test.txt";
    std::filesystem::remove(store);
    const auto fresh = [&] { std::filesystem::remove(store), feats::SetStore(store); };
    std::set<std::string> keys;
    int total = 0;
    for (int i = 0; i < feats::kCount; i++) keys.insert(feats::Of(i).key);
    for (int c = 0; c < feats::kCategoryCount; c++) total += feats::Total(c);
    Check(int(keys.size()) == feats::kCount && total == feats::kCount, "every key once, every one in a category");
    auto car = std::make_unique<gt2::career::GarageCar>();
    car->config.word7E = 7, car->carId = 1;
    feats::Result r;
    r.race.seen = true, r.race.cars = 6, r.rivals = {200, 210, 220, 320, 230}, r.power = 150, r.race.startPlace = 6, r.race.topKmh = 180;
    fresh();
    r.place = 2, feats::AfterRace(r, *car);
    Check(feats::Unlocked() == 0, "second place wins nothing");
    r.own = false, r.place = 1, feats::AfterRace(r, *car);
    Check(feats::Unlocked() == 0, "his driver won, not he");
    r.own = true, r.diesel = true, r.race.close = true, feats::AfterRace(r, *car);
    for (int id : {feats::kFirstBlood, feats::kPhotoFinish, feats::kLastToFirst, feats::kUnderdog, feats::kSleeper}) Check(feats::Has(id), feats::Of(id).name);
    Check(feats::Unlocked() == 5, "and no more");
    Check(feats::Take() == feats::kFirstBlood && feats::Take().has_value(), "announced in order");
    feats::SetStore(store);
    Check(feats::Unlocked() == 5 && !feats::Take(), "kept, and not announced again");
    r.place = 6;
    for (int i = 0; i < 9; i++) feats::AfterRace(r, *car);
    Check(!feats::Has(feats::kParticipation) && feats::Progress(feats::kParticipation) == 9, "nine times last");
    feats::SetStore(store), feats::AfterRace(r, *car);
    Check(feats::Has(feats::kParticipation), "ten times last, over a restart");
    fresh();
    for (int i = 0; i < 19; i++) feats::AfterPull(400, 210, false);
    Check(feats::Has(feats::kBaseline) && !feats::Has(feats::kDoubleUp) && !feats::Has(feats::kOneMorePull), "19 pulls");
    r.place = 3, feats::AfterRace(r, *car), feats::AfterPull(501, 210, true);
    Check(!feats::Has(feats::kOneMorePull) && feats::Has(feats::k500Club) && feats::Has(feats::kDoubleUp) && feats::Has(feats::kDoItYourself), "a race breaks the row");
    for (int i = 0; i < 19; i++) feats::AfterPull(400, 210, false);
    Check(feats::Has(feats::kOneMorePull), "20 in a row");
    fresh();
    feats::AfterPurchase(*car, false, true, true, true), feats::AfterPurchase(*car, false, true, false, false), feats::AfterPurchase(*car, false, false, false, false);
    feats::AfterPurchase(*car, false, true, false, false), feats::AfterPurchase(*car, false, true, false, false);
    Check(feats::Has(feats::kTrustMe) && feats::Has(feats::kHardBargain) && !feats::Has(feats::kSellerNice), "an honest one between them");
    feats::AfterPurchase(*car, true, true, false, false);
    Check(feats::Has(feats::kSellerNice), "three in a row");
    r = {}, r.race.seen = true, r.race.cars = 6, r.place = 4, r.race.broke = true, r.race.limp = true, r.race.lamp = true, r.race.km = 60, r.race.topKmh = 99, r.race.fuelled = true;
    feats::AfterRace(r, *car);
    for (int id : {feats::kRanWhenParked, feats::kLimpHome, feats::kSundayDriver, feats::kLongHaul}) Check(feats::Has(id), feats::Of(id).name);
    Check(!feats::Has(feats::kCheckEngine), "60 km with the lamp"), feats::AfterRace(r, *car), Check(feats::Has(feats::kCheckEngine), "120 km with the lamp");
    r.place = 1, r.bald = r.backyard = r.carburettor = r.wornOutAggressive = true, feats::AfterRace(r, *car);
    for (int id : {feats::kBald, feats::kBudgetBoost, feats::kCarbLife, feats::kMoneyShift, feats::kBarnFind}) Check(feats::Has(id), feats::Of(id).name);
    feats::Spent(*car, 1500, true), Check(!feats::Has(feats::kAllShow), "a set of cheap rims");
    feats::Spent(*car, 3000, false), feats::Spent(*car, 1000, true), Check(!feats::Has(feats::kAllShow), "the engine cost more");
    feats::Spent(*car, 1000, true), Check(feats::Has(feats::kAllShow), "looks cost more");
    auto state = std::make_unique<gt2::career::CareerState>();
    state->garage.count = 4;
    for (auto& t : state->licences[5]) t.passed = 1;
    feats::Garage(*state, {"BMW", "BMW", "Audi", "Toyota"}, 3);
    Check(feats::Progress(feats::kPetrolhead) == 4 && feats::Progress(feats::kEuroTrip) == 2 && feats::Progress(feats::kLicensed) == 1 && !feats::Has(feats::kBigTurbo), "the garage");
    const auto picture = [&](const std::string& name, const std::vector<uint32_t>& px, int w, int h) {
        gt2::WritePngRgba(out + "/" + name + ".png", w, h, {reinterpret_cast<const uint8_t*>(px.data()), px.size() * 4});
    };
    feats::Unlock(feats::kStuTuTu);
    gt2game::AchievementsPage page(459230, 12);
    for (int c = 0; c < feats::kCategoryCount; c++) picture("ach" + std::to_string(c), page.Draw(), 1280, 720), page.Category(1);
    Check(!page.Move(1), "eight cards need no scrolling"), page.Category(-1), Check(page.Move(1) && page.Move(99) && page.Top() == (feats::Total(feats::kLulz) + 1) / 2 - 4 && !page.Move(1), "the jokes scroll to their end");
    picture("ach-toast", gt2game::DrawAchievementToast(feats::kStuTuTu, feats::Unlocked()), gt2game::kToastW, gt2game::kToastH);
    for (int i = 0; i < feats::kCount; i++) if (i != feats::kCompletionist) feats::Unlock(i);
    Check(feats::Has(feats::kCompletionist) && feats::Unlocked() == feats::kCount, "all of them");
    std::ofstream(store, std::ios::app) << "done unknown 1\ndone\nat participation";
    feats::SetStore(store), Check(feats::Unlocked() == feats::kCount, "a torn line");
    picture("ach-all", page.Draw(), 1280, 720);
    std::filesystem::remove(store);
    { // the units' page, and that no unit touches what the game counts with
        gt2game::UnitsPage units({true, gt2::PowerUnits::kHp, false, false, false, false, 1});
        picture("units", units.Draw(), 1280, 720);
        units.Change(1), units.Move(1), units.Change(-1), units.Move(1);
        for (int i = 0; i < 5; i++) units.Change(1), units.Move(i < 4);
        Check(units.Choice() == gt2game::UnitsChoice{false, gt2::PowerUnits::kKw, true, true, true, true, 2}, "every row changes its own unit");
        picture("units-2", units.Draw(), 1280, 720);
        units.Move(1), Check(units.Row() == 0, "round the rows"), units.Move(-1), units.Change(1), units.Change(1), Check(units.Choice().fuel == 0, "the consumption off");
        Check(gt2::powerUnits == gt2::PowerUnits::kAuto && !gt2::pounds && !gt2::kilowatts, "drawing the page changes no unit");
        const auto with = [](gt2::PowerUnits p, bool lb) { gt2::powerUnits = p, gt2::pounds = lb, gt2::ApplyPowerUnits(); };
        with(gt2::PowerUnits::kHp, false), Check(gt2::DisplayPower(300) == 295 && gt2::WeightText(1540) == "1,540 kg" && gt2::FromHistoryPower(295) == 295, "hp and kg");
        with(gt2::PowerUnits::kPs, true), Check(gt2::DisplayPower(300) == 300 && gt2::WeightText(1540) == "3,395 lb" && std::abs(gt2::FromHistoryPower(gt2::HistoryPower(300)) - 300) <= 1, "PS and lb");
        with(gt2::PowerUnits::kKw, false), Check(gt2::DisplayPower(300) == 221 && gt2::DisplayPowerText("%dhp") == "%dkW" && std::abs(gt2::FromHistoryPower(gt2::HistoryPower(300)) - 221) <= 1, "kW");
        gt2::lang::Use(gt2::lang::Language::kPolish);
        Check(gt2::lang::Tr("Grey: factory, 221 kW") == "Szara: fabryka, 221 kW", "Polish with kW"), with(gt2::PowerUnits::kPs, false), Check(gt2::lang::Tr("Grey: factory, 300 PS") == "Szara: fabryka, 300 KM", "Polish with PS");
        Check(gt2::lang::Tr("Weight / kW") == "Masa / kW" && gt2::lang::Tr("250 kW") == "250 kW", "Polish labels");
        picture("units-pl", units.Draw(), 1280, 720);
        gt2::lang::Use(gt2::lang::Language::kEnglish), with(gt2::PowerUnits::kAuto, false);
    }
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures != 0;
}

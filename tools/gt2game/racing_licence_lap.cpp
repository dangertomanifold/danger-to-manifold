// The lap itself: the car as its rule asks for it, what the judge sees of it, and the board at the top of the display.
#include <cmath>
#include <optional>
#include <string_view>

#include "game/career/career_state.h"
#include "game/career/events.h"
#include "game/career/fuel_tank.h"
#include "game/career/garage.h"
#include "game/sim/race_sim.h"
#include "game/sim/street_physics.h"
#include "gt2formats/car_info.h"
#include "gt2formats/gtmode_tables.h"
#include "gt2formats/license_data.h"
#include "notice_board.h"
#include "page_canvas.h"
#include "race_common.h"
#include "racing_licence.h"

namespace gt2game::licence {
using namespace page;
using rl::Judge;
namespace {
constexpr int kThirdGear = 3, kWornGrip = 36, kLaunch100 = 45; // gripLoss of both axles; rpm / 100
drift::Rules DriftRules() {
    drift::Rules r;
    r.seconds = 1e9; // the lap ends it
    return r;
}
int64_t Way(const gt2::sim::RaceSim& race, size_t car, int64_t lap) {
    const auto& b = race.CarAt(car).body;
    return int64_t(b.lap) * lap + b.courseDistance;
}
} // namespace

void LoadLap(const gt2::DiscImage& disc, const gt2::GtfsVolume& vol, const gt2::CarParamTables& tables, const rl::Test& t, RaceData& rd) {
    LoadRaceTrack(disc, vol, t.track, DataOptions{}, rd);
    const auto add = [&](const char* car, size_t colour) {
        const uint32_t id = gt2::PackCarId(car);
        const auto config = CatalogueCarConfig(tables, id);
        AddCarRecord(vol, tables, id, config ? *config : StockCarConfig(tables, id), colour, rd);
    };
    add(t.car, 0);
    rd.gridSlots.assign(1, 0);
    if (t.rules & rl::kTraffic) {
        rd.gridSlots[0] = rl::kRivals;
        for (int i = 0; i < rl::kRivals; i++) add(rl::kRivalCars[i], size_t(i) % 3), rd.gridSlots.push_back(uint8_t(i));
    }
    if (t.rules & rl::kLaunch) rd.params[0].reserved15E[16] = gt2::sim::kStartMark, rd.params[0].reserved15E[17] = kLaunch100;
}

Lap::Lap(const rl::Test& test, int32_t courseLength, bool dirt) : judge(test.rules, test.amount), slides(DriftRules()), test_(&test), loose_(dirt), length_(courseLength) {
    if (dirt) judge.Loose();
}

void Lap::Before(gt2::sim::RaceSim& race, gt2::sim::PadRecord& pad) {
    auto& b = race.CarAt(0).body;
    if (test_->rules & rl::kWorn && !fitted_) race.SetChassis(0, {.front = kWornGrip, .rear = kWornGrip});
    fitted_ = true;
    if (test_->rules & rl::kNoAbs) // the pedal goes straight to the brakes
        for (int axle = 0; axle < 2; axle++) b.absSlipGain[axle] = 0, b.brakeLoadFactor[axle] = 0x7FFF;
    if (test_->rules & rl::kThird) {
        pad.shift = 0, b.transmissionMode = 1;
        if (b.gear != 0) b.gear = kThirdGear;
    }
    if (test_->rules & rl::kFuel && judge.Fuel() <= 0 && !dry_) dry_ = true, race.CutFuel(0);
}

void Lap::After(const gt2::sim::RaceSim& race) {
    if (judge.Now() != Judge::State::kRunning) return void(after_++);
    if (race.HoldFrames() > 0) return;
    const gt2::sim::CarBody& b = race.CarAt(0).body;
    if (!started_) {
        started_ = true;
        if (test_->rules & rl::kLaunch && b.engineRpm < kLaunch100 * 100 * 3 / 4) return judge.Fail(Judge::Why::kLaunch);
    }
    ms_ = int(race.Shell().State().raceClock / 3);
    const auto& pending = race.Shell().State().results[0].pending;
    if (b.lap > lap_) {
        if (b.lap >= 2) { // over the line: its time is to the millisecond, counted from the green light
            const int now = b.lastLineTime, of = now - lapAt_;
            if (test_->rules & rl::kPair) {
                const int part = of - first_;       // from the first line of the lap on: the standing start does not count
                if (b.lap == 2) parts_[0] = part, splits_.push_back(now);
                else gap_ = part - parts_[0];
            }
            lapAt_ = now;
        }
        lap_ = b.lap, lines_ = 0;
        if (lap_ > test_->Laps()) {
            lapMs_ = b.lastLineTime;
            if (test_->rules & rl::kTraffic && Passed(race) < rl::kRivals) return judge.Fail(Judge::Why::kBehind);
            if (test_->rules & rl::kPair && std::abs(gap_) > rl::kApartLimit) return judge.Fail(Judge::Why::kApart);
            if (test_->Points()) slides.End();
            return judge.Finish(test_->Points() ? slides.Total().points : lapMs_);
        }
    }
    if (b.lap >= 1 && int(b.sector) > lines_) {
        lines_ = b.sector;
        const int at = pending.split[std::clamp(lines_ - 1, 0, 2)];
        if (lines_ == 1) first_ = at;
        if (test_->Laps() == 1) splits_.push_back(at);
        else if (lines_ <= 3 && b.lap == 1) line_[lines_ - 1] = at - first_;
        else if (lines_ <= 3 && lines_ > 1) gap_ = at - first_ - line_[lines_ - 1];
    }
    if (test_->rules & rl::kTraffic) passed_ = Passed(race);

    Judge::Sample at;
    at.kmh = std::hypot(double(b.forwardSpeed), double(b.lateralSpeed)) / 4096 * 3.6;
    at.off = !loose_ && std::all_of(std::begin(b.wheels), std::end(b.wheels), [](const auto& w) { return w.surface >= 2; });
    at.wall = (b.contactFlags & 1) != 0, at.rival = (b.contactFlags & 2) != 0;
    at.angle = std::abs(gt2::sim::street::DriftAngle(b));
    for (int i = 0; i < 4; i++) {
        const auto& w = b.wheels[i];
        const int best = b.tyres[i / 2].peakSlipRatioNeg; // negative: the wheel turns faster than the road
        if ((w.contactFlags & 0xC) && !(w.contactFlags & 1) && best < 0) at.spin = std::max(at.spin, double(w.slipRatio) / best);
        at.locked = at.locked || (w.load != 0 && b.brake > 0 && w.slipRatio > 0xC00);
    }
    at.litres = test_->rules & rl::kFuel ? gt2::career::tank::Burnt(b, false, 12.6, false, 1 / 30.0) : 0;
    at.power = std::clamp(b.throttle / 4096.0, 0.0, 1.0) * std::clamp(double(b.engineRpm) / std::max<int>(1, b.revLimitRpm), 0.0, 1.0);
    if (test_->Points()) slides.Step({at.angle, at.kmh, at.wall, at.off}, 1 / 30.0);
    judge.Step(at, 1 / 30.0);
    course_ = length_ > 0 && b.lap > 0 ? std::clamp(double(b.courseDistance) / length_, 0.0, 1.0) : 0;
}

int Lap::Passed(const gt2::sim::RaceSim& race) const {
    int n = 0;
    const int64_t mine = Way(race, 0, length_);
    for (size_t i = 1; i < race.CarCount(); i++) n += Way(race, i, length_) < mine;
    return n;
}

std::string Lap::BoardKey() const {
    return Format("%d %d %d %d %d %d %d %d %d %d", ms_ / 1000, int(judge.Now()), int(judge.Spin() * 50), int(judge.Locked() * 10), int(judge.Clean()), int(judge.Fuel() * 100), int(judge.Heat()), passed_, gap_, int(course_ * 90)) +
           (test_->Points() ? Format(" %d %d %d %d", slides.Points() / 10, slides.Times(), slides.Total().points, int(slides.Last())) : std::string());
}

std::vector<uint32_t> Lap::Board() const {
    constexpr int w = gt2view::Hud::kBannerW, h = gt2view::Hud::kBannerH;
    const auto& f = font::kSmall;
    Canvas c;
    const auto clock = [](int ms) { return Format("%d:%02d.%03d", ms / 60000, ms / 1000 % 60, ms % 1000); };
    const bool done = judge.Now() == Judge::State::kDone, points = test_->Points();
    const auto& target = test_->times;
    if (points) {
        const int have = done ? judge.Time() : slides.Total().points;
        const int next = have >= target[1] ? 0 : have >= target[2] ? 1 : 2; // the medal still to be had
        c.Text(f, 24, 5, "POINTS", kDim), c.Text(f, 24, 34, Thousands(have), kText);
        c.Text(f, w - 24, 5, MedalName(3 - next), Mix(MedalColour(3 - next), Grey(255), .35), 2), c.Text(f, w - 24, 34, Thousands(target[size_t(next)]), kText, 2);
    } else {
        const int now = done ? judge.Time() : ms_;
        const int still = now <= target[0] ? 0 : now <= target[1] ? 1 : now <= target[2] ? 2 : 3; // the medal that can still be had
        c.Text(f, 24, 5, test_->Laps() > 1 ? Format("LAP %d / %d", std::clamp(lap_, 1, 2), 2) : "LAP", kDim), c.Text(f, 24, 34, done ? clock(now) : Format("%d:%02d", now / 60000, now / 1000 % 60), kText);
        c.Text(f, w - 24, 5, still < 3 ? MedalName(3 - still) : "TOO SLOW", still < 3 ? Mix(MedalColour(3 - still), Grey(255), .35) : kBad, 2);
        c.Text(f, w - 24, 34, clock(target[size_t(std::min(still, 2))]), kText, 2);
    }
    std::string first = test_->chip, second = test_->name;
    uint32_t colour = kMain;
    double bar = -1, mark = -1; // 0..1
    uint32_t paint = kWarn;
    const auto warn = [&](const char* what, double part) { first = what, second.clear(), colour = kWarn, bar = std::min(1.0, part), paint = part > .6 ? kBad : kWarn; };
    if (done) first = MedalName(rl::MedalFor(*test_, judge.Time())), second = judge.Clean() ? "Clean lap" : "", colour = kGood;
    else if (judge.Now() == Judge::State::kOver) first = rl::Verdict(judge.Reason()), second = "The lap is over", colour = kBad;
    else if (judge.Locked() > .1) warn("WHEEL LOCKED", judge.Locked());
    else if (test_->rules & rl::kFuel) { // the mark: where the needle should be
        first = judge.Fuel() > 0 ? Format("%.2f l", judge.Fuel()) : "TANK EMPTY", second.clear(), bar = judge.Fuel() / test_->amount, mark = 1 - course_;
        paint = bar < mark - .04 ? kBad : bar < mark ? kWarn : kGood, colour = kText;
    } else if (test_->rules & rl::kNoSpin) { // what is left of the tyres
        bar = std::max(0.0, 1 - judge.Spin()), paint = bar < .25 ? kBad : bar < .5 ? kWarn : kGood;
        first = Format("Tyres %d%%", int(std::lround(bar * 100))), second.clear(), colour = kText;
    } else if (test_->rules & rl::kCool) {
        const double part = (judge.Heat() - Judge::kCold) / (Judge::kHottest - Judge::kCold);
        first = Format("%.0f / %.0f %s", gt2::HeatShown(judge.Heat()), gt2::HeatShown(Judge::kHottest), gt2::HeatWord()), second.clear(), bar = std::clamp(part, 0.0, 1.0), paint = part > .9 ? kBad : part > .75 ? kWarn : kGood, colour = kText;
    } else if (test_->rules & rl::kTraffic) {
        first = Format("%d / %d", passed_, rl::kRivals), second = "Passed", colour = passed_ == rl::kRivals ? kGood : kMain;
    } else if (test_->rules & rl::kPair && lap_ >= 2) {
        first = Format("%c%d.%03d", gap_ > 0 ? '+' : '-', std::abs(gap_) / 1000, std::abs(gap_) % 1000), second = "Against lap 1", colour = std::abs(gap_) > rl::kApartLimit ? kBad : kGood;
    } else if (points) {
        using News = drift::Judge::News;
        if (slides.Sliding()) first = Thousands(slides.Points()) + "  x" + std::to_string(slides.Times()), second = Format("%.0f degrees", slides.Angle());
        else if (const News news = slides.Last(); news == News::kBanked) first = "+" + Thousands(slides.LastPoints()), second.clear(), colour = kGood;
        else if (news != News::kNone) first = news == News::kSpin ? "SPUN" : news == News::kWall ? "HIT THE WALL" : "OFF THE ROAD", second = Thousands(slides.LastPoints()) + " points lost", colour = kBad;
    }
    if (bar >= 0) {
        c.Box(w / 2 - 90, 42, 180, 10, Grey(50)), c.Box(w / 2 - 90, 42, int(180 * bar), 10, paint);
        if (mark >= 0) c.Box(w / 2 - 91 + int(180 * mark), 38, 3, 18, Grey(255));
    }
    c.Text(f, w / 2, second.empty() && bar < 0 ? (h - f.height) / 2 : 5, first, colour, 1);
    if (!second.empty()) c.Text(f, w / 2, 34, second, kText, 1);
    return BannerPixels(c);
}

namespace {
// As the disc does it: the row of the licence's first test names the car.
std::optional<gt2::career::GarageCar> PrizeCarOf(const gt2::GtfsVolume& vol, const gt2::career::CareerData& data, int grade, uint32_t seed) {
    using namespace gt2;
    const LicenseData tests = LicenseData::Load(vol);
    const LicenseTest first = tests.Test(LicenseTestName(std::string(rl::GradeOf(grade).mark) + "-1"));
    career::PrizeBlock prizes{};
    const auto sheet = std::make_unique<career::TuneSheet>();
    std::vector<uint8_t> scratch(0x400, 0);
    career::PreparePrizes(prizes, ParseRaceEvent(first.bytes, tests.Names(), first.row), seed, data, *sheet, career::BuildScratch{scratch.data()});
    if (prizes.prizeCarCount == 0) return {};
    return prizes.prizeCars[0];
}
} // namespace

std::string WinPrizeCar(const gt2::GtfsVolume& vol, gt2::career::CareerState& s, const gt2::career::CareerData& data, int grade, uint32_t seed) {
    if (!rl::PrizeDue(s, grade)) return {};
    const auto car = PrizeCarOf(vol, data, grade, seed);
    if (!car || gt2::career::AddPreparedCar(s.garage, *car) == 0) return {};
    rl::PrizeGiven(s, grade);
    const gt2::CarInfoRecord* info = data.cars.Find(car->modelId);
    return info ? info->Shown() : gt2::UnpackCarId(car->modelId);
}

PrizeCars MissingPrizeCars(const gt2::GtfsVolume& vol, gt2::career::CareerState& s, const gt2::career::CareerData& data, uint32_t seed) {
    PrizeCars cars;
    for (int grade = 0; grade < rl::kGrades; grade++) {
        const auto car = PrizeCarOf(vol, data, grade, seed);
        if (!car) continue;
        bool owned = false;
        for (int i = 0; i < s.garage.count && !owned; i++) owned = gt2::career::GarageCarAt(s.garage, i).carId == car->carId;
        if (owned) continue;
        if (gt2::career::AddPreparedCar(s.garage, *car)) cars.added++;
        else cars.left++;
    }
    return cars;
}
} // namespace gt2game::licence

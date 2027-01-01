#include <array>
#include <string_view>

#include "game/sim/race_sim.h"
#include "gt2formats/png_reader.h"
#include "gt2formats/units.h"
#include "licence_card.h"
#include "notice_board.h"
#include "page_canvas.h"
#include "racing_licence.h"

namespace gt2game::licence {
using namespace page;
namespace {
#include "racing_licence_art.inc"

struct Art { int w = 0, h = 0; std::vector<uint8_t> rgba; };
Art Unpack(std::string_view text) {
    std::vector<uint8_t> bytes;
    uint32_t bits = 0;
    int n = 0;
    for (const char c : text) {
        const int v = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1;
        if (v < 0) break;
        bits = bits << 6 | uint32_t(v), n += 6;
        if (n >= 8) n -= 8, bytes.push_back(uint8_t(bits >> n));
    }
    auto png = gt2::DecodePng(bytes);
    return {int(png.width), int(png.height), std::move(png.rgba)};
}
void Put(Canvas& c, const Art& a, int x, int y) {
    for (int j = 0; j < a.h; j++)
        for (int i = 0; i < a.w; i++) {
            const uint8_t* p = &a.rgba[(size_t(j) * size_t(a.w) + size_t(i)) * 4];
            c.Blend(x + i, y + j, Rgb(p[0], p[1], p[2]), p[3] / 255.0);
        }
}
void Ground(Canvas& c, double cx, double cy) { // a blue light on black under a fine grid, as the licence pages
    for (int y = 0; y < Canvas::H; y++)
        for (int x = 0; x < Canvas::W; x++) {
            const double light = std::max(0.0, 1 - std::hypot((x - cx) / 620, (y - cy) / 380));
            uint32_t p = Mix(kBack, kMain, light * light * .26);
            if (x % 20 == 0 || y % 20 == 0) p = Mix(p, Grey(255), (x % 20 < 3 || x % 20 > 17) && (y % 20 < 3 || y % 20 > 17) ? .11 : .035);
            c.px[size_t(y) * Canvas::W + size_t(x)] = p;
        }
}
constexpr uint32_t kFaint = Rgb(147, 160, 180), kLit = Rgb(18, 48, 92), kField = Rgb(12, 14, 20);
constexpr uint32_t kMedals[4] = {Grey(0), Rgb(168, 92, 36), Rgb(168, 176, 188), Rgb(230, 170, 10)};
constexpr const char* kMedalNames[4] = {"NO MEDAL", "BRONZE", "SILVER", "GOLD"};

void Field(Canvas& c, int x, int y, int w, int h, bool on = false) {
    c.Round(x, y, w, h, 10, on ? kLit : kField), c.Round(x, y, w, h, 10, on ? kMain : Grey(58), on ? 3 : 1.5);
    if (on) c.cursor[0] = x + w - 12, c.cursor[1] = y + h / 2 + 6;
}
void Dot(Canvas& c, int cx, int cy, int medal) {
    c.Arc(cx, cy, 0, 8, -181, 181, kMedals[medal]), c.Arc(cx, cy, 6.6, 8.4, -181, 181, medal ? Mix(kMedals[medal], Grey(255), .5) : Grey(108));
}
void Medal(Canvas& c, int medal, int cx, int cy, double scale) { if (medal) licence_art::Medal(c, medal + 1, cx, cy, scale); }
int Chip(Canvas& c, int x, int y, std::string_view text, bool strong) {
    const uint32_t colour = strong ? kTag : kMain;
    const int w = Canvas::Width(font::kSmall, text) + 34;
    c.Round(x, y, w, 36, 18, Mix(kBack, colour, .24)), c.Round(x, y, w, 36, 18, colour, 2);
    c.Text(font::kSmall, x + 17, y + 5, text, Grey(255));
    return w;
}
std::string Fit(const font::Font& f, std::string s, int width) {
    while (!s.empty() && Canvas::Width(f, s) > width) s.pop_back();
    return s;
}
std::string Clock(int ms) { return Format("%d:%02d.%03d", ms / 60000, ms / 1000 % 60, ms % 1000); }
std::string Seconds(int ms) { return ms >= 60000 ? Clock(ms) : Format("%d.%03d", ms / 1000, ms % 1000); }
std::string Gap(int ms) { return Format("%c%d.%03d", ms > 0 ? '+' : '-', std::abs(ms) / 1000, std::abs(ms) % 1000); }
std::string Label(const rl::Test& t) { return std::string(rl::GradeOf(t.grade).mark) + "-" + std::to_string(t.number + 1) + "  " + t.name; }
std::vector<std::string> RulesOf(const rl::Test& t) {
    std::vector<std::string> out;
    if (t.rules & rl::kStayOn) out.push_back("Stay on track");
    if (t.rules & rl::kNoContact) out.push_back("No contact");
    if (t.rules & rl::kNoSpin) out.push_back("No wheelspin");
    if (t.rules & rl::kManual) out.push_back("Manual gearbox");
    return out;
}
void Button(Canvas& c, int x, int y, int w, std::string_view text, bool on, bool off = false) {
    c.Round(x, y, w, 50, 8, on ? kMain : Rgb(50, 53, 60)), c.Round(x, y, w, 50, 8, on ? Mix(kMain, Grey(255), .6) : Grey(86), 1.5);
    c.Text(font::kSmall, x + w / 2, y + 12, text, off ? Grey(120) : on ? Rgb(6, 12, 24) : kText, 1);
    if (on) c.cursor[0] = x + w - 20, c.cursor[1] = y + 28;
}
void Of(Canvas& c, const rl::Test& t) { // which test, under the head at the right
    c.Text(font::kMedium, 1240, 66, Label(t), Grey(255), 2);
    c.Text(font::kSmall, 1240, 106, std::string(t.course) + ", one lap", kDim, 2);
}
} // namespace

std::vector<uint32_t> Draw(const Centre& s) {
    static const Art card = Unpack(kCardPicture), valid = Unpack(kValidPicture);
    const auto &small = font::kSmall, &medium = font::kMedium;
    Canvas c;
    Ground(c, 330, 280);
    Header(c, "Racing Licence", "", s.money);

    constexpr int kX = 40, kY = 86;
    Put(c, card, kX, kY);
    const auto field = [&](int x, int y, std::string_view name, const std::string& value, int width) {
        c.Text(small, kX + x, kY + y, name, kFaint), c.Text(medium, kX + x, kY + y + 22, Fit(medium, value, width), Grey(255));
    };
    field(198, 72, "DRIVER", s.driver, 200);
    field(198, 140, "GRADE", s.grade < 0 ? "LEARNER" : Capitals(rl::GradeOf(s.grade).name), 220);
    field(198, 208, "LICENCE No.", s.number, 190);
    field(426, 140, "DAY", s.issued, 130), field(426, 208, "RACES / WINS", std::to_string(s.races) + " / " + std::to_string(s.wins), 130);
    if (s.grade >= 0) Put(c, valid, kX + 396, kY + 62);
    for (int i = 0; i < 3; i++) Medal(c, 3 - i, kX + 46 + i * 86, kY + 322, .95), c.Text(medium, kX + 74 + i * 86, kY + 302, std::to_string(s.medals[i]), Grey(255));
    c.Text(small, kX + 540, kY + 290, "CLEAN LAPS", kFaint, 2), c.Text(medium, kX + 540, kY + 314, std::to_string(s.clean), Grey(255), 2);

    constexpr int kNextY = 466;
    c.Round(kX, kNextY, 566, 176, 10, kField), c.Round(kX, kNextY, 566, 176, 10, kMain, 1.5);
    c.Text(small, kX + 22, kNextY + 16, "NEXT TEST", kMain);
    c.Text(medium, kX + 22, kNextY + 48, s.next, Grey(255));
    c.Text(small, kX + 22, kNextY + 94, s.nextInfo, kDim);
    c.Text(small, kX + 22, kNextY + 132, "One lap, one rule. Break it and the lap is over.", kFaint);

    for (int i = 0; i <= rl::kGrades; i++) {
        const int x = 640, y = 86 + i * 80, w = 600, h = 72;
        const bool on = i == s.selected;
        Field(c, x, y, w, h, on);
        if (i == rl::kGrades) {
            c.Text(medium, x + 24, y + 6, "Classic Tests", Grey(255)), c.Text(small, x + 24, y + 42, "The original sixty", kDim);
            break;
        }
        const auto& r = s.rows[i];
        const auto& g = rl::GradeOf(i);
        const uint32_t ink = r.open ? Grey(255) : Grey(124);
        c.Text(medium, x + 48, y + 15, g.mark, r.open ? kMain : Grey(96), 1);
        c.Text(medium, x + 96, y + (r.ready ? 2 : 14), g.name, ink);
        if (r.ready) for (int t = 0; t < rl::kTests; t++) Dot(c, x + 106 + t * 26, y + 54, r.medals[t]);
        const int right = x + w - 34;
        if (r.held) c.Text(medium, right, y + 15, "HELD", kGood, 2);
        else if (!r.open) c.Text(medium, right, y + 15, "LOCKED", Grey(96), 2);
        else if (r.ready) c.Text(medium, right, y + 15, Format("%d / 5", int(std::count_if(std::begin(r.medals), std::end(r.medals), [](int m) { return m > 0; }))), Grey(255), 2);
        else c.Text(small, right, y + 22, Format("Classic tests, %d / 10", r.classic), kDim, 2);
    }
    Footer(c, "{U}Choose     {A}Select     {X}Back");
    return std::move(c.px);
}

std::vector<uint32_t> Draw(const Tests& s) {
    const auto &small = font::kSmall, &medium = font::kMedium;
    const auto& g = rl::GradeOf(s.grade);
    Canvas c;
    Ground(c, 180, 260);
    Header(c, "Racing Licence", g.name, s.money);
    c.Round(40, 96, 250, 170, 18, Rgb(16, 22, 34)), c.Round(40, 96, 250, 170, 18, kMain, 3);
    c.Arc(165, 226, 88, 104, -90, 90, Rgb(34, 52, 82));
    int done = 0;
    for (const auto& m : s.marks) done += m.medal > 0;
    if (done) c.Arc(165, 226, 88, 104, -90, -90 + 36 * done, kMain); // as far as the grade has come
    c.Text(font::kLarge, 165, 166, g.mark, Grey(255), 1);
    c.Text(medium, 40, 286, g.name, Grey(255)), c.Text(small, 40, 330, g.theme, kDim);
    c.Text(small, 40, 390, "5 laps, one rule each.", kText), c.Text(small, 40, 422, "Break it and", kText), c.Text(small, 40, 454, "the lap is over.", kText);
    c.Text(small, 40, 510, s.held ? "HELD" : Format("%d of 5 done", done), s.held ? kGood : kMain);
    for (int i = 0; i < rl::kTests; i++) {
        const rl::Test* t = rl::TestOf(s.grade, i);
        if (!t) continue;
        const int x = 330, y = 96 + i * 110, w = 910;
        const bool on = i == s.selected;
        Field(c, x, y, w, 100, on);
        c.Text(font::kLarge, x + 40, y + 18, std::to_string(i + 1), kMain, 1);
        if (s.marks[i].medal) Medal(c, s.marks[i].medal, x + 104, y + 50, 1.15);
        else Dot(c, x + 104, y + 50, 0);
        c.Text(medium, x + 146, y + 10, t->name, Grey(255)), c.Text(small, x + 146, y + 58, t->course, kDim);
        c.Text(small, x + 480, y + 18, t->kind, kDim);
        if (s.marks[i].best > 0) c.Text(small, x + 480, y + 58, Clock(s.marks[i].best), kText);
        Chip(c, x + 660, y + 32, t->chip, i == rl::kTests - 1);
    }
    Footer(c, "{U}Choose     {A}Select     {X}Back");
    return std::move(c.px);
}

std::vector<uint32_t> Draw(const Before& s) {
    const auto &small = font::kSmall, &medium = font::kMedium;
    const rl::Test& t = *s.test;
    Canvas c;
    Ground(c, 330, 320);
    Header(c, "Racing Licence", rl::GradeOf(t.grade).name, -1);
    Of(c, t);
    Field(c, 40, 146, 566, 424);
    if (s.course.line.empty()) c.Text(small, 323, 340, "The map of the course is not there.", kDim, 1);
    else DrawCourse(c, s.course, 84, 182, 478, 330);
    if (s.course.lapKm > 0) c.Text(small, 62, 532, Format("%.2f km", s.course.lapKm), kFaint);
    if (s.mark.best > 0) c.Text(small, 584, 532, "Your best  " + Clock(s.mark.best), kText, 2);

    constexpr int x = 626, w = 614;
    Field(c, x, 146, w, 118);
    c.Text(small, x + 20, 156, "CAR", kFaint);
    c.Text(medium, x + 20, 182, Fit(medium, s.car, w - 40), Grey(255));
    constexpr const char* kDrives[] = {"FR", "FF", "4WD", "MR", "RR"};
    c.Text(small, x + 20, 226, Format("%s, ", s.drive >= 0 && s.drive < 5 ? kDrives[s.drive] : "") + Format(gt2::DisplayPowerText("%d hp").c_str(), gt2::DisplayPower(s.power)) + Format(", %d kg", s.kg), kDim);
    c.Text(small, x + w - 20, 226, "Standing start", kDim, 2);
    Field(c, x, 276, w, 148);
    c.Text(small, x + 20, 286, "RULES", kFaint);
    int at = x + 20;
    for (const auto& rule : RulesOf(t)) at += Chip(c, at, 320, rule, false) + 12;
    c.Text(small, x + 20, 378, t.what, kText);
    Field(c, x, 436, w, 134);
    c.Text(small, x + 20, 446, "TARGET TIMES", kFaint);
    for (int i = 0; i < 3; i++) Medal(c, 3 - i, x + 38 + i * 198, 520, 1), c.Text(medium, x + 68 + i * 198, 500, Clock(t.times[size_t(i)]), Grey(255));

    Button(c, 40, 588, 386, "Start", s.selected == 0);
    Button(c, 446, 588, 388, t.rules & rl::kManual ? "Gearbox:  Manual only" : s.manual ? "Gearbox:  Manual" : "Gearbox:  Automatic", s.selected == 1, (t.rules & rl::kManual) != 0);
    Button(c, 854, 588, 386, "Back", s.selected == 2);
    Footer(c, s.trouble.empty() ? "{S}Choose     {A}Select     {X}Back" : s.trouble);
    return std::move(c.px);
}

std::vector<uint32_t> Draw(const After& s) {
    static const Art clean = Unpack(kCleanPicture), over = Unpack(kOverPicture);
    const auto &small = font::kSmall, &medium = font::kMedium;
    const rl::Test& t = *s.test;
    const bool finished = s.why == rl::Judge::Why::kNone;
    Canvas c;
    Ground(c, 300, 320);
    Header(c, "Racing Licence", rl::GradeOf(t.grade).name, -1);
    Of(c, t);

    Field(c, 40, 146, 374, 424);
    if (finished) {
        if (s.kept.medal) Medal(c, s.kept.medal, 108, 226, 2.2);
        else Dot(c, 108, 226, 0);
        c.Text(small, 176, 176, kMedalNames[s.kept.medal], s.kept.medal ? Mix(kMedals[s.kept.medal], Grey(255), .5) : kDim);
        c.Text(font::kLarge, 172, 204, Clock(s.ms), Grey(255));
        c.Text(small, 176, 270, s.kept.won ? "" : s.kept.better ? "New medal" : s.kept.quicker ? "Your best lap" : "Your best  " + Clock(s.best), s.kept.better || s.kept.quicker ? kGood : kDim);
    } else {
        Put(c, over, 77, 160);
        c.Text(small, 227, 274, rl::Verdict(s.why), kBad, 1);
    }
    c.Box(60, 318, 334, 1, Grey(70));
    for (int i = 0; i < 3; i++) {
        const int y = 340 + i * 72, gap = s.ms - t.times[size_t(i)];
        Medal(c, 3 - i, 80, y + 20, .9), c.Text(medium, 108, y, Clock(t.times[size_t(i)]), kText);
        if (finished) c.Text(small, 394, y + 7, Gap(gap), gap > 0 ? kBad : kGood, 2);
    }

    constexpr int x = 434, w = 806;
    Field(c, x, 146, w, 176);
    c.Text(small, x + 20, 156, "SECTORS", kFaint), c.Text(small, x + w - 20, 156, s.gaps.empty() ? "" : "against the gold lap", kFaint, 2);
    if (s.sectors.empty()) c.Text(small, x + 20, 224, "None finished", kDim);
    const int n = std::max(1, int(s.sectors.size())), wide = (w - 40 - 12 * (n - 1)) / std::max(3, n);
    for (int i = 0; i < int(s.sectors.size()); i++) {
        const int left = x + 20 + i * (wide + 12);
        const bool known = i < int(s.gaps.size()), slow = known && s.gaps[size_t(i)] > 0;
        const uint32_t colour = !known ? Grey(130) : slow ? kBad : kGood;
        c.Round(left, 192, wide, 114, 8, Mix(kField, colour, .13)), c.Round(left, 192, wide, 114, 8, colour, slow ? 3 : 1.5);
        c.Text(small, left + 16, 202, Format("Sector %d", i + 1), kText), c.Text(medium, left + 16, 250, Seconds(s.sectors[size_t(i)]), Grey(255));
        if (known) c.Text(small, left + wide - 14, 258, Gap(s.gaps[size_t(i)]), colour, 2);
    }
    Field(c, x, 334, w, 124);
    c.Text(small, x + 20, 344, "RULES", kFaint);
    int at = x + 20;
    const auto rules = RulesOf(t);
    for (const auto& rule : rules) {
        const unsigned bit = rule == "Stay on track" ? rl::kStayOn : rule == "No contact" ? rl::kNoContact : rule == "No wheelspin" ? rl::kNoSpin : rl::kManual;
        const bool broken = (s.why == rl::Judge::Why::kOff && bit == rl::kStayOn) || (s.why == rl::Judge::Why::kContact && bit == rl::kNoContact) || (s.why == rl::Judge::Why::kSpin && bit == rl::kNoSpin);
        c.Arc(at + 15, 412, 0, 15, -181, 181, broken ? kTag : finished ? Rgb(47, 174, 60) : Grey(84));
        if (broken) c.Line(at + 9, 406, at + 21, 418, Grey(255), 3), c.Line(at + 9, 418, at + 21, 406, Grey(255), 3);
        else if (finished) c.Line(at + 8, 412, at + 13, 418, Grey(255), 3), c.Line(at + 13, 418, at + 23, 405, Grey(255), 3);
        c.Text(small, at + 38, 399, rule, kText);
        at += 38 + Canvas::Width(small, rule) + 28;
    }
    if (finished && s.clean) Put(c, clean, x + w - 288, rules.size() > 2 ? 322 : 334);
    Field(c, x, 470, w, 100);
    c.Box(x, 480, 5, 80, kTag);
    c.Text(small, x + 24, 482, s.kept.won ? "LICENCE EARNED" : "INSTRUCTOR", s.kept.won ? kGood : Rgb(255, 106, 92));
    c.Text(medium, x + 24, 514, Fit(medium, s.kept.won ? std::string(rl::GradeOf(t.grade).name) + " is yours. Drive carefully." : s.comment, w - 50), kText);

    Button(c, 40, 588, 386, "Try Again", s.selected == 0);
    Button(c, 446, 588, 388, "Next Test", s.selected == 1, !s.hasNext);
    Button(c, 854, 588, 386, "Back", s.selected == 2);
    Footer(c, "{S}Choose     {A}Select     {X}Back");
    return std::move(c.px);
}

void SetSectors(After& s, const std::vector<int>& splits) {
    s.sectors.clear(), s.gaps.clear();
    std::vector<int> ends = splits;
    if (s.ms > 0) ends.push_back(s.ms);
    std::vector<int> gold;
    for (int at : s.test->splits) if (at > 0) gold.push_back(at);
    gold.push_back(s.test->times[0]);
    const bool known = s.ms > 0 ? gold.size() == ends.size() : gold.size() > ends.size();
    for (size_t i = 0; i < ends.size(); i++) {
        s.sectors.push_back(ends[i] - (i ? ends[i - 1] : 0));
        if (known) s.gaps.push_back(s.sectors.back() - (gold[i] - (i ? gold[i - 1] : 0)));
    }
}

void Lap::After(const gt2::sim::RaceSim& race) {
    if (judge.Now() != rl::Judge::State::kRunning) return void(after_++);
    if (race.HoldFrames() > 0) return;
    const gt2::sim::CarBody& b = race.CarAt(0).body;
    ms_ = int(race.Shell().State().raceClock / 3);
    if (b.lap >= 2) { // over the line: its time is to the millisecond, counted from the green light
        judge.Finish(b.lastLineTime);
        return;
    }
    if (b.lap == 1 && int(b.sector) > lines_) lines_ = b.sector, splits_.push_back(race.Shell().State().results[0].pending.split[std::clamp(int(b.sector) - 1, 0, 2)]);
    rl::Judge::Sample at;
    at.kmh = std::hypot(double(b.forwardSpeed), double(b.lateralSpeed)) / 4096 * 3.6;
    at.off = std::all_of(std::begin(b.wheels), std::end(b.wheels), [](const auto& w) { return w.surface >= 2; });
    at.wall = (b.contactFlags & 1) != 0;
    for (int i = 0; i < 4; i++) {
        const auto& w = b.wheels[i];
        const int best = b.tyres[i / 2].peakSlipRatioNeg; // negative: the wheel turns faster than the road
        if ((w.contactFlags & 0xC) && !(w.contactFlags & 1) && best < 0) at.spin = std::max(at.spin, double(w.slipRatio) / best);
    }
    judge.Step(at, 1 / 30.0);
}

std::string Lap::BoardKey() const {
    return Format("%d %d %d %d", ms_ / 1000, int(judge.Now()), int(judge.Spin() * 10), int(judge.Clean()));
}
std::vector<uint32_t> Lap::Board() const {
    constexpr int w = gt2view::Hud::kBannerW, h = gt2view::Hud::kBannerH;
    const auto& f = font::kSmall;
    Canvas c;
    const bool done = judge.Now() == rl::Judge::State::kDone;
    const int now = done ? judge.Time() : ms_;
    const int still = now <= test_->times[0] ? 0 : now <= test_->times[1] ? 1 : now <= test_->times[2] ? 2 : 3; // the medal that can still be had
    c.Text(f, 16, 5, "LAP", kDim), c.Text(f, 16, 34, done ? Clock(now) : Format("%d:%02d", now / 60000, now / 1000 % 60), kText);
    c.Text(f, w - 16, 5, still < 3 ? kMedalNames[3 - still] : "TOO SLOW", still < 3 ? Mix(kMedals[3 - still], Grey(255), .35) : kBad, 2);
    c.Text(f, w - 16, 34, Clock(test_->times[size_t(std::min(still, 2))]), kText, 2);
    std::string first = test_->chip, second = test_->name;
    uint32_t colour = kMain;
    if (done) first = kMedalNames[rl::MedalFor(*test_, now)], second = judge.Clean() ? "Clean lap" : "", colour = kGood;
    else if (judge.Now() == rl::Judge::State::kOver) first = rl::Verdict(judge.Reason()), second = "The lap is over", colour = kBad;
    else if (judge.Spin() > .1) {
        first = "WHEELSPIN", second.clear(), colour = kWarn;
        c.Box(w / 2 - 90, 42, 180, 10, Grey(50)), c.Box(w / 2 - 90, 42, int(180 * std::min(1.0, judge.Spin())), 10, judge.Spin() > .6 ? kBad : kWarn);
    }
    c.Text(f, w / 2, second.empty() && judge.Spin() <= .1 ? (h - f.height) / 2 : 5, first, colour, 1);
    if (!second.empty()) c.Text(f, w / 2, 34, second, kText, 1);
    return BannerPixels(c);
}
} // namespace gt2game::licence

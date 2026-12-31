#include "drift_contest.h"

#include <algorithm>
#include <cmath>

#include "game/sim/race_sim.h"
#include "game/sim/street_physics.h"
#include "notice_board.h"

namespace gt2game::drift {
int Judge::Times() const {
    return 1 + int(std::count_if(rules_.longer.begin(), rules_.longer.end(), [&](double s) { return chain_.seconds >= s; }));
}

void Judge::Bank() {
    const int points = int(chain_.points) * Times();
    if (points >= rules_.least) {
        total_.points += points, total_.slides++;
        total_.best = std::max(total_.best, points);
        total_.angle = std::max(total_.angle, chain_.angle), total_.longest = std::max(total_.longest, chain_.seconds), total_.sliding += chain_.seconds;
        news_ = News::kBanked, newsPoints_ = points, since_ = 0;
    }
    chain_ = {};
}

void Judge::Lose(News why) {
    const int points = int(chain_.points) * Times();
    if (points >= rules_.least) total_.lost++, news_ = why, newsPoints_ = points, since_ = 0;
    chain_ = {};
}

void Judge::Step(const Sample& at, double dt) {
    if (Done()) return;
    time_ += dt, since_ += dt;
    angle_ = std::abs(at.angle);
    if (angle_ > rules_.spinAngle) Lose(News::kSpin);
    else if (at.wall) Lose(News::kWall);
    else if (at.off) Lose(News::kOff);
    else if (angle_ >= rules_.fromAngle && at.kmh >= rules_.fromSpeed) {
        chain_.points += rules_.rate * dt * std::min(angle_, rules_.mostAngle) / rules_.fullAngle * std::min(at.kmh, rules_.mostSpeed) / rules_.fullSpeed;
        chain_.seconds += dt, chain_.gap = 0, chain_.angle = std::max(chain_.angle, angle_);
    } else if (Sliding() && (chain_.gap += dt) >= rules_.hold) {
        Bank();
    }
    if (Done()) Bank(); // a slide over the end still counts
}

void Contest::After(const gt2::sim::RaceSim& race) {
    if (race.HoldFrames() > 0) return;
    const gt2::sim::CarBody& b = race.CarAt(0).body;
    const bool off = std::all_of(std::begin(b.wheels), std::end(b.wheels), [](const auto& w) { return w.surface >= 2; });
    if (!started_) started_ = true, loose_ = off;
    kmh_ = std::hypot(double(b.forwardSpeed), double(b.lateralSpeed)) / 4096 * 3.6;
    if (judge.Done()) after_++;
    else judge.Step({gt2::sim::street::DriftAngle(b), kmh_, (b.contactFlags & 1) != 0, off && !loose_}, 1 / 30.0);
}

namespace {
std::string Points(int n) { return page::Thousands(n); }
const char* Why(Judge::News n) { return n == Judge::News::kSpin ? "SPUN" : n == Judge::News::kWall ? "HIT THE WALL" : "OFF THE ROAD"; }
} // namespace

std::string Contest::BoardKey() const { // the points in steps, so that it is not painted for every one of them
    return page::Format("%d %d %d %d %d %d %d %d", int(judge.Left()), judge.Total().points, judge.Points() / 10, judge.Times(), int(judge.Angle()) / 2, int(judge.Last()), int(started_), int(judge.Sliding()));
}

std::vector<uint32_t> Contest::Board() const {
    using namespace page;
    constexpr int w = gt2view::Hud::kBannerW, h = gt2view::Hud::kBannerH;
    const auto& f = font::kSmall;
    Canvas c;
    const int left = std::max(0, int(std::ceil(judge.Left())));
    c.Text(f, 16, 5, "TIME", kDim), c.Text(f, 16, 34, Format("%d:%02d", left / 60, left % 60), left <= 10 ? kBad : kText);
    c.Text(f, w - 16, 5, "TOTAL", kDim, 2), c.Text(f, w - 16, 34, Points(judge.Total().points), kText, 2);
    std::string first, second;
    uint32_t colour = kOrange;
    if (judge.Done()) first = "TIME UP", second = record > 0 && judge.Total().points > record ? "A new course record" : "";
    else if (judge.Sliding()) {
        first = Points(judge.Points()) + "  x" + std::to_string(judge.Times());
        second = Format("%.0f degrees", judge.Angle());
    } else if (const auto news = judge.Last(); news == Judge::News::kBanked) first = "+" + Points(judge.LastPoints()), colour = kGood;
    else if (news != Judge::News::kNone) first = Why(news), second = Points(judge.LastPoints()) + " points lost", colour = kBad;
    else first = "DRIFT CONTEST", second = record > 0 ? "Best here " + Points(record) : "Slide for points", colour = kText;
    c.Text(f, w / 2, second.empty() ? (h - f.height) / 2 : 5, first, colour, 1);
    c.Text(f, w / 2, 34, second, kText, 1);
    return BannerPixels(c);
}
} // namespace gt2game::drift

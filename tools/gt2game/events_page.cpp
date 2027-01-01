#include "events_page.h"

#include <algorithm>
#include <set>

#include "game/career/banger_cup.h"
#include "gt2formats/units.h"
#include "no_drift.h"
#include "page_canvas.h"

namespace gt2game {
using namespace gt2;
using namespace page;

namespace {
int Wrapped(Canvas& c, const font::Font& f, int x, int y, int width, std::string_view s, uint32_t colour) { // returns the y below
    s = gt2::lang::Tr(s);
    while (!s.empty()) {
        size_t end = s.size();
        while (end != std::string_view::npos && end > 0 && Canvas::Width(f, s.substr(0, end)) > width) end = s.rfind(' ', end - 1);
        if (end == std::string_view::npos || end == 0) end = s.size();
        c.Text(f, x, y, s.substr(0, end), colour);
        s.remove_prefix(std::min(s.size(), end + 1));
        y += f.height + 2;
    }
    return y;
}
constexpr const char* kPlaces[] = {"", "1st", "2nd", "3rd", "4th", "5th", "6th"};
} // namespace

EventsPage::EventsPage(const career::GarageBlock& garage, CarName carName, HasCourse hasCourse, int selected)
    : garage_(garage), carName_(std::move(carName)), hasCourse_(std::move(hasCourse)), selected_(std::clamp(selected, 0, int(career::SpecialEvents().size()) + kFirstEvent - 1)) {}

bool EventsPage::Move(int by) {
    const int to = std::clamp(selected_ + by, 0, int(career::SpecialEvents().size()) + kFirstEvent - 1);
    if (to == selected_) return false;
    selected_ = to;
    lines_.clear(), bad_ = false;
    return true;
}

bool EventsPage::Accept() {
    lines_.clear(), bad_ = false, overLimit_ = 0;
    const auto* e = Current();
    if (Drift() && garage_.currentCar >= 0 && career::GarageCarAt(garage_, garage_.currentCar).weightDrive >> 13 == kFrontDriven) return lines_ = NoDriftWords(), !(bad_ = true);
    if (!e) return !(Bangers() || Drift()) || garage_.currentCar >= 0 || (lines_ = {"You have no car."}, bad_ = true, false);
    bad_ = true;
    if (garage_.currentCar < 0) lines_ = {"You have no car."};
    else if (!hasCourse_(e->track)) lines_ = {"This course is not installed."};
    else {
        const auto& car = career::GarageCarAt(garage_, garage_.currentCar);
        const int power = car.powerFlags & 0x3FFF;
        switch (career::SpecialCheck(*e, carName_(car.carId), power)) {
        case career::SpecialEntry::kWrongCar: lines_ = {std::string("Only for: ") + e->entry + "."}; break;
        case career::SpecialEntry::kTooStrong: overLimit_ = e->maxPower, lines_ = {Format("Your car has %d %s, the limit is %d %s.", DisplayPower(power), PowerWord(), DisplayPower(e->maxPower), PowerWord())}; break;
        case career::SpecialEntry::kOk: bad_ = false;
        }
    }
    return !bad_;
}

std::vector<uint32_t> EventsPage::Draw() const {
    Canvas c;
    const auto &small = font::kSmall, &medium = font::kMedium;
    const auto& events = career::SpecialEvents();
    Header(c, "CIRCUITS", "Races after real series", garage_.money);
    constexpr int kX = 40, kW = 700, kTop = 76, kRow = 30, kSideX = 770, kSideW = 470;
    int won = 0;
    const int rows = int(events.size()) + kFirstEvent;
    for (int i = 0; i < rows; i++) {
        const int y = kTop + i * kRow, ty = y + (kRow - 3 - small.height) / 2;
        const bool on = i == selected_;
        Row(c, kX, y, kW, kRow - 3, on);
        if (i < kFirstEvent) {
            c.Text(small, kX + 14, ty, i == 0 ? "Any course, free race or time attack" : i == 1 ? "Drift contest, any course" : "Banger Cup, old cars with Backyard Mods", kText);
            if (i == 2) {
                int best = 0;
                for (const auto& g : career::banger::kGroups) if (const int b = career::SpecialBest(g.id)) best = best ? std::min(best, b) : b;
                if (best) c.Text(small, kX + 560, ty, kPlaces[best], best == 1 ? kMain : kDim, 2);
                c.Text(small, kX + kW - 14, ty, "$" + Thousands(career::banger::kGroups[1].prizes[0]), kDim, 2);
            }
            continue;
        }
        const auto& e = events[size_t(i - kFirstEvent)];
        const int best = career::SpecialBest(e.id);
        won += best == 1;
        c.Text(small, kX + 14, ty, e.title, kText);
        if (e.endurance) c.Text(small, kX + 430, ty, "Long", kSteel);
        if (best) c.Text(small, kX + 560, ty, kPlaces[best], best == 1 ? kMain : kDim, 2);
        c.Text(small, kX + kW - 14, ty, "$" + Thousands(e.prize), kDim, 2);
    }

    int y = kTop;
    Panel(c, kSideX - 14, y, kSideW + 14, kRow * rows - 3);
    y += 14;
    if (const auto* e = Current()) {
        y = Wrapped(c, medium, kSideX, y, kSideW - 14, e->title, kText) + 4;
        y = Wrapped(c, small, kSideX, y, kSideW - 14, e->about, Grey(200)) + 12;
        const auto fact = [&](const char* what, const std::string& value) { c.Text(small, kSideX, y, what, kDim), c.Text(small, kSideX + 100, y, value, kText), y += 29; };
        fact("Course", e->course);
        fact("Laps", std::to_string(e->laps));
        fact("Cars", std::string(e->entry) + (e->maxPower ? Format(", up to %d %s", DisplayPower(e->maxPower), PowerWord()) : ""));
        fact("Prizes", Thousands(career::SpecialPrize(*e, 1)) + ", " + Thousands(career::SpecialPrize(*e, 2)) + ", " + Thousands(career::SpecialPrize(*e, 3)));
        if (e->endurance) y = Wrapped(c, small, kSideX, y + 4, kSideW - 14, "A long one: tyres wear out. In the pit lane the crew takes over, {S} picks tyres, oil or a full repair. A B-Spec driver decides by himself.", kSteel) + 4;
        y += 6;
        c.Text(small, kSideX, y, "Against", kDim), y += 27;
        std::set<std::string> seen;
        for (const char* id : e->field) {
            std::string name = carName_(PackCarId(id));
            if (!seen.insert(name).second || y > 560) continue;
            while (Canvas::Width(small, name) > kSideW - 14) name.pop_back();
            c.Text(small, kSideX, y, name, Grey(200)), y += 26;
        }
    } else if (Drift()) {
        y = Wrapped(c, medium, kSideX, y, kSideW - 14, "Drift contest", kText) + 4;
        y = Wrapped(c, small, kSideX, y, kSideW - 14, "A minute and a half alone on a course you choose. Slides earn points for their angle and speed.", Grey(200)) + 12;
        for (const char* rule : {"The longer you hold a slide, the more its points are multiplied, up to x5.", "Change direction within a second and the slide goes on.",
                                 "A spin, a wall or the grass takes the points of the running slide away.", "Always with the Danger to Manifold physics, without TCS and ASM."})
            y = Wrapped(c, small, kSideX, y, kSideW - 14, rule, Grey(200)) + 8;
        y = Wrapped(c, small, kSideX, y + 6, kSideW - 14, "Best with a rear-driven car. The Tuning Shop has a Welded Differential and a Steering Angle Kit.", kSteel);
    } else if (Bangers()) {
        y = Wrapped(c, medium, kSideX, y, kSideW - 14, "Banger Cup", kText) + 4;
        y = Wrapped(c, small, kSideX, y, kSideW - 14, "Five laps for cars nobody wants any more. Their parts wear out much faster than anywhere else, and getting home is half the race.", Grey(200)) + 12;
        for (const char* rule : {"Only cars worth $2,500 or less, with Backyard Mods and nothing from the Tuning Shop.", "Part worn tyres and a friend's engine map are compulsory. Whatever is missing is fitted before the start.",
                                 "Lift before the red line, brake early and do not slide, and it may last.", "Whoever reaches the finish gets $250 on top of the prize."})
            y = Wrapped(c, small, kSideX, y, kSideW - 14, rule, Grey(200)) + 8;
        for (const auto& g : career::banger::kGroups) c.Text(small, kSideX, y + 6, std::string(gt2::lang::Tr(g.name)) + ": " + g.course, kSteel), y += 27;
    } else {
        y = Wrapped(c, medium, kSideX, y, kSideW - 14, "Any course", kText) + 4;
        y = Wrapped(c, small, kSideX, y, kSideW - 14, "All the GT4 courses with the car you are driving, against cars of about its strength. No prizes.", Grey(200)) + 12;
        c.Text(small, kSideX, y, Format("Races won: %d of %d", won, int(events.size())), kDim);
    }
    if (!lines_.empty()) { // over the panel's foot
        const int height = 16 + 27 * int(lines_.size()), top = kTop + kRow * rows - 3 - height;
        c.Round(kSideX - 14, top, kSideW + 14, height, 14, kCell);
        for (size_t i = 0; i < lines_.size(); i++) {
            std::string line = lines_[i];
            while (Canvas::Width(small, line) > kSideW - 14) line.pop_back();
            c.Text(small, kSideX, top + 8 + 27 * int(i), line, bad_ ? kBad : i ? kText : kGood);
        }
    }
    Footer(c, "{U}race     {A}start     {X}leave     You or your driver: you choose before the start");
    return std::move(c.px);
}

} // namespace gt2game

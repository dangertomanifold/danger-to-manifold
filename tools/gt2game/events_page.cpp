#include "events_page.h"

#include <algorithm>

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
} // namespace

bool EventsPage::Move(int by) {
    const int to = std::clamp(selected_ + by, 0, 1);
    if (to == selected_) return false;
    selected_ = to, lines_.clear();
    return true;
}

bool EventsPage::Accept() {
    lines_.clear();
    if (garage_.currentCar < 0) lines_ = {"You have no car."};
    else if (Drift() && career::GarageCarAt(garage_, garage_.currentCar).weightDrive >> 13 == kFrontDriven) lines_ = NoDriftWords();
    return lines_.empty();
}

std::vector<uint32_t> EventsPage::Draw() const {
    Canvas c;
    const auto &small = font::kSmall, &medium = font::kMedium;
    Header(c, "CIRCUITS", "Free driving", garage_.money);
    constexpr int kX = 40, kW = 1200, kTop = 90, kH = 88;
    for (int i = 0; i < 2; i++) {
        const int y = kTop + i * (kH + 12);
        Row(c, kX, y, kW, kH, i == selected_);
        c.Text(medium, kX + 28, y + 10, i ? "Drift contest" : "Any course", kText);
        c.Text(small, kX + 28, y + 52, i ? "Drift contest, any course" : "Any course, free race or time attack", kDim);
    }
    const int top = kTop + 2 * (kH + 12) + 8;
    Panel(c, kX, top, kW, 640 - top);
    int y = top + 20;
    const auto line = [&](const char* text, uint32_t colour) { y = Wrapped(c, small, kX + 28, y, kW - 56, text, colour) + 8; };
    if (Drift()) {
        line("A minute and a half alone on a course you choose. Slides earn points for their angle and speed.", Grey(200));
        for (const char* rule : {"The longer you hold a slide, the more its points are multiplied, up to x5.", "Change direction within a second and the slide goes on.",
                                 "A spin, a wall or the grass takes the points of the running slide away.", "Always with the Danger to Manifold physics, without TCS and ASM."}) line(rule, Grey(200));
        line("Best with a rear-driven car. The Tuning Shop has a Welded Differential and a Steering Angle Kit.", kSteel);
    } else {
        line("All the GT4 courses with the car you are driving, against cars of about its strength. No prizes.", Grey(200));
        line("The races after real series are among the Special Events, the Endurance Races and at the BMW and Honda dealers.", kSteel);
    }
    for (size_t i = 0; i < lines_.size(); i++) c.Text(small, kX + 28, 600 - 28 * int(lines_.size() - 1 - i), lines_[i], kBad);
    Footer(c, "{U}race     {A}start     {X}leave     You or your driver: you choose before the start");
    return std::move(c.px);
}

std::vector<uint32_t> DrawRaceTrouble(const std::string& title, const std::string& text) {
    Canvas c;
    Header(c, title, "Race", -1);
    Panel(c, 240, 250, 800, 180);
    Wrapped(c, font::kSmall, 272, 284, 736, text, kBad);
    Footer(c, "{A}next");
    return std::move(c.px);
}

} // namespace gt2game

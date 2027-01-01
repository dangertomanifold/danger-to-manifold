#include "gt2formats/units.h"
#include <algorithm>

#include "drift_contest.h"
#include "page_canvas.h"

namespace gt2game::drift {
using namespace page;
std::vector<uint32_t> DrawCard(const Card& card) {
    Canvas c;
    const auto &small = font::kSmall, &medium = font::kMedium, &large = font::kLarge;
    const Result& r = card.result;
    Header(c, "Drift Contest", card.course, -1);
    constexpr int kLeft = 40, kRight = 660, kW = 580, kTop = 84, kHigh = 250, kLow = kTop + kHigh + 16, kLowH = 232, kMiddle = kLeft + kW / 2;

    // The points, and what they are worth.
    Panel(c, kLeft, kTop, kW, kHigh);
    c.Text(small, kMiddle, kTop + 18, "Points", kDim, 1);
    c.Text(large, kMiddle, kTop + 54, Thousands(r.points), kMain, 1);
    const bool own = card.before > 0 && r.points > card.before;
    std::string worth = own ? "New best for this car" : "";
    if (card.place >= 0) worth += (worth.empty() ? "No. " : ", no. ") + std::to_string(card.place + 1) + " on this course";
    if (r.points <= 0) worth = r.lost > 0 ? "Every slide was lost: a spin, a wall or the grass" : "Slide wider than 10 degrees, faster than 30 km/h";
    c.Text(small, kMiddle, kTop + 150, worth, own ? kGood : kText, 1);
    c.Text(small, kMiddle, kTop + 190, card.before > 0 ? "This car's best before: " + Thousands(card.before) : "The first run of this car here", kDim, 1);

    // How it was driven.
    Panel(c, kLeft, kLow, kW, kLowH);
    int y = kLow + 14;
    const auto line = [&](const char* what, const std::string& value) { c.Text(small, kLeft + 30, y, what, kDim), c.Text(small, kLeft + kW - 30, y, value, kText, 2), y += 35; };
    std::string car = card.car;
    while (!car.empty() && Canvas::Width(small, car) > 330) car.pop_back();
    line("Car", car + Format(", %d %s", gt2::FromHistoryPower(card.power), gt2::PowerWordUp()));
    line("Best slide", Thousands(r.best) + " points");
    line("Largest angle", Format("%.0f degrees", r.angle));
    line("Longest slide", Format("%.1f s", r.longest));
    line("Slides banked", Format("%d, %.0f s in all", r.slides, r.sliding));
    line("Slides lost", std::to_string(r.lost));

    // The best of this course.
    Panel(c, kRight, kTop, kW, kHigh + 16 + kLowH);
    y = kTop + 18;
    c.Text(small, kRight + 30, y, "Best on this course", kDim), c.Text(small, kRight + kW - 30, y, "Points", kDim, 2);
    constexpr int kRows = 10;
    if (card.board.empty()) c.Text(medium, kRight + 30, y + 44, "None yet", kDim);
    for (int i = 0; i < std::min(kRows, int(card.board.size())); i++) {
        const auto& p = card.board[size_t(i)];
        const bool now = i == card.place;
        y += 43;
        c.Box(kRight + 20, y - 8, kW - 40, 1, kLine);
        if (now) c.Box(kRight + 14, y - 5, kW - 28, 36, kMain);
        std::string name = p.car;
        while (!name.empty() && Canvas::Width(small, name) > 340) name.pop_back();
        c.Text(small, kRight + 56, y, std::to_string(i + 1), now ? kBack : i < 3 ? kMain : kDim, 2);
        c.Text(small, kRight + 76, y, name, now ? kBack : kText), c.Text(small, kRight + kW - 30, y, Thousands(p.points), now ? kBack : kText, 2);
    }
    if (!card.trouble.empty()) c.Text(small, Canvas::W / 2, 608, card.trouble, kWarn, 1);
    Footer(c, "{A}run again     {Y}leader board     {X}back");
    return std::move(c.px);
}

std::vector<uint32_t> DrawBoard(const Card& card, int first) {
    Canvas c;
    const auto& small = font::kSmall;
    const int count = int(card.board.size());
    Header(c, "Leader Board", "Drift, " + card.course, -1);
    constexpr int kX = 40, kTop = 76, kW = 1200, kRowH = 43;
    constexpr int kPlace = kX + 74, kCar = kX + 100, kPower = kX + 690, kAngle = kX + 815, kBest = kX + 945, kDay = kX + 1040, kPoints = kX + kW - 30;
    Panel(c, kX, kTop, kW, 46 + kBoardRows * kRowH + 6);
    int y = kTop + 12;
    c.Text(small, kCar, y, "Car", kDim), c.Text(small, kPower, y, "Power", kDim, 2), c.Text(small, kAngle, y, "Angle", kDim, 2), c.Text(small, kBest, y, "Best slide", kDim, 2);
    c.Text(small, kDay, y, "Day", kDim, 2), c.Text(small, kPoints, y, "Points", kDim, 2);
    y = kTop + 46;
    for (int i = first; i < std::min(count, first + kBoardRows); i++, y += kRowH) {
        const auto& p = card.board[size_t(i)];
        const bool now = i == card.place;
        c.Box(kX + 20, y - 3, kW - 40, 1, kLine);
        if (now) c.Box(kX + 14, y + 1, kW - 28, kRowH - 6, kMain);
        const uint32_t ink = now ? kBack : kText, dim = now ? Grey(40) : kDim;
        std::string car = p.car;
        while (!car.empty() && Canvas::Width(small, car) > 480) car.pop_back();
        const int ty = y + 6;
        c.Text(small, kPlace, ty, std::to_string(i + 1), now ? kBack : i < 3 ? kMain : kDim, 2);
        c.Text(small, kCar, ty, car, ink), c.Text(small, kPower, ty, Format("%d %s", gt2::FromHistoryPower(p.power), gt2::PowerWordUp()), dim, 2);
        c.Text(small, kAngle, ty, Format("%.0f", p.angle), dim, 2), c.Text(small, kBest, ty, Thousands(p.best), dim, 2);
        c.Text(small, kDay, ty, Format("%u", p.day), dim, 2), c.Text(small, kPoints, ty, Thousands(p.points), ink, 2);
    }
    if (count > kBoardRows) { // where in the list we are
        const int high = kBoardRows * kRowH - 8, bar = std::max(24, high * kBoardRows / count);
        c.Box(kX + kW - 14, kTop + 46 + (high - bar) * first / std::max(1, count - kBoardRows), 5, bar, kMain);
    }
    Footer(c, count > kBoardRows ? "{U}scroll     {LB}{RB}page     {X}back" : "{X}back");
    return std::move(c.px);
}
} // namespace gt2game::drift

#include "gt2formats/units.h"
#include "gt2view/see_through.h"
#include "page_canvas.h"
#include "quarter_mile.h"

namespace gt2game::quarter {
std::vector<uint32_t> DrawSlip(const Slip& slip) {
    using namespace page;
    Canvas c;
    const auto &small = font::kSmall, &medium = font::kMedium, &large = font::kLarge;
    const Run& run = slip.run;
    const auto seconds = [](int32_t ms, int digits) { return Format("%.*f s", digits, ms / 1000.0); };
    const auto fit = [&](std::string s, int width) {
        while (!s.empty() && Canvas::Width(small, s) > width) s.pop_back();
        return s;
    };
    Header(c, "Quarter Mile", slip.car, -1);
    constexpr int kLeft = 40, kRight = 660, kW = 580, kTop = 84, kHigh = 316, kLow = kTop + kHigh + 16, kLowH = 172;

    // The time, and what it is worth.
    Panel(c, kLeft, kTop, kW, kHigh);
    constexpr int kMiddle = kLeft + kW / 2;
    c.Text(small, kMiddle, kTop + 18, Format("402 m with %d %s and ", gt2::FromHistoryPower(slip.power), gt2::PowerWordUp()) + gt2::WeightText(slip.kg), kDim, 1);
    c.Text(large, kMiddle, kTop + 54, seconds(run.Time(), 3), kMain, 1);
    c.Text(medium, kMiddle, kTop + 132, Format("%.1f km/h", run.Speed()), kText, 1);
    const bool red = slip.reaction < 0;
    const Slip::Old *best = nullptr, *last = nullptr; // of the same driver
    for (const auto& o : slip.before)
        if (o.who == slip.who) last = &o, best = !best || o.ms < best->ms ? &o : best;
    const auto against = [&](int y, const char* what, const Slip::Old& old) {
        const int by = run.Time() - old.ms;
        c.Text(small, kLeft + 30, y, what, kDim);
        c.Text(small, kLeft + 330, y, seconds(old.ms, 3), kText, 2);
        c.Text(small, kLeft + kW - 30, y, by == 0 ? "the same" : Format("%.3f s %s", std::abs(by) / 1000.0, by < 0 ? "quicker" : "slower"), by < 0 ? kGood : by > 0 ? kBad : kDim, 2);
    };
    const bool record = !red && best && run.Time() < best->ms;
    const std::string place = slip.place < 0 ? "" : Format("no. %d on the leader board", slip.place + 1);
    std::string worth = record ? std::string(slip.who == Who::kYou ? "Your new best" : slip.who == Who::kDriver ? "New best for your driver" : "New best for this car") + (place.empty() ? "" : ", " + place) : place;
    if (!worth.empty() && worth[0] == 'n') worth[0] = 'N';
    if (red) worth = "Red light, this time does not count";
    c.Text(small, kMiddle, kTop + 188, worth, red ? kBad : record ? kGood : kText, 1);
    if (best) {
        against(kTop + 232, "Best before", *best), against(kTop + 264, "Last run", *last);
    } else {
        c.Text(small, kMiddle, kTop + 232, slip.who == Who::kYou ? "Your first run with this car" : slip.who == Who::kDriver ? "Your driver's first run with this car" : "The first perfect run of this car", kDim, 1);
    }

    // The slip.
    Panel(c, kRight, kTop, kW, kHigh);
    static constexpr const char* kNames[] = {"60 ft", "330 ft", "1/8 mile", "1000 ft", "1/4 mile"};
    int y = kTop + 18;
    c.Text(small, kRight + 30, y, "Distance", kDim), c.Text(small, kRight + 350, y, "Time", kDim, 2), c.Text(small, kRight + kW - 30, y, "Speed", kDim, 2);
    for (size_t i = 0; i < kMarks.size(); i++) {
        const bool last = i + 1 == kMarks.size();
        y += 42;
        c.Box(kRight + 24, y - 7, kW - 48, 1, kLine);
        c.Text(small, kRight + 30, y, kNames[i], last ? kMain : kText), c.Text(small, kRight + 220, y, Format("%.0f m", kMarks[i]), kDim, 2);
        c.Text(small, kRight + 350, y, seconds(run.ms[i], 3), last ? kMain : kText, 2);
        c.Text(small, kRight + kW - 30, y, Format("%.1f km/h", run.kmh[i]), last ? kMain : kText, 2);
    }
    y += 42;
    c.Box(kRight + 24, y - 7, kW - 48, 1, kLine);
    c.Text(small, kRight + 30, y, "0-100 km/h", kText), c.Text(small, kRight + 350, y, run.to100 < 0 ? "not reached" : seconds(run.to100, 2), kText, 2);

    // How it was driven.
    Panel(c, kLeft, kLow, kW, kLowH);
    y = kLow + 16;
    const auto line = [&](const char* what, const std::string& value) { c.Text(small, kLeft + 30, y, what, kDim), c.Text(small, kLeft + kW - 30, y, value, kText, 2), y += 36; };
    line("Driver", slip.who == Who::kPerfect ? std::string("The game, a perfect run")
                                             : std::string(slip.who == Who::kYou ? "You" : "Your B-Spec driver") + (red ? ", too early" : ", reaction " + seconds(slip.reaction, 3)));
    line("Launch", Thousands(run.plan.launchRpm) + " rpm");
    std::string shifts;
    for (const auto& s : run.shifts) shifts += (shifts.empty() ? "" : ",  ") + Thousands(s.rpm);
    line("Shifts at", shifts.empty() ? "none" : fit(shifts, 330) + (run.shifts.size() < 5 ? " rpm" : ""));
    line("Over the line in", run.gear < 1 ? "first gear" : Format("gear %d", run.gear));

    // Its earlier runs, the newest first.
    Panel(c, kRight, kLow, kW, kLowH);
    y = kLow + 16;
    c.Text(small, kRight + 30, y, "Earlier runs", kDim);
    if (slip.before.empty()) c.Text(small, kRight + 30, y + 36, "None yet", kDim);
    for (size_t i = 0; i < std::min<size_t>(3, slip.before.size()); i++) {
        const auto& o = slip.before[slip.before.size() - 1 - i];
        y += 36;
        c.Text(small, kRight + 30, y, Format("Day %u", o.day), kText), c.Text(small, kRight + 140, y, NameOf(o.who), kDim);
        c.Text(small, kRight + 325, y, Format("%d %s", gt2::FromHistoryPower(o.power), gt2::PowerWordUp()), kDim, 2);
        c.Text(small, kRight + 425, y, seconds(o.ms, 3), &o == best ? kGood : kText, 2), c.Text(small, kRight + kW - 30, y, Format("%.1f km/h", o.kmh), kText, 2);
    }
    y = 608;
    for (size_t i = 0; i < std::min<size_t>(2, slip.trouble.size()); i++, y += 26) c.Text(small, Canvas::W / 2, y, slip.trouble[i], kWarn, 1);
    Footer(c, "{A}run again     {Y}leader board     {X}back");
    return std::move(c.px);
}

std::vector<uint32_t> DrawBoard(const Slip& slip, int first) {
    using namespace page;
    Canvas c;
    const auto& small = font::kSmall;
    const int count = int(slip.board.size());
    Header(c, "Leader Board", "Quarter Mile", -1);
    constexpr int kX = 40, kTop = 76, kW = 1200, kRowH = 43;
    constexpr int kPlace = kX + 74, kCar = kX + 100, kWho = kX + 500, kPower = kX + 690, kTo100 = kX + 815, kSpeed = kX + 965, kDay = kX + 1050, kTime = kX + kW - 30;
    Panel(c, kX, kTop, kW, 46 + kBoardRows * kRowH + 6);
    int y = kTop + 12;
    c.Text(small, kCar, y, "Car", kDim), c.Text(small, kWho, y, "Driver", kDim), c.Text(small, kPower, y, "Power", kDim, 2), c.Text(small, kTo100, y, "0-100", kDim, 2), c.Text(small, kSpeed, y, "Speed", kDim, 2);
    c.Text(small, kDay, y, "Day", kDim, 2), c.Text(small, kTime, y, "1/4 mile", kDim, 2);
    y = kTop + 46;
    for (int i = first; i < std::min(count, first + kBoardRows); i++, y += kRowH) {
        const auto& p = slip.board[size_t(i)];
        const bool now = i == slip.place;
        c.Box(kX + 20, y - 3, kW - 40, 1, kLine);
        if (now) c.Box(kX + 14, y + 1, kW - 28, kRowH - 6, kMain);
        const uint32_t ink = now ? kBack : kText, dim = now ? Grey(40) : kDim;
        std::string car = p.car;
        while (!car.empty() && Canvas::Width(small, car) > 385) car.pop_back();
        const int ty = y + 6;
        c.Text(small, kPlace, ty, Format("%d", i + 1), now ? kBack : i < 3 ? kMain : kDim, 2);
        c.Text(small, kCar, ty, car, ink), c.Text(small, kWho, ty, NameOf(p.who), dim), c.Text(small, kPower, ty, Format("%d %s", gt2::FromHistoryPower(p.power), gt2::PowerWordUp()), dim, 2);
        c.Text(small, kTo100, ty, p.to100 > 0 ? Format("%.2f s", p.to100 / 1000.0) : "-", dim, 2);
        c.Text(small, kSpeed, ty, Format("%.1f km/h", p.kmh), dim, 2), c.Text(small, kDay, ty, Format("%u", p.day), dim, 2);
        c.Text(small, kTime, ty, Format("%.3f s", p.ms / 1000.0), ink, 2);
    }
    if (count > kBoardRows) { // where in the list we are
        const int high = kBoardRows * kRowH - 8, bar = std::max(24, high * kBoardRows / count);
        c.Box(kX + kW - 14, kTop + 46 + (high - bar) * first / std::max(1, count - kBoardRows), 5, bar, kMain);
    }
    Footer(c, count > kBoardRows ? "{U}scroll     {LB}{RB}page     {X}back" : "{X}back");
    return std::move(c.px);
}

std::vector<uint32_t> DrawRivals(const Field& field, const Choice& choice) {
    using namespace page;
    const auto& rivals = field.rivals;
    const int chosen = choice.rival;
    Canvas c;
    const auto& small = font::kSmall;
    Header(c, "Quarter Mile", field.own, -1);
    constexpr int kX = 40, kTop = 84, kW = 1200, kRowH = 43;
    constexpr int kLevel = kX + 630, kPower = kX + 850, kWeight = kX + 1000, kTime = kX + kW - 30;
    const int count = int(rivals.size()), first = std::clamp(chosen - kRivalRows / 2, 0, std::max(0, count - kRivalRows));
    Panel(c, kX, kTop, kW, 46 + kRivalRows * kRowH + 6);
    int y = kTop + 12;
    c.Text(small, kX + 30, y, "Who is in the other lane?", kDim), c.Text(small, kPower, y, "Power", kDim, 2), c.Text(small, kWeight, y, "Weight", kDim, 2);
    c.Text(small, kTime, y, "1/4 mile", kDim, 2);
    y = kTop + 46;
    for (int i = first; i < std::min(count, first + kRivalRows); i++, y += kRowH) {
        const Rival& r = rivals[size_t(i)];
        const bool now = i == chosen;
        c.Box(kX + 20, y - 3, kW - 40, 1, kLine);
        if (now) c.Box(kX + 14, y + 1, kW - 28, kRowH - 6, kMain);
        const uint32_t ink = now ? kBack : kText, dim = now ? Grey(40) : kDim;
        std::string car = r.car;
        while (!car.empty() && Canvas::Width(small, car) > 570) car.pop_back();
        const int ty = y + 6;
        c.Text(small, kX + 30, ty, car, ink), c.Text(small, kLevel, ty, r.level, dim);
        if (r.power) c.Text(small, kPower, ty, Format("%d %s", gt2::FromHistoryPower(r.power), gt2::PowerWordUp()), dim, 2);
        if (r.kg) c.Text(small, kWeight, ty, gt2::WeightText(r.kg), dim, 2);
        if (r.ms) c.Text(small, kTime, ty, Format("%.1f s", r.ms / 1000.0), ink, 2);
    }
    if (count > kRivalRows) {
        const int high = kRivalRows * kRowH - 8, bar = std::max(24, high * kRivalRows / count);
        c.Box(kX + kW - 14, kTop + 46 + (high - bar) * first / std::max(1, count - kRivalRows), 5, bar, kMain);
    }
    // Who drives.
    const Who who = choice.Drives();
    static constexpr struct { Who who; const char* name; } kWheel[] = {{Who::kPerfect, "Perfect run"}, {Who::kYou, "You"}, {Who::kDriver, "Your driver"}};
    c.Text(small, kX + 30, 545, "Who drives your car?", kText);
    int x = kX + 330;
    for (const auto& w : kWheel) {
        const bool on = w.who == who;
        c.Box(x, 536, 210, 38, on ? kMain : Grey(38));
        c.Text(small, x + 105, 543, w.name, on ? kBack : kDim, 1);
        x += 222;
    }
    const std::string save = "The time goes to your car's history and the leader board, marked \"" + std::string(NameOf(who)) + "\".";
    if (who == Who::kYou) {
        c.Text(small, kX + 30, 588, "Hold the brake at the line, bring the revs up, let the brake go on green.", kText);
        c.Text(small, kX + 30, 620, chosen == 0 ? save : "Too early is a red light and the race is lost." + (field.ownMs ? Format("  Your car can do %.1f s.", field.ownMs / 1000.0) : std::string()), kDim);
    } else if (who == Who::kDriver) {
        c.Text(small, kX + 30, 588, "Your B-Spec driver, " + field.driver + ". Every run teaches it something.", kText);
        c.Text(small, kX + 30, 620, chosen == 0 ? save : "Watch the race. It never leaves before the green light.", kDim);
    } else {
        c.Text(small, kX + 30, 588, "The game drives your car with the best start and gear changes it can find.", kText);
        c.Text(small, kX + 30, 620, chosen == 0 ? save : "Watch the race.", kDim);
    }
    Footer(c, "{A}start     {U}other lane     {S}driver     {Y}new rivals     {X}back");
    return std::move(c.px);
}

std::vector<uint32_t> DrawDuelSlip(const DuelSlip& slip) {
    using namespace page;
    Canvas c;
    const auto &small = font::kSmall, &medium = font::kMedium, &large = font::kLarge;
    const auto seconds = [](int32_t ms) { return Format("%.3f s", ms / 1000.0); };
    const bool won = slip.Won();
    Header(c, "Drag Race", "Quarter Mile", -1);
    constexpr int kX = 40, kW = 1200, kMiddle = kX + kW / 2;
    Panel(c, kX, 80, kW, 142);
    c.Text(large, kMiddle, 88, slip.who == Who::kYou ? (won ? "You win" : "You lose") : won ? "Your car wins" : "Your car loses", won ? kGood : kBad, 1);
    const int by = std::abs(slip.Total(0) - slip.Total(1));
    const Run& behind = slip.runs[slip.Total(0) <= slip.Total(1) ? 1 : 0];
    std::string how = by == 0 ? "A dead heat" : Format("by %.3f s, about %.1f m", by / 1000.0, by / 1000.0 * behind.Speed() / 3.6);
    if (slip.red) how = "Red light: you left " + seconds(-slip.reaction[0]) + " too early";
    c.Text(small, kMiddle, 184, how, slip.red ? kWarn : kText, 1);

    Panel(c, kX, 236, kW, 356);
    constexpr int kYou = kX + 760, kOther = kX + kW - 30;
    const auto name = [&](std::string s) {
        while (!s.empty() && Canvas::Width(small, s) > 360) s.pop_back();
        return s;
    };
    int y = 250;
    c.Text(small, kYou, y, name(slip.cars[0]), kMain, 2), c.Text(small, kOther, y, name(slip.cars[1]), kText, 2);
    y += 32;
    for (int car = 0; car < 2; car++) c.Text(small, car ? kOther : kYou, y, Format("%d %s, ", gt2::FromHistoryPower(slip.power[car]), gt2::PowerWordUp()) + gt2::WeightText(slip.kg[car]), kDim, 2);
    const auto line = [&](const std::string& what, const std::string& you, const std::string& other, int better, bool strong = false) { // better: 0 you, 1 the rival
        y += 33;
        c.Box(kX + 24, y - 4, kW - 48, 1, kLine);
        c.Text(small, kX + 30, y, what, strong ? kMain : kText);
        c.Text(small, kYou, y, you, better == 0 ? kGood : kText, 2), c.Text(small, kOther, y, other, better == 1 ? kGood : kText, 2);
    };
    const auto less = [](int32_t a, int32_t b) { return a < b ? 0 : a > b ? 1 : -1; };
    line("Reaction", slip.red ? "red light" : seconds(slip.reaction[0]), seconds(slip.reaction[1]), slip.red ? 1 : less(slip.reaction[0], slip.reaction[1]));
    static constexpr const char* kNames[] = {"60 ft", "330 ft", "1/8 mile", "1000 ft", "1/4 mile"};
    const Run &a = slip.runs[0], &b = slip.runs[1];
    for (size_t i = 0; i < kMarks.size(); i++) line(kNames[i], seconds(a.ms[i]), seconds(b.ms[i]), less(a.ms[i], b.ms[i]));
    line("Speed at the end", Format("%.1f km/h", a.Speed()), Format("%.1f km/h", b.Speed()), a.Speed() > b.Speed() ? 0 : 1);
    line("From the green light", seconds(slip.Total(0)), seconds(slip.Total(1)), slip.red ? 1 : less(slip.Total(0), slip.Total(1)), true);
    c.Text(medium, kMiddle, 606, Format("%d won, %d lost", slip.won, slip.lost), kDim, 1);
    Footer(c, "{A}race again     {X}back");
    return std::move(c.px);
}

std::vector<uint32_t> DrawTree(const Duel& duel) {
    using namespace page;
    Canvas c;
    const auto& small = font::kSmall;
    using Light = Duel::Light;
    const int lights = int(duel.Lights());
    c.Round(20, 6, kTreeW - 40, 338, 18, Grey(20)), c.Round(20, 6, kTreeW - 40, 338, 18, Grey(90), 3);
    const std::vector<uint32_t> board = c.px; // without its lamps
    constexpr uint32_t kAmber = Rgb(255, 176, 0), kGreen = Rgb(40, 235, 70), kRed = Rgb(255, 40, 30);
    const auto middle = [&](int car) { return duel.Alone() ? kTreeW / 2 : car ? kTreeW / 2 + 50 : kTreeW / 2 - 50; };
    const auto lamp = [&](int car, int row, uint32_t colour, bool on) {
        const int x = middle(car), y = 72 + row * 58;
        c.Arc(x, y, 0, 24, -181, 181, on ? colour : Mix(Grey(20), colour, .16));
        c.Arc(x, y, 24, 27, -181, 181, on ? Mix(colour, kText, .4) : Grey(64));
    };
    for (int car = 0; car < (duel.Alone() ? 1 : 2); car++) {
        const int x = middle(car);
        c.Text(small, x, 12, car ? "Rival" : NameOf(duel.Driver()), kText, 1);
        const bool red = car == 0 && duel.Red();
        for (int row = 0; row < 3; row++) lamp(car, row, kAmber, !red && lights == int(Light::kAmber1) + row);
        lamp(car, 3, kGreen, !red && lights == int(Light::kGreen));
        lamp(car, 4, kRed, red);
    }
    const auto say = [&](const char* what, uint32_t colour) { c.Text(small, kTreeW / 2, 352, what, colour, 1); };
    if (duel.Driver() != Who::kYou && !duel.Away(0)) say(duel.Lights() < Light::kAmber1 ? "Revs up" : duel.Lights() == Light::kGreen ? "GO" : "Wait", duel.Lights() == Light::kGreen ? kGood : kText);
    else if (duel.Red()) say("Too early", kBad);
    else if (duel.Away(0)) say(Format("%.3f s", duel.Reaction(0) / 1000.0).c_str(), kGood);
    else if (duel.Lights() == Light::kStage) say("Hold the brake", kWarn);
    else if (duel.Lights() == Light::kGreen) say("GO", kGood);
    else say("Revs up, wait", kText);
    if (duel.Lights() == Light::kStage && duel.Driver() == Who::kYou) c.Text(small, kTreeW / 2, 384, "{LT}", kText, 1);
    std::vector<uint32_t> out(size_t(kTreeW) * kTreeH);
    for (int y = 0; y < kTreeH; y++)
        for (int x = 0; x < kTreeW; x++) {
            const size_t at = size_t(y) * Canvas::W + size_t(x);
            out[size_t(y) * kTreeW + size_t(x)] = c.px[at] == kBack ? 0u : board[at] == kBack ? c.px[at] : gt2view::SeeThrough(c.px[at], board[at]);
        }
    return out;
}
} // namespace gt2game::quarter

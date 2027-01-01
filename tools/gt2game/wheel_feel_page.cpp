#include "wheel_feel_page.h"
#include "achievements_page.h"

namespace gt2game {
using namespace page;
namespace w = gt2::input::wheel;
namespace {
constexpr int kX = 40, kW = 770, kY = 80, kRowH = 36, kShown = 12, kHelpY = 524, kHelpH = 132, kLiveX = 834, kLiveW = 406;
std::vector<std::string> Broken(const font::Font& f, std::string_view text, int width) { // words on lines of that width
    std::vector<std::string> out;
    std::string line;
    const std::string said(gt2::lang::Tr(text));
    for (size_t at = 0; at < said.size();) {
        const size_t space = std::min(said.find(' ', at), said.size());
        const std::string word = said.substr(at, space - at), longer = line.empty() ? word : line + " " + word;
        if (!line.empty() && Canvas::Width(f, longer) > width) out.push_back(line), line = word;
        else line = longer;
        at = space + 1;
    }
    if (!line.empty()) out.push_back(line);
    return out;
}
void Bar(Canvas& c, int x, int y, int width, double share, bool on) {
    c.Round(x, y, width, 6, 3, on ? Rgb(34, 84, 156) : Rgb(52, 57, 72)), c.Round(x, y, std::max(6, int(width * std::clamp(share, 0., 1.))), 6, 3, on ? Rgb(6, 10, 20) : kMain);
}
void Rim(Canvas& c, double x, double y, double r, double degrees, uint32_t ink) {
    c.Arc(x, y, r - 13, r, -181, 181, ink), c.Arc(x, y, 0, 21, -181, 181, ink);
    const auto spoke = [&](double at) { const double a = (at + degrees) * .01745329; c.Line(x + 18 * std::sin(a), y - 18 * std::cos(a), x + (r - 8) * std::sin(a), y - (r - 8) * std::cos(a), ink, 13); };
    spoke(90), spoke(180), spoke(270);
    const double a = degrees * .01745329; // the mark at the top
    c.Line(x + (r - 12) * std::sin(a), y - (r - 12) * std::cos(a), x + (r - 1) * std::sin(a), y - (r - 1) * std::cos(a), kTag, 10);
}
}
bool WheelLive::operator==(const WheelLive& o) const {
    return name == o.name && status == o.status && state.ready == o.state.ready && state.held == o.state.held && std::abs(state.steering - o.state.steering) < .0005f &&
           std::abs(state.throttle - o.state.throttle) < .004f && std::abs(state.brake - o.state.brake) < .004f && std::abs(state.clutch - o.state.clutch) < .004f && trying == o.trying && force == o.force;
}
WheelFeelPage::Row& WheelFeelPage::Add(std::string name, std::string help) {
    rows_.push_back({});
    rows_.back().name = std::move(name), rows_.back().help = std::move(help);
    return rows_.back();
}
void WheelFeelPage::Build() {
    rows_.clear();
    w::Settings usual;
    const auto head = [&](const char* name) { Add(name, "").heading = true; };
    const auto range = [&](const char* name, const char* help, const char* more, const char* less, int& value, int from, int to, int by, int normal, const char* unit = "%") -> Row& {
        Row& r = Add(name, help);
        r.more = more, r.less = less, r.value = &value, r.from = from, r.to = to, r.by = by, r.usual = normal;
        r.shown = [&value, unit] { return std::to_string(value) + unit; };
        return r;
    };
    const auto flag = [&](const char* name, const char* help, bool& value, const char* off = "Off", const char* on = "On") -> Row& {
        Row& r = Add(name, help);
        r.on = &value, r.shown = [&value, off, on] { return std::string(value ? on : off); };
        return r;
    };
    const auto pick = [&](const char* name, const char* help, int& value, std::vector<std::string> names) -> Row& {
        Row& r = Add(name, help);
        const int n = int(names.size());
        r.step = [&value, n](int by) { value = ((value + by) % n + n) % n; };
        r.shown = [&value, names = std::move(names)] { return names[size_t(std::clamp(value, 0, int(names.size()) - 1))]; };
        return r;
    };
    const auto press = [&](const char* name, const char* help, Ask ask) { Add(name, help).ask = ask; };
    const auto source = [](w::MixerSource m) { return int(m); };

    head("Force feedback");
    flag("Force feedback", "The motor turns the wheel with the forces of the front tyres. Off: the wheel moves freely.", s_.feedback);
    range("Strength", "How strong everything is, of all your wheel can do.", "heavier steering", "lighter, easier on the arms", s_.gain, 0, 100, 5, -1).effect = source(w::MixerSource::Torque);
    range("Minimum force", "Lifts small forces over the friction inside the wheel. Wheels with gears or a belt need it, direct drive does not.", "you feel more around the middle; too high and it rattles", "softer middle", s_.feel.minimum, 0, 30, 1, -1).effect = source(w::MixerSource::Minimum);
    range("Kerbs", "The shake when a front wheel runs over a kerb.", "harder knocks", "smoother", s_.feel.kerbs, 0, 100, 5, usual.feel.kerbs).effect = source(w::MixerSource::Kerbs);
    range("Road", "Bumps, grass, gravel and hits.", "every bump in your hands", "a calm wheel", s_.feel.road, 0, 100, 5, usual.feel.road).effect = source(w::MixerSource::Road);
    range("Tyre slip", "A fine shiver when the front tyres start to slide, on top of the steering that goes light.", "you notice the limit sooner", "only the steering goes light", s_.feel.slip, 0, 100, 5, usual.feel.slip).effect = source(w::MixerSource::Slip);
    range("Damping", "Resistance to quick turns of the wheel.", "calm and heavy", "quick and lively", s_.damping, 0, 100, 1, -1);
    flag("Force direction", "Change it only when the wheel pulls away from the middle while you drive.", s_.invertForce, "Usual", "Reversed");
    head("Steering");
    range("Wheel rotation", "How far your wheel turns from end to end. Enter the angle set in the wheel's own program on your PC, 900\xC2\xB0 for most.", "", "", s_.steeringGeometry.wheelDegrees, 180, 2520, 30, -1, "\xC2\xB0");
    {
        Row& r = Add("Full lock at", "How far you turn the wheel until the front wheels are turned all the way.");
        r.more = "calmer, more precise", r.less = "quicker steering, less arm work";
        r.shown = [this] { return s_.LockDegrees() == s_.steeringGeometry.wheelDegrees ? std::string("Whole rotation") : std::to_string(s_.LockDegrees()) + "\xC2\xB0"; };
        r.step = [this](int by) {
            const int whole = s_.steeringGeometry.wheelDegrees, next = std::clamp(s_.LockDegrees() + by * 30, std::min(180, whole), whole);
            s_.lockDegrees = next >= whole ? 0 : next;
        };
    }
    auto& steer = s_.axes[w::Steering];
    range("Steering response", "How the first part of the turn works. 100% is even all the way, like a real car.", "gentler around the middle", "sharper around the middle", steer.curve, 50, 200, 5, 100);
    range("Steering dead zone", "A part around the middle that does nothing. Only for a worn wheel with play in it.", "more play", "0% is best", steer.deadzone, 0, 25, 1, 0);
    pick("Countersteering help", "Steers against a slide for you. Off: you do it all yourself.", s_.countersteer, {"Off", "Weak", "Strong"});
    {
        Row& r = range("Traction control", "Takes back the gas when the driven wheels spin, as the electronics of a modern car.", "less wheelspin", "0 is off", s_.tractionControl, 0, 5, 1, 0, "");
        r.shown = [this] { return s_.tractionControl ? std::to_string(s_.tractionControl) + " / 5" : std::string("Off"); };
    }
    head("Pedals");
    const auto pedal = [&](int axis, const char* dead, const char* full, const char* curve) {
        auto& a = s_.axes[size_t(axis)];
        range(dead, "How far the pedal moves before anything happens.", "a resting foot does nothing", "reacts to the lightest touch", a.deadzone, 0, 25, 1, 2);
        range(full, "How far you press for all of it. Lower it when a stiff pedal never gets to 100%.", "the whole travel", "everything earlier, with less force", a.saturation, 50, 100, 1, 100);
        range(curve, "How the pedal's travel is shared out. 100% is even.", "gentler at the start", "stronger at the start", a.curve, 50, 200, 5, 100);
    };
    pedal(w::Throttle, "Gas: dead zone", "Gas: all of it at", "Gas: response");
    pedal(w::Brake, "Brake: dead zone", "Brake: all of it at", "Brake: response");
    if (s_.useClutch) pedal(w::Clutch, "Clutch: dead zone", "Clutch: all of it at", "Clutch: response");
    head("Gearbox");
    pick("Gears with", "What changes the gears with a manual gearbox. The race's own choice: paddles with MT, nothing with AT.", s_.gearbox, {"The race's choice", "Paddles", "H-shifter"});
    if (s_.automatic) flag("Clutch pedal", "The third pedal parts the engine from the wheels. Turn it on only when you have one. An H-shifter turns it on by itself.", s_.useClutch);
    flag("Gears need the clutch", "With an H-shifter and a clutch pedal: a gear pushed in without the clutch grinds and the car stays in neutral. Matched revs go in, too.", s_.crunch);
    press("Buttons, H-shifter, devices", "Teach the game your shifter, the buttons on the wheel, or pick another set of pedals.", Ask::Buttons);
    head("Setup");
    press("Set up the wheel step by step", "Turn the wheel, press the pedals, done. For a wheel the game did not recognise, or when something works the wrong way.", Ask::Setup);
    press("Recognise it again", "Forgets the buttons and pedals you taught and uses the game's own list of wheels.", Ask::Automatic);
    press("Normal settings", "Puts the strength, the effects and the pedals back to what suits your kind of wheel.", Ask::Usual);
    row_ = std::clamp(row_, 1, Rows() - 1);
    if (rows_[size_t(row_)].heading) row_++;
}
void WheelFeelPage::Move(int by) {
    said_.clear();
    do row_ = (row_ + by + Rows()) % Rows(); while (rows_[size_t(row_)].heading);
}
bool WheelFeelPage::Change(int by) {
    Row& r = rows_[size_t(row_)];
    said_.clear();
    if (r.value) *r.value = std::clamp(*r.value + by * r.by, r.from, r.to);
    else if (r.on) *r.on = !*r.on;
    else if (r.step) r.step(by);
    else return false;
    if (r.on == &s_.feedback) s_.autoFeedback = false;
    if (r.name == "Gears with" || r.on == &s_.useClutch) { // the clutch's own rows come and go
        const std::string name = r.name;
        if (name == "Gears with") s_.autoGearbox = false, s_.useClutch |= s_.gearbox == 2 && s_.automatic;
        if (!s_.useClutch) s_.axes[w::Clutch] = {};
        Build();
        for (row_ = 0; row_ + 1 < Rows() && rows_[size_t(row_)].name != name;) row_++;
    }
    return true;
}
WheelFeelPage::Ask WheelFeelPage::Press() {
    const Ask ask = rows_[size_t(row_)].ask;
    if (ask == Ask::None) Change(1);
    return ask;
}
void WheelFeelPage::Draw(Canvas& c, bool keyboard) const {
    const auto& f = font::kSmall;
    std::fill(c.px.begin(), c.px.end(), kBack);
    Header(c, "Steering wheel", "", -1);
    int top = std::clamp(row_ - kShown / 2, 0, std::max(0, Rows() - kShown));
    for (int i = top; i < std::min(Rows(), top + kShown); i++) {
        const Row& r = rows_[size_t(i)];
        const int y = kY + (i - top) * kRowH, right = kX + kW - 16;
        if (r.heading) {
            c.Text(f, kX + 8, y + 6, r.name, kMain);
            const int x = kX + 22 + Canvas::Width(f, r.name);
            c.Box(x, y + 21, kX + kW - 14 - x, 1, kMainDark);
            continue;
        }
        const bool on = i == row_;
        const uint32_t ink = on ? Rgb(6, 10, 20) : kText;
        c.Round(kX, y, kW - 14, kRowH - 4, 6, on ? kMain : Rgb(27, 30, 40));
        c.Text(f, kX + 16, y + 2, r.name, ink);
        if (!r.shown) {
            c.Line(right - 14, y + 9, right - 8, y + 16, ink, 2), c.Line(right - 8, y + 16, right - 14, y + 23, ink, 2);
            continue;
        }
        const bool own = r.value && r.usual >= 0 && *r.value != r.usual;
        c.Text(f, right - 30, y + 2, r.shown(), on ? ink : own ? kMain : Grey(204), 2);
        if (r.value) Bar(c, right - 320, y + 13, 180, double(*r.value - r.from) / (r.to - r.from), on);
        if (on) for (int k = 0; k < 7; k++) c.Line(right - 14 + (k - 3), y + 10 + k, right - 14 + (k - 3), y + 22 - k, ink, 1.2);
    }
    if (Rows() > kShown) {
        const int h = kShown * kRowH, bar = h * kShown / Rows();
        c.Box(kX + kW - 6, kY, 4, h, Rgb(27, 30, 40)), c.Box(kX + kW - 6, kY + (h - bar) * top / (Rows() - kShown), 4, bar, kMain);
    }
    // What it does, and which way to turn it.
    const Row& r = rows_[size_t(row_)];
    c.Round(kX, kHelpY, kW, kHelpH, 10, Rgb(14, 17, 26)), c.Round(kX, kHelpY, kW, kHelpH, 10, kMainDark, 2);
    int y = kHelpY + 9;
    for (const auto& line : Broken(f, r.help, kW - 36)) if (y < kHelpY + 60) c.Text(f, kX + 18, y, line, kText), y += 27;
    y = kHelpY + 69;
    if (!said_.empty()) c.Text(f, kX + 18, y, said_, kGood);
    else if (!r.more.empty()) {
        for (int k = 0; k < 2; k++) {
            const std::string_view side = k ? "Less:" : "More:", text = k ? std::string_view(r.less) : std::string_view(r.more);
            c.Text(f, kX + 18, y, side, kMain), c.Text(f, kX + 110, y, text, Grey(204)), y += 27;
        }
    }
    const bool plays = r.effect >= 0;
    Footer(c, keyboard ? plays ? "Arrows  change     Tab  feel it     Esc  back" : "Arrows  change     Enter  OK     Esc  back"
                       : plays ? "{U}choose     {S}change     {Y}feel it     {X}back" : "{U}choose     {S}change     {A}OK     {X}back");
}
void WheelFeelPage::Live(Canvas& c, const WheelLive& live, const w::Settings& s) {
    const auto& f = font::kSmall;
    constexpr int X = kLiveX, W = kLiveW;
    c.Box(X, kY, W, kHelpY + kHelpH - kY, kBack);
    Panel(c, X, kY, W, 356);
    c.Text(f, X + W / 2, kY + 10, live.name.empty() ? "No wheel connected" : live.name, live.name.empty() ? kDim : kText, 1);
    const bool ready = live.state.ready;
    const uint32_t ink = ready ? Grey(200) : Grey(84);
    const double angle = live.state.steering * s.LockDegrees() / 2;
    Rim(c, X + 98, kY + 136, 78, angle, ink);
    c.Text(font::kMedium, X + 98, kY + 236, std::to_string(int(std::lround(angle))) + "\xC2\xB0", ready ? kMain : kDim, 1);
    // The pedals as they stand in a car.
    const struct { const char* name; float at; uint32_t colour; bool there; int x; } pedals[] = {
        {"Clutch", live.state.clutch, kSteel, s.useClutch, 224}, {"Brake", live.state.brake, kTag, true, 306}, {"Gas", live.state.throttle, kGood, true, 372}};
    for (const auto& p : pedals) {
        const int x = X + p.x - 16;
        if (p.there) {
            c.Round(x, kY + 54, 32, 180, 8, Rgb(27, 30, 40));
            const int h = int(std::lround(172 * std::clamp(p.at, 0.f, 1.f)));
            if (h > 0) c.Box(x + 4, kY + 58 + 172 - h, 24, h, p.colour);
            c.Text(f, x + 16, kY + 238, std::to_string(int(std::lround(p.at * 100))), kText, 1);
            c.Text(f, x + 16, kY + 262, p.name, kDim, 1);
        }
    }
    std::string gear;
    if (live.state.held[w::ShiftUp]) gear = "Shift up";
    if (live.state.held[w::ShiftDown]) gear = "Shift down";
    for (int g = 0; g < 7; g++) if (live.state.held[size_t(w::Gear1 + g)]) gear = "Gear " + std::to_string(g + 1);
    if (live.state.held[w::Reverse]) gear = "Reverse";
    if (live.state.held[w::Handbrake]) gear = "Handbrake";
    int line = kY + 296;
    if (!gear.empty()) c.Text(f, X + W / 2, line, gear, kMain, 1);
    else for (const auto& t : Broken(f, live.status, W - 30)) if (line < kY + 340) c.Text(f, X + W / 2, line, t, ready ? kDim : kWarn, 1), line += 25;
    // The force of the last seconds.
    constexpr int GY = kY + 368, GH = kHelpY + kHelpH - GY;
    Panel(c, X, GY, W, GH);
    c.Text(f, X + 18, GY + 8, live.trying ? "What you feel now" : "Force, last 6 seconds", kText);
    const int mid = GY + 38 + (GH - 50) / 2, half = (GH - 50) / 2;
    c.Box(X + 16, mid, W - 32, 1, kLine);
    for (int side : {-1, 1}) for (int i = X + 16; i < X + W - 16; i += 8) c.Box(i, mid + side * half, 4, 1, kLine);
    if (live.force.empty()) {
        int y = mid - 27;
        for (const auto& t : Broken(f, "Drive a few corners and come back here", W - 60)) c.Text(f, X + W / 2, y, t, kDim, 1), y += 27;
        return;
    }
    const int n = int(live.force.size());
    for (int i = 1; i < n; i++) {
        const auto at = [&](int k) { return mid - std::clamp(live.force[size_t(k)], -1.f, 1.f) * half; };
        const auto px = [&](int k) { return X + 16 + double(W - 32) * (180 - n + k) / 179; };
        c.Line(px(i - 1), at(i - 1), px(i), at(i), kMain, 2.4);
    }
}
void DrawWheelSetup(Canvas& c, const std::string& wheel, const w::QuickSetup& setup, bool offer, bool keyboard) {
    const auto &small = font::kSmall, &medium = font::kMedium;
    std::fill(c.px.begin(), c.px.end(), kBack);
    Header(c, "Steering wheel", "", -1);
    const bool done = !offer && setup.At() == w::QuickSetup::Done; // beside the live wheel then
    const int X = done ? 40 : 190, W = done ? kLiveX - 64 : Canvas::W - 2 * X, mid = X + W / 2;
    Panel(c, X, done ? kY : 110, W, done ? kHelpY + kHelpH - kY : 500, true);
    const auto lines = [&](const font::Font& f, int y, std::string_view text, uint32_t ink, int step) { for (const auto& t : Broken(f, text, W - 80)) c.Text(f, mid, y, t, ink, 1), y += step; return y; };
    if (offer) {
        c.Text(medium, Canvas::W / 2, 150, wheel, kMain, 1);
        int y = lines(medium, 226, "New steering wheel", kText, 46);
        y = lines(small, y + 24, "The game does not know this wheel by heart. Show it the wheel and the pedals: it takes half a minute and is asked only once.", Grey(204), 30);
        Rim(c, Canvas::W / 2., 468, 70, -25, Grey(200));
        Footer(c, keyboard ? "Enter  set it up     Esc  not now" : "{A}set it up     {X}not now");
        return;
    }
    static constexpr struct { const char *title, *text; } kSteps[] = {
        {"Turn the wheel to the left", "About a quarter of a turn, and hold it there."},
        {"Press the gas to the floor", "All the way down, then let it go."},
        {"Press the brake hard", "All the way down, then let it go."},
        {"Press the clutch", "All the way down, then let it go. No clutch pedal? Skip it."},
        {"Pull the right paddle", "The one for the next gear. No paddles? Skip it."},
        {"Pull the left paddle", "The one for the gear below."},
        {"Press your OK button", "Any button on the wheel. It will confirm in the menus."},
        {"Press your Back button", "Another button on the wheel, to leave the menus."},
        {"Ready!", "Try it: turn the wheel and press the pedals. An H-shifter is taught under Buttons, H-shifter, devices."}};
    const int step = int(setup.At());
    c.Text(small, mid, 134, wheel, kDim, 1);
    for (int i = 0; i < int(w::QuickSetup::Done); i++) c.Arc(mid + (i - 3.5) * 34, 184, 0, 9, -181, 181, i < step ? kGood : i == step ? kMain : Rgb(52, 57, 72));
    const int y = lines(medium, 226, kSteps[step].title, kText, 46);
    lines(small, y + 10, kSteps[step].text, Grey(204), 30);
    if (step == 0) Rim(c, Canvas::W / 2., 468, 84, -90 * setup.Progress(), Grey(200));
    else if (step < int(w::QuickSetup::PaddleUp)) {
        c.Round(Canvas::W / 2 - 180, 440, 360, 34, 17, Rgb(27, 30, 40));
        if (setup.Progress() > .02f) c.Round(Canvas::W / 2 - 176, 444, std::max(26, int(352 * setup.Progress())), 26, 13, setup.Progress() >= 1 ? kGood : kMain);
        if (setup.Progress() >= 1) c.Text(small, Canvas::W / 2, 486, "Good. Now let it go", kGood, 1);
    }
    if (step == int(w::QuickSetup::Done)) Footer(c, keyboard ? "Enter  save     Esc  throw away" : "{A}save     {X}throw away");
    else Footer(c, keyboard ? setup.CanSkip() ? "Enter  skip     Esc  stop" : "Esc  stop" : setup.CanSkip() ? "{A}skip     {X}stop" : "{X}stop");
}
std::vector<uint32_t> DrawWheelToast(const w::Notice& notice) {
    Canvas c;
    c.Box(0, 0, kToastW, kToastH, Rgb(7, 9, 12)), c.Round(0, 0, kToastW, kToastH, 12, kMain, 3);
    Rim(c, 68, kToastH / 2., 48, -20, Grey(214));
    const auto& medium = font::kMedium;
    std::string name = notice.title.empty() ? "Steering wheel" : notice.title;
    if (Canvas::Width(medium, name) > kToastW - 156) {
        while (name.size() > 4 && Canvas::Width(medium, name + "...") > kToastW - 156) name.pop_back();
        name += "...";
    }
    c.Text(medium, 136, 24, name, kText), c.Text(font::kSmall, 136, 76, notice.text, Rgb(226, 229, 232));
    return ToastPixels(c);
}
} // namespace gt2game

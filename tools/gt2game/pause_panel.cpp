#include "pause_panel.h"

#include "rally_board.h"

namespace gt2game {
namespace {
using namespace rally;
constexpr double kBorder = 8, kAway = 16; // of the panel: its edge and its shadow

// "RESULTS" as "Results": the disc's words are all capitals.
std::string Sentence(const std::string& s) {
    std::string out(gt2::lang::Tr(s));
    for (size_t i = 1; i < out.size(); i++) {
        const uint8_t c = uint8_t(out[i]), before = uint8_t(out[i - 1]);
        if (c >= 'A' && c <= 'Z') out[i] = char(c + 32);
        else if (i < 2) continue; // the first letter itself has two bytes
        else if (before == 0xC3 && c >= 0x80 && c <= 0x9E) out[i] = char(c + 32);
        else if ((before == 0xC4 && (c == 0x84 || c == 0x86 || c == 0x98)) || (before == 0xC5 && (c == 0x81 || c == 0x83 || c == 0x9A || c == 0xB9 || c == 0xBB))) out[i] = char(c + 1);
    }
    return out;
}
PanelPicture Picture(Board& b) { return {b.W, b.H, std::move(b.px)}; }
void Fade(Board& b, double by) { // all that is drawn so far lets the race through
    for (uint32_t& p : b.px) p = (p & 0xFFFFFF) | uint32_t(std::lround(double(p >> 24) * by)) << 24;
}
// The white panel with the swooshes across its ground, and its name at the top.
void Ground(Board& b, double w, double h) {
    b.Box(kAway, kAway, w, h, kShade), b.Box(0, 0, w, h, kDark), b.Box(kBorder, kBorder, w - 2 * kBorder, h - 2 * kBorder, kWhite);
    b.Only(kBorder, kBorder, w - 2 * kBorder, h - 2 * kBorder);
    b.Swoosh(0, 0, w, h);
    b.Everywhere();
}
void Title(Board& b, double w, const std::string& name, double size, double line) {
    const std::string title = Sentence(name);
    b.Text(font::kTitle, Board::Size(font::kTitle, size, title, w - 116, 40), 58, line, title, kDark);
}
Icon Sign(PauseIcon icon) {
    switch (icon) {
    case PauseIcon::kPhoto: return Icon::kCamera;
    case PauseIcon::kGauges: return Icon::kDial;
    case PauseIcon::kMenu: return Icon::kSliders;
    case PauseIcon::kExit: return Icon::kPower;
    case PauseIcon::kBack: return Icon::kBack;
    default: return Icon::kPlay;
    }
}
} // namespace

PanelPicture DrawPausePanel(const PausePanel& p, double scale) {
    const auto& f = font::kBold;
    bool values = false, icons = false;
    for (const auto& r : p.rows) values |= !r.value.empty(), icons |= r.icon != PauseIcon::kNone;
    const int count = std::min(int(p.rows.size()), 7);
    const double row = values ? 74 : count > 5 ? 82 : 92, step = row + (values ? 12 : 14), size = values ? 37 : 44, head = values ? 96 : 118;
    double w = values ? 880 : 800;
    for (const auto& r : p.rows) w = std::max(w, 250 + Board::Width(f, size, r.text) + (r.value.empty() ? 0 : 130 + Board::Width(f, size, r.value)));
    w = std::min(w, 1500.);
    const double top = values ? 138 : 182, h = top + count * step + 34;
    Board b(w + kAway, h + kAway, scale);
    Ground(b, w, h);
    Fade(b, .76); // with the next one: the ground at seven tenths, the rows at nine, the words and the chosen row solid
    for (int i = 0; i < count; i++) if (i != p.selected) b.Plate(58, top + i * step, w - 116, row, kWhite, 5);
    Fade(b, .92);
    Title(b, w, p.title, head, values ? 104 : 136);
    for (int i = 0; i < count; i++) {
        const auto& r = p.rows[size_t(i)];
        const bool on = i == p.selected;
        const double x = on ? 38 : 58, y = top + i * step, wide = w - 116, middle = y + row / 2, line = middle + size * .343;
        if (on) b.Plate(x, y, wide, row, kRed, 5, 8);
        if (r.icon != PauseIcon::kNone) b.Sign(Sign(r.icon), x + 58, middle, size * .95, on ? kWhite : r.icon == PauseIcon::kExit ? kRed : kBlue, kLean);
        b.Text(f, size, x + (icons ? 102 : 40), line, r.text, on ? kWhite : kDark, 0, kLean);
        if (r.value.empty()) continue;
        const double right = x + wide - 62, across = b.Text(f, size, right, line, r.value, on ? kWhite : kBlue, 2, kLean);
        if (on) b.Triangle(right + 24, middle, 26, 1, kWhite), b.Triangle(right - across - 22, middle, 26, -1, kWhite); // it turns with left and right
    }
    return Picture(b);
}

PanelPicture DrawResultPanel(const ResultPanel& p, double scale) {
    const auto& f = font::kBold;
    const int count = std::min(std::max(p.of, int(p.rows.size())), 8);
    const double row = count > 6 ? 84 : 102, step = row + 12, w = 1360, top = 168, h = top + count * step + 40, number = row * 1.1;
    Board b(w + kAway, h + kAway, scale);
    Ground(b, w, h), Title(b, w, p.title, 118, 130);
    for (int i = 0; i < std::min(count, int(p.rows.size())); i++) {
        const auto& r = p.rows[size_t(i)];
        const int place = p.first + i;
        const double x = r.player ? 44 : 68, y = top + i * step, wide = w - 136, middle = y + row / 2;
        b.Plate(x, y, wide, row, r.player ? kRed : kWhite, 5, r.player ? 8 : 0);
        b.Slab(x + 5, y + 5, number, row - 10, r.player ? kWhite : place == 1 ? kYellow : place == 2 ? kSilver : place == 3 ? kBronze : kDark);
        b.Text(f, 58, x + 5 + number / 2, middle + 58 * .343, std::to_string(place), r.player ? kRed : place > 3 ? kWhite : kDark, 1, kLean);
        const Ink ink = r.player ? kWhite : kDark;
        const double value = b.Text(f, 44, x + wide - 36, middle + 44 * .343, r.value, ink, 2, kLean, true), room = wide - number - 36 - 28 - 40 - value;
        const double size = Board::Size(f, 37, r.name, room, 29);
        b.Text(f, size, x + number + 34, middle + size * .343, Board::Fitted(f, size, r.name, room), ink, 0, kLean);
    }
    return Picture(b);
}
} // namespace gt2game

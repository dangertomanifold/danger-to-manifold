#include "licence_show.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <exception>

#include "game/audio/audio_device.h"
#include "game/career/garage.h"
#include "game/career/career_state.h"
#include "game/career/events.h"
#include "game/shell/title_options.h"
#include "game_window.h"
#include "gt2formats/car_info.h"
#include "gt2formats/car_params.h"
#include "gt2formats/styling.h"
#include "gt2view/menu_view.h"
#include "gt2view/movie_view.h"
#include "licence_card.h"
#include "page_canvas.h"
#include "page_window.h"
#include "platform/os/keys.h"
#include "showroom_page.h"

namespace gt2game::licence {
using namespace page;
namespace {
constexpr double kPi = 3.14159265358979;
constexpr uint32_t kGoldInk = Rgb(255, 205, 64);
double Clamp(double v) { return std::clamp(v, 0.0, 1.0); }
double Out(double v) { v = 1 - Clamp(v); return 1 - v * v * v; }                                  // quick, then slow
double Over(double v) { v = Clamp(v) - 1; return 1 + 2.4 * v * v * v + 1.4 * v * v; }            // past the mark and back
double Dice(int i, int k) { const double v = std::sin(i * 12.9898 + k * 78.233) * 43758.5453; return v - std::floor(v); }

// Whatever `draw` paints, cut out with its edges: painted once on black and once on white.
template <class F> Sprite Cut(int w, int h, F&& draw) {
    Canvas black, white;
    std::ranges::fill(black.px, Grey(0)), std::ranges::fill(white.px, Grey(255));
    draw(black), draw(white);
    Sprite s{w, h, std::vector<uint32_t>(size_t(w) * size_t(h))};
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            const uint32_t b = black.px[size_t(y) * Canvas::W + size_t(x)], l = white.px[size_t(y) * Canvas::W + size_t(x)];
            const int alpha = std::clamp(255 - (int(l >> 8 & 255) - int(b >> 8 & 255)), 0, 255);
            uint32_t out = uint32_t(alpha) << 24;
            for (int shift : {0, 8, 16}) out |= uint32_t(alpha ? std::min(255, int(b >> shift & 255) * 255 / alpha) : 0) << shift;
            s.px[size_t(y) * size_t(w) + size_t(x)] = out;
        }
    return s;
}
Sprite Glow(int size, double power) { // white, thinner towards the edge
    Sprite s{size, size, std::vector<uint32_t>(size_t(size) * size_t(size))};
    for (int y = 0; y < size; y++)
        for (int x = 0; x < size; x++) {
            const double d = std::hypot(x + .5 - size / 2.0, y + .5 - size / 2.0) / (size / 2.0);
            s.px[size_t(y) * size_t(size) + size_t(x)] = 0xFFFFFF | uint32_t(255 * std::pow(std::max(0.0, 1 - d), power)) << 24;
        }
    return s;
}
Sprite Ray() { // a beam: full at the bottom's middle, gone at the top and the sides
    Sprite s{64, 128, std::vector<uint32_t>(64 * 128)};
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 64; x++) {
            const double up = (128 - y) / 128.0, wide = .12 + .88 * up, side = std::abs(x + .5 - 32) / 32 / wide;
            s.px[size_t(y) * 64 + size_t(x)] = 0xFFFFFF | uint32_t(255 * std::pow(std::max(0.0, 1 - side), 1.2) * (1 - up)) << 24;
        }
    return s;
}
Sprite White() { return {4, 4, std::vector<uint32_t>(16, 0xFFFFFFFF)}; }
Sprite MedalSprite(int medal) { return Cut(150, 150, [&](Canvas& c) { licence_art::Medal(c, medal + 1, 75, 75, 2.2); }); }

enum { kWhite, kGlow, kRay, kCard, kStampMark, kHead, kName, kOpen, kBronze, kSilver, kGold };

// Paper in the air: thrown from (x, y), braked by the air, turning over and over.
void Confetti(std::vector<Piece>& out, double t, int count, int seed, double x, double y, double towards, double wide, double force, std::initializer_list<uint32_t> colours) {
    if (t < 0) return;
    for (int i = seed; i < seed + count; i++) {
        const double angle = towards + (Dice(i, 1) - .5) * wide, speed = force * (.35 + .65 * Dice(i, 2)), drag = 1.5 + Dice(i, 3), fall = 95 + 90 * Dice(i, 4);
        const double way = (1 - std::exp(-drag * t)) / drag;
        Piece p;
        p.sprite = kWhite;
        p.x = x + std::cos(angle) * speed * way + std::sin(t * (2 + 2 * Dice(i, 5)) + i) * 14 * std::min(1.0, t);
        p.y = y + std::sin(angle) * speed * way + fall * (t - way);
        if (p.y > 740 || p.x < -20 || p.x > 1300) continue;
        const double size = 7 + 7 * Dice(i, 6), over = std::cos(t * (5 + 7 * Dice(i, 7)) + i * 2.1);
        p.w = size * 1.5, p.h = std::max(1.2, size * std::abs(over)), p.turn = t * (3 * Dice(i, 8) - 1.5) + i;
        p.colour = Mix(colours.begin()[size_t(i) % colours.size()], over > 0 ? Grey(255) : Grey(0), .18);
        out.push_back(p);
    }
}

// ---- the sounds: everything counted here, nothing recorded
constexpr int kRate = 44100;
struct Track {
    std::vector<float> left, right;
    explicit Track(double seconds) : left(size_t(seconds * kRate)), right(left.size()) {}
    template <class F> void Add(double from, double seconds, double pan, F&& f) { // f(seconds since `from`)
        const size_t start = size_t(from * kRate), end = std::min(left.size(), start + size_t(seconds * kRate));
        for (size_t i = start; i < end; i++) {
            const float v = float(f(double(i - start) / kRate));
            left[i] += v * float(std::min(1.0, 1 - pan)), right[i] += v * float(std::min(1.0, 1 + pan));
        }
    }
    void Swish(double from, double seconds, double loud) {
        double low = 0, band = 0;
        uint32_t noise = 22222;
        Add(from, seconds, 0, [&](double t) {
            noise = noise * 1664525u + 1013904223u;
            const double part = t / seconds, f = 2 * std::sin(kPi * (300 + 2600 * part) / kRate), in = double(noise >> 16) / 32768 - 1;
            const double high = in - low - .5 * band;
            band += f * high, low += f * band;
            return band * loud * std::sin(kPi * part) * part;
        });
    }
    void Thump(double from, double hertz, double loud, double crack) {
        uint32_t noise = 4711;
        double phase = 0;
        Add(from, .7, 0, [&](double t) {
            noise = noise * 1664525u + 1013904223u;
            phase += 2 * kPi * hertz * (.45 + .9 * std::exp(-t * 22)) / kRate;
            return loud * std::sin(phase) * std::exp(-t * 8) + crack * (double(noise >> 16) / 32768 - 1) * std::exp(-t * 70);
        });
    }
    void Bell(double from, double hertz, double loud, double pan = 0) {
        Add(from, 1.6, pan, [&](double t) { return loud * (std::sin(2 * kPi * hertz * t) * std::exp(-t * 4) + .5 * std::sin(2 * kPi * hertz * 2.76 * t) * std::exp(-t * 9) + .25 * std::sin(2 * kPi * hertz * 5.4 * t) * std::exp(-t * 16)); });
    }
    void Brass(double from, double seconds, double hertz, double loud, double pan) { // three saws a little apart, their edge opening and closing
        for (double off : {-.004, 0.0, .0045}) {
            double phase = hertz * off * 40, low = 0;
            Add(from, seconds + .35, pan, [&](double t) {
                phase += hertz * (1 + off) / kRate, phase -= std::floor(phase);
                const double in = Clamp(t / .03), out = Clamp((seconds + .35 - t) / .35), edge = 500 + 3800 * in * std::exp(-t * 1.6);
                low += (2 * phase - 1 - low) * (1 - std::exp(-2 * kPi * edge / kRate));
                return low * loud * in * out;
            });
        }
    }
    std::vector<int16_t> Samples() const {
        std::vector<int16_t> out(left.size() * 2);
        for (size_t i = 0; i < left.size(); i++) out[i * 2] = int16_t(30000 * std::tanh(left[i])), out[i * 2 + 1] = int16_t(30000 * std::tanh(right[i]));
        return out;
    }
};
double Note(int half) { return 261.63 * std::pow(2, half / 12.0); } // from the middle C
} // namespace

Won WonOf(const Centre& card, int grade) {
    Won w;
    w.card = card, w.card.grade = grade, w.name = rl::GradeOf(grade).name;
    w.gold = true;
    for (int i = 0; i < rl::kTests; i++) w.medals[i] = card.rows[grade].medals[i], w.gold = w.gold && w.medals[i] == 3;
    w.next = grade + 1 < rl::kGrades ? rl::GradeOf(grade + 1).name : "";
    return w;
}

Scene::Scene(const Won& won) : won_(won) {
    sprites.resize(kGold + 1);
    sprites[kWhite] = White(), sprites[kGlow] = Glow(128, 1.6), sprites[kRay] = Ray(), sprites[kCard] = CardSprite(won.card);
    const std::string mark = won.gold ? "ALL GOLD" : "PASSED";
    const uint32_t ink = won.gold ? kGoldInk : kTag;
    const int wide = Canvas::Width(font::kLarge, mark) + 56;
    sprites[kStampMark] = Cut(wide, 104, [&](Canvas& c) {
        c.Round(2, 2, wide - 4, 100, 14, Mix(Grey(0), ink, .2)), c.Round(2, 2, wide - 4, 100, 14, ink, 7), c.Round(14, 14, wide - 28, 76, 8, ink, 2);
        c.Text(font::kLarge, wide / 2, 52 - font::kLarge.height / 2, mark, ink, 1);
    });
    const auto line = [&](const font::Font& f, const std::string& text, uint32_t colour) {
        const int w = std::min(Canvas::W, Canvas::Width(f, text) + 8), h = f.height + 8;
        return Cut(w, h, [&](Canvas& c) { c.Text(f, 4, 4, text, colour); });
    };
    sprites[kHead] = line(font::kMedium, "LICENCE EARNED", won.gold ? kGoldInk : kMain);
    sprites[kName] = line(font::kLarge, Capitals(won.name), Grey(255));
    sprites[kOpen] = line(font::kSmall, won.next.empty() ? "The last one. There is nothing above it." : "Now open: " + won.next, kText);
    for (int m = 1; m <= 3; m++) sprites[size_t(kGold - 3 + m)] = MedalSprite(m);
}

std::vector<uint32_t> Scene::Page() const {
    Canvas c;
    const uint32_t light = won_.gold ? Rgb(200, 150, 40) : kMain;
    for (int y = 0; y < Canvas::H; y++)
        for (int x = 0; x < Canvas::W; x++) {
            const double back = std::max(0.0, 1 - std::hypot((x - 330) / 560.0, (y - 330) / 420.0)), spot = std::max(0.0, 1 - std::hypot((x - 945) / 350.0, (y - 430) / 90.0));
            uint32_t p = Mix(kBack, light, back * back * .34);
            c.px[size_t(y) * Canvas::W + size_t(x)] = Mix(p, Grey(210), spot * .3); // the floor under the car
        }
    Footer(c, "{A}Continue");
    return std::move(c.px);
}

std::vector<Piece> Scene::At(double t) const {
    std::vector<Piece> out;
    const auto put = [&](int sprite, double x, double y, double scale = 1, double turn = 0, double alpha = 1, uint32_t colour = 0xFFFFFFFF) {
        if (alpha > 0 && scale > 0) out.push_back({sprite, x, y, sprites[size_t(sprite)].w * scale, sprites[size_t(sprite)].h * scale, turn, std::min(1.0, alpha), colour});
    };
    constexpr double kCardX = 330, kCardY = 330;
    const double after = t - kStamp, shake = after > 0 ? 16 * std::exp(-after * 9) * std::sin(after * 70) : t > kLand ? 7 * std::exp(-(t - kLand) * 12) * std::sin((t - kLand) * 60) : 0;
    if (after > 0) { // light behind the card
        const double on = Clamp(after * 4);
        if (won_.gold) for (int i = 0; i < 12; i++) { // a wheel of beams
            const double a = i * kPi / 6 + t * .22, r = 330;
            out.push_back({kRay, kCardX + std::sin(a) * r, kCardY - std::cos(a) * r, 210, 660, a, .3 * on, kGoldInk});
        }
        put(kGlow, kCardX, kCardY, 7.4, 0, on * (.3 + .05 * std::sin(t * 2.4)), won_.gold ? kGoldInk : kMain);
    }
    // The card: thrown in from the left, turning, a little too large, then flat.
    if (t > .08) {
        const double in = Over((t - .08) / (kLand - .08)), sway = t > kSettled ? .012 * std::sin((t - kSettled) * 1.3) : 0;
        put(kWhite, kCardX + 10 - 900 * (1 - in) + shake, kCardY + 14, 0);
        put(kCard, kCardX - 900 * (1 - in) + shake, kCardY + shake * .5, 1 + .5 * (1 - Out((t - .08) / (kLand - .08))), -.9 * (1 - in) + sway - .03 * Out((t - kLand) * 3));
    }
    // The stamp: from very near down to the paper.
    if (const double down = (t - (kStamp - .16)) / .16; down > 0) {
        const double fall = Clamp(down) * Clamp(down);
        put(kStampMark, kCardX + 120 + shake, kCardY + 96 + shake * .5, 1 + 2.6 * (1 - fall), -.2, .25 + .75 * fall);
    }
    // The words.
    if (after > .25) {
        const double in = Out((after - .25) / .35);
        put(kHead, 945 + 260 * (1 - in), 534, 1, 0, in);
    }
    if (after > .38) {
        const double in = Over((after - .38) / .4);
        put(kName, 945, 590, std::min(1.0, 620.0 / sprites[kName].w) * (1.7 - .7 * in), 0, Clamp((after - .38) / .15));
    }
    for (int i = 0; i < rl::kTests; i++)
        if (const double m = t - kMedals - i * .16; m > 0 && won_.medals[i]) {
            const double x = 330 + (i - 2) * 96, y = 594;
            put(kGlow, x, y, 1.5 * Out(m * 3), 0, .9 * (1 - Clamp(m * 2)));
            put(kGold - 3 + won_.medals[i], x, y, .52 * (1 + 1.2 * (1 - Over(m / .22))));
        }
    if (t > kMedals + 1) put(kOpen, 945, 640, 1, 0, Clamp((t - kMedals - 1) * 3));
    // Paper: from both sides of the card, then from above.
    const uint32_t gold = kGoldInk, silver = Rgb(210, 216, 226), bronze = Rgb(205, 127, 62);
    const auto throws = [&](double from, int count, int seed, double x, double y, double towards, double wide, double force) {
        int best = 0, seen[4]{};
        for (int m : won_.medals) seen[std::clamp(m, 0, 3)]++;
        for (int m = 1; m <= 3; m++) if (seen[m] >= seen[best] || !best) best = seen[m] ? m : best;
        if (won_.gold) Confetti(out, t - from, count, seed, x, y, towards, wide, force, {gold, Rgb(255, 236, 160), gold, Grey(255)});
        else Confetti(out, t - from, count, seed, x, y, towards, wide, force, {best == 3 ? gold : best == 2 ? silver : bronze, kMain, best == 3 ? gold : best == 2 ? silver : bronze, kTag, Grey(255)});
    };
    throws(kStamp, 160, 0, 60, 640, -1.05, .8, 1900), throws(kStamp, 160, 200, 1220, 640, -2.1, .8, 1900), throws(kStamp, 60, 400, kCardX + 120, kCardY + 96, -1.57, 6.2, 900);
    if (won_.gold) throws(kStamp + 1.1, 130, 600, 330, 700, -1.57, .9, 2100), throws(kStamp + 1.7, 130, 800, 950, 700, -1.57, .9, 2100);
    if (won_.gold || won_.next.empty()) // it goes on snowing
        for (int i = 0; i < 90; i++) {
            const double start = kStamp + 1.4 + i * .06, age = t - start;
            if (age < 0) continue;
            const double fall = 120 + 70 * Dice(i, 11), y = std::fmod(age * fall, 800) - 20, over = std::cos(age * (4 + 5 * Dice(i, 12)));
            out.push_back({kWhite, 1280 * Dice(i, 13) + 30 * std::sin(age * 1.6 + i), y, 13, std::max(1.2, 10 * std::abs(over)), age + i, 1, i % 3 ? gold : Grey(255)});
        }
    if (after > -.02 && after < .5) out.push_back({kWhite, 640, 360, 1280, 720, 0, .92 * (1 - Clamp((after + .02) / .5)), 0xFFFFFFFF}); // the flash
    return out;
}

std::vector<int16_t> Scene::Sound() const {
    Track s(won_.gold ? 7.5 : 6);
    s.Swish(.05, .55, .5), s.Thump(kLand, 95, .35, .15);
    s.Swish(kStamp - .3, .3, .5), s.Thump(kStamp, 62, .95, .55);
    const double at = kStamp + .12;
    const auto chord = [&](double from, double seconds, std::initializer_list<int> notes, double loud) {
        int i = 0;
        for (int n : notes) s.Brass(from, seconds, Note(n), loud, (i++ % 2 ? .25 : -.25));
    };
    chord(at, .13, {-5, 0, 4}, .07), chord(at + .17, .13, {-5, 0, 4}, .07), chord(at + .34, .13, {-3, 0, 5}, .07); // ta ta ta
    chord(at + .52, won_.gold ? .7 : 1.6, {-12, -5, 0, 4, 7}, .07);
    if (won_.gold) chord(at + 1.35, .5, {-7, 0, 5, 9}, .065), chord(at + 1.95, 2.2, {-12, -5, 4, 7, 12}, .07);
    for (int i = 0; i < rl::kTests; i++) s.Bell(kMedals + i * .16, Note(12 + (won_.medals[i] == 3 ? 7 : won_.medals[i] == 2 ? 4 : 0) + i), .13, (i - 2) * .2);
    if (won_.gold) for (int i = 0; i < 16; i++) s.Bell(kStamp + 2.2 + i * .09, Note(std::array{12, 16, 19, 24}[size_t(i % 4)] + (i / 8) * 12), .05, i % 2 ? .5 : -.5);
    return s.Samples();
}

MedalDrop::MedalDrop(int medal) : medal_(std::clamp(medal, 1, 3)) { sprites = {White(), Glow(64, 1.6), {}, MedalSprite(medal_)}; }
std::vector<Piece> MedalDrop::At(double t) const {
    constexpr double x = 108, y = 226;
    std::vector<Piece> out;
    if (t >= kEnd) return out;
    const double fall = Clamp(t / kLand), after = t - kLand;
    const uint32_t colour = medal_ == 3 ? kGoldInk : medal_ == 2 ? Rgb(210, 216, 226) : Rgb(205, 127, 62);
    if (after > 0) out.push_back({kGlow, x, y, 520 * Out(after * 2.5), 520 * Out(after * 2.5), 0, .85 * (1 - Clamp(after * 1.8)), colour});
    const double scale = after > 0 ? 1 + .12 * std::exp(-after * 9) * std::cos(after * 38) : 1 + 3.2 * (1 - fall * fall);
    out.push_back({3, x, y, 150 * scale, 150 * scale, (1 - fall) * -.8, Clamp(.2 + fall), 0xFFFFFFFF});
    Confetti(out, after, medal_ == 3 ? 80 : 40, 1000 * medal_, x, y, -1.2, 3.4, medal_ == 3 ? 1100 : 800, {colour, Grey(255), colour, kMain});
    for (Piece& p : out) if (p.sprite == kWhite) p.alpha = 1 - Clamp((t - kEnd + .5) / .5);
    return out;
}
std::vector<int16_t> MedalDrop::Sound() const {
    Track s(2.2);
    s.Swish(0, kLand, .35), s.Thump(kLand, 110, .4, .2);
    for (int i = 0; i <= medal_; i++) s.Bell(kLand + .02 + i * .09, Note(12 + std::array{0, 4, 7, 12}[size_t(i)]), .16, i % 2 ? .3 : -.3);
    return s.Samples();
}

Pieces::Pieces(gt2view::SceneRenderer& renderer, const std::vector<Sprite>& sprites) : renderer_(renderer) {
    uint32_t total = 0;
    for (const Sprite& s : sprites) total += uint32_t(s.px.size());
    constexpr uint32_t kPage = uint32_t(kPageWidth) * kPageHeight, kNear = 1024 * 1024 - kPage; // up to the achievement's window; beyond it is room when no race is loaded
    uint32_t at = gt2view::MovieView::kTexelBase + (total <= kNear ? kPage : 1024 * 1024 + 128 * 1024);
    for (const Sprite& s : sprites) {
        at_.push_back(at), size_.push_back(uint32_t(s.w) | uint32_t(s.h) << 16);
        if (!s.px.empty()) renderer.UploadExternalTexture(at, uint32_t(s.px.size()), s.px.data());
        at += uint32_t(s.px.size());
    }
}
void Pieces::Append(std::vector<gt2view::DrawItem>& items, const std::vector<Piece>& pieces) {
    constexpr uint32_t kVertices = gt2view::SceneRenderer::kProfilerVertexBase, kRoom = 8192 - 6; // the achievement's window has the last six
    const float aspect = renderer_.AspectRatio(), kx = std::min(1.f, (16.f / 9.f) / aspect), ky = std::min(1.f, aspect / (16.f / 9.f));
    std::vector<gt2view::SceneVertex> vertices;
    for (const Piece& p : pieces) {
        if (vertices.size() + 6 > kRoom) break;
        const double c = std::cos(p.turn), s = std::sin(p.turn);
        const uint32_t size = size_[size_t(p.sprite)];
        for (int i : {0, 1, 2, 0, 2, 3}) {
            const double u = i == 1 || i == 2, v = i >= 2, dx = (u - .5) * p.w, dy = (v - .5) * p.h;
            gt2view::SceneVertex o{};
            o.pos[0] = float((p.x + dx * c - dy * s) / kPageWidth * 2 - 1) * kx, o.pos[1] = float((p.y + dx * s + dy * c) / kPageHeight * 2 - 1) * ky, o.pos[2] = 1;
            o.texel[0] = float(u * (size & 0xFFFF)), o.texel[1] = float(v * (size >> 16));
            for (int k = 0; k < 3; k++) o.color[k] = float(p.colour >> (8 * k) & 255) / 255;
            o.coverage = float(p.alpha);
            o.flags = gt2view::kTextured | gt2view::kExternalTexture | gt2view::kReconstructedUi | gt2view::kModelClampU | gt2view::kModelClampV; // filtered, straight alpha
            o.page = at_[size_t(p.sprite)], o.clut = size;
            vertices.push_back(o);
        }
    }
    if (vertices.empty()) return;
    renderer_.SetVertices(kVertices, vertices);
    gt2view::DrawItem item;
    item.firstVertex = kVertices, item.vertexCount = uint32_t(vertices.size());
    item.mvp[0] = item.mvp[5] = item.mvp[10] = item.mvp[15] = 1;
    item.blend = gt2view::kBlendAlpha;
    items.push_back(item);
}

struct Player::Device {
    struct Pcm final : gt2::audio::StreamSource {
        std::vector<int16_t> samples;
        float volume = 1;
        std::atomic<size_t> at{0};
        void MixStream(float* out, size_t frames) override {
            const size_t from = at.load(std::memory_order_relaxed) * 2;
            for (size_t i = 0; i < frames * 2 && from + i < samples.size(); i++) out[i] += float(samples[from + i]) / 32768 * volume;
            at.store(from / 2 + frames, std::memory_order_relaxed);
        }
    } pcm;
    gt2::audio::Mixer mixer;
    gt2::audio::AudioDevice device; // goes first
};
Player::Player(std::vector<int16_t> samples, double volume) : device_(std::make_unique<Device>()) {
    device_->pcm.samples = std::move(samples), device_->pcm.volume = float(volume);
    device_->mixer.SetStream(&device_->pcm);
    std::string error;
    if (volume > 0 && !device_->device.Open(device_->mixer, error)) std::printf("racing licence: no sound: %s\n", error.c_str());
}
Player::~Player() = default;

void PlayWon(GameWindow& window, const gt2::GtfsVolume& vol, const gt2::career::CareerState& s, const gt2::career::CareerData& data, const Won& won) {
    namespace ps = gt2::input::ps1;
    using Clock = std::chrono::steady_clock;
    const PageWindow restore(window);
    auto& renderer = window.Renderer();
    std::fill_n(renderer.clearColor, 3, 0.f);
    window.SetTitle("Racing Licence");
    const Scene scene(won);
    const auto page = scene.Page();
    renderer.UploadExternalTexture(gt2view::MovieView::kTexelBase, uint32_t(page.size()), page.data());
    Pieces pieces(renderer, scene.sprites);
    gt2view::MenuCarView carView(renderer, vol);
    bool shown = false;
    int paint = 0;
    if (const int index = s.garage.currentCar; index >= 0) try { // the player's own car
        const auto& car = gt2::career::GarageCarAt(s.garage, index);
        const auto* body = data.cars.Find(car.modelId);
        paint = body ? std::max(0, int(body->PaintIndex(uint8_t(car.paint)))) : 0;
        shown = carView.Use(car.modelId, true, gt2::LookOf(data.tables, car.config));
        if (shown) carView.SetStance(gt2::CarStanceOf(data.tables, car.config));
    } catch (const std::exception& e) {
        std::printf("racing licence: the car cannot be shown: %s\n", e.what());
    }
    const Player sound(scene.Sound(), gt2::shell::OptionValue(s, gt2::shell::kSfxVolume) / 255.0);
    window.ResetPacing();
    const auto start = Clock::now();
    double skipped = 0;
    while (window.BeginFrame()) {
        const double t = std::chrono::duration<double>(Clock::now() - start).count() + skipped;
        if (window.Pressed(gt2::keys::kReturn) || window.PadPressed(ps::kCross) || LeavePressed(window)) {
            if (t >= Scene::kSettled) break;
            skipped += Scene::kSettled - t; // the first press only hurries it
        }
        auto items = PageItems(renderer, float(std::min(1.0, t * 2.5)));
        if (shown && t > Scene::kStamp) {
            auto view = ShowroomView(renderer.AspectRatio(), int(2300 + (t - Scene::kStamp) * 120) & 4095, {650, 116, 590, 350});
            view.H = int16_t(view.H * .82); // a long car fits from the side as well
            carView.Append(items, view, paint, float(renderer.AspectRatio()), false);
        }
        pieces.Append(items, scene.At(t));
        window.EndFrame(items, {}, std::chrono::nanoseconds(16'683'333));
    }
}
} // namespace gt2game::licence

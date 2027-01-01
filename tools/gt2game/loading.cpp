#include "loading.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string_view>
#include <vector>

#include "game_window.h"
#include "gt2formats/translate.h"
#include "gt2formats/png_reader.h"
#include "gt2view/movie_view.h"
#include "page_canvas.h"
#include "page_window.h"

namespace gt2game {
namespace {
using Clock = std::chrono::steady_clock;
std::filesystem::path logPath;
bool running = false;
Clock::time_point started, last;
std::string line;

// "Did you know": what can be done in this game, one card for each wait. They come in the order of the list, over the runs of the program too.
struct Card { const char *id, *base64; };
constexpr Card kCards[] = {
#include "loading_cards.inc"
};
constexpr Card kPolishCards[] = {
#include "loading_cards_pl.inc"
};
static_assert(std::size(kCards) == std::size(kPolishCards));
std::vector<uint8_t> Decode(std::string_view text) {
    std::vector<uint8_t> out;
    out.reserve(text.size() / 4 * 3);
    uint32_t bits = 0;
    int n = 0;
    for (const char c : text) {
        const int v = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1;
        if (v < 0) break;
        bits = bits << 6 | uint32_t(v), n += 6;
        if (n >= 8) n -= 8, out.push_back(uint8_t(bits >> n));
    }
    return out;
}
size_t NextCard() { // its number is kept beside the loading times; without a folder only in memory
    static size_t next = 0;
    const auto path = logPath.empty() ? logPath : logPath.parent_path() / "did-you-know.txt";
    if (!path.empty()) if (size_t kept = 0; std::ifstream(path) >> kept) next = kept;
    const size_t card = next % std::size(kCards);
    next = card + 1;
    if (!path.empty()) std::ofstream(path) << next << '\n';
    return card;
}
bool PutPicture(page::Canvas& c, const char* base64) {
    const gt2::PngImage png = gt2::DecodePng(Decode(base64));
    if (png.width != page::Canvas::W || png.height != page::Canvas::H) return false;
    for (size_t i = 0; i < c.px.size(); i++) c.px[i] = page::Rgb(png.rgba[i * 4], png.rgba[i * 4 + 1], png.rgba[i * 4 + 2]);
    return true;
}
void PutMark(page::Canvas& c) { // the name of the game, where there is no card
    static constexpr const char* kMark =
#include "loading_mark.inc"
        ;
    try {
        PutPicture(c, kMark);
    } catch (const std::exception& e) {
        std::printf("loading: no mark (%s)\n", e.what());
    }
}
void Present(GameWindow& window, const page::Canvas& c) {
    auto& renderer = window.Renderer();
    float clear[3];
    std::copy_n(renderer.clearColor, 3, clear);
    std::fill_n(renderer.clearColor, 3, 0.f); // beside the picture in a window that is not 16:9
    renderer.UploadExternalTexture(gt2view::MovieView::kTexelBase, uint32_t(c.px.size()), c.px.data());
    window.EndFrame(PageItems(renderer), {}, std::chrono::nanoseconds(16'683'333));
    std::copy_n(clear, 3, renderer.clearColor);
}
// The card a little smaller than the screen, in a blue frame with a soft light around it; its own stripe and foot are left out.
void Framed(page::Canvas& c) {
    constexpr int kFromX = 8, kFromW = page::Canvas::W - kFromX, kFromH = 608; // of the card
    constexpr int kX = 72, kY = 40, kW = page::Canvas::W - 2 * kX, kH = (kW * kFromH + kFromW / 2) / kFromW;
    constexpr double kRound = 20, kBorder = 3;
    const std::vector<uint32_t> card = c.px;
    const auto steps = [](int from, int size, int to, int limit) { // four neighbours for each pixel of a side (Catmull-Rom)
        struct Step { int at[4]; double part[4]; };
        std::vector<Step> out(static_cast<size_t>(to));
        for (int i = 0; i < to; i++) {
            const double at = from + (i + .5) * size / to - .5, t = at - std::floor(at);
            const double part[] = {((-.5 * t + 1) * t - .5) * t, (1.5 * t - 2.5) * t * t + 1, ((-1.5 * t + 2) * t + .5) * t, (.5 * t - .5) * t * t};
            for (int k = 0; k < 4; k++) out[size_t(i)].at[k] = std::clamp(int(std::floor(at)) + k - 1, from, limit), out[size_t(i)].part[k] = part[k];
        }
        return out;
    };
    const auto across = steps(kFromX, kFromW, kW, page::Canvas::W - 1), down = steps(0, kFromH, kH, kFromH - 1);
    std::vector<float> rows(size_t(kW) * kFromH * 3);
    for (int y = 0; y < kFromH; y++)
        for (int x = 0; x < kW; x++)
            for (int s = 0; s < 3; s++) {
                double v = 0;
                for (int k = 0; k < 4; k++) v += across[size_t(x)].part[k] * (card[size_t(y) * page::Canvas::W + size_t(across[size_t(x)].at[k])] >> s * 8 & 255);
                rows[(size_t(y) * kW + size_t(x)) * 3 + size_t(s)] = float(v);
            }
    for (int y = 0; y < page::Canvas::H; y++) {
        const double t = double(y) / page::Canvas::H;
        const uint32_t back = page::Rgb(int(13 - 5 * t), int(16 - 7 * t), int(26 - 11 * t));
        for (int x = 0; x < page::Canvas::W; x++) {
            uint32_t& d = c.px[size_t(y) * page::Canvas::W + size_t(x)];
            const double qx = std::abs(x + .5 - kX - kW / 2.) - kW / 2. + kRound, qy = std::abs(y + .5 - kY - kH / 2.) - kH / 2. + kRound;
            const double far = std::hypot(std::max(qx, 0.), std::max(qy, 0.)) + std::min(std::max(qx, qy), 0.) - kRound; // from the frame's outer edge
            d = far > 0 ? page::Mix(back, page::kMain, .30 * std::exp(-far / 12)) : back;
            if (far < 1 - kBorder) {
                const int u = std::clamp(x - kX, 0, kW - 1), v = std::clamp(y - kY, 0, kH - 1);
                int rgb[3];
                for (int s = 0; s < 3; s++) {
                    double sum = 0;
                    for (int k = 0; k < 4; k++) sum += down[size_t(v)].part[k] * rows[(size_t(down[size_t(v)].at[k]) * kW + size_t(u)) * 3 + size_t(s)];
                    rgb[s] = std::clamp(int(sum + .5), 0, 255);
                }
                d = page::Rgb(rgb[0], rgb[1], rgb[2]);
            }
            const double line = std::clamp(.5 - far, 0., 1.) * std::clamp(far + kBorder + .5, 0., 1.);
            if (line > 0) d = page::Mix(d, page::kMain, line);
        }
    }
}
bool PutCard(page::Canvas& c) {
    try {
        const size_t number = NextCard();
        const Card& card = gt2::lang::Current() == gt2::lang::Language::kPolish ? kPolishCards[number] : kCards[number];
        if (!PutPicture(c, card.base64)) return false;
        std::printf("loading: card %s\n", card.id);
        return true;
    } catch (const std::exception& e) { // the wait goes on without it
        std::printf("loading: no card (%s)\n", e.what());
        return false;
    }
}
double Since(Clock::time_point t) { return std::chrono::duration<double>(Clock::now() - t).count(); }
} // namespace

void SetLoadingLog(const std::filesystem::path& path) { logPath = path; }

void ShowLoading(GameWindow& window, const std::string& title) {
    running = true, line = title, started = last = Clock::now();
    if (!window.BeginFrame()) return;
    page::Canvas c;
    if (PutCard(c)) {
        Framed(c);
        const bool wide = page::Canvas::Width(page::font::kLarge, title) > 900; // what is loading, under the frame
        c.Text(wide ? page::font::kMedium : page::font::kLarge, 76, wide ? 638 : 627, title, page::kWhite);
        c.Text(page::font::kMedium, page::Canvas::W - 76, 638, "Loading...", page::kCoin, 2);
    } else {
        PutMark(c);
        c.Text(page::font::kMedium, page::Canvas::W / 2, 450, title, page::kWhite, 1);
        c.Text(page::font::kSmall, page::Canvas::W / 2, 494, "Loading...", page::Raw(190), 1);
    }
    Present(window, c);
}

void ShowMark(GameWindow& window) {
    page::Canvas c;
    PutMark(c);
    c.Text(page::font::kSmall, page::Canvas::W / 2, 450, "Loading...", page::Raw(190), 1);
    Present(window, c);
}

void LoadingMark(const char* what) {
    if (!running) return;
    line += std::string(", ") + what + page::Format(" %.1f s", Since(last));
    last = Clock::now();
}

void LoadingDone() {
    if (!running) return;
    running = false;
    line += page::Format(", first picture %.1f s, together %.1f s", Since(last), Since(started));
    std::printf("loading: %s\n", line.c_str());
    if (!logPath.empty()) std::ofstream(logPath, std::ios::app) << line << '\n';
}

} // namespace gt2game

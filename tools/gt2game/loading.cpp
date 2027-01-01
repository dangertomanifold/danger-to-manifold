#include "loading.h"

#include <algorithm>
#include <chrono>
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
        c.Box(8, 610, page::Canvas::W - 8, page::Canvas::H - 610, page::Rgb(9, 10, 16)); // the foot: what is loading
        c.Box(8, 610, page::Canvas::W - 8, 2, page::Rgb(44, 52, 74));
        const std::string wait = "Loading...";
        const bool wide = page::Canvas::Width(page::font::kLarge, title) > 900;
        c.Text(wide ? page::font::kMedium : page::font::kLarge, 53, wide ? 646 : 635, title, page::kText);
        c.Text(page::font::kMedium, page::Canvas::W - 48, 646, wait, page::kMain, 2);
    } else {
        PutMark(c);
        c.Text(page::font::kMedium, page::Canvas::W / 2, 450, title, page::kText, 1);
        c.Text(page::font::kSmall, page::Canvas::W / 2, 494, "Loading...", page::kDim, 1);
    }
    Present(window, c);
}

void ShowMark(GameWindow& window) {
    page::Canvas c;
    PutMark(c);
    c.Text(page::font::kSmall, page::Canvas::W / 2, 450, "Loading...", page::kDim, 1);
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

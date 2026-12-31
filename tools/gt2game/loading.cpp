#include "loading.h"

#include <chrono>
#include <cstdio>
#include <fstream>

#include "game_window.h"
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
double Since(Clock::time_point t) { return std::chrono::duration<double>(Clock::now() - t).count(); }
} // namespace

void SetLoadingLog(const std::filesystem::path& path) { logPath = path; }

void ShowLoading(GameWindow& window, const std::string& title) {
    running = true, line = title, started = last = Clock::now();
    if (!window.BeginFrame()) return;
    page::Canvas c;
    c.Text(page::font::kMedium, page::Canvas::W / 2, 316, title, page::kText, 1);
    c.Text(page::font::kSmall, page::Canvas::W / 2, 364, "Loading...", page::kOrange, 1);
    auto& renderer = window.Renderer();
    renderer.UploadExternalTexture(gt2view::MovieView::kTexelBase, uint32_t(c.px.size()), c.px.data());
    window.EndFrame(PageItems(renderer), {}, std::chrono::nanoseconds(16'683'333));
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

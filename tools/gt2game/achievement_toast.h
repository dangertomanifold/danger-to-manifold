#pragma once
// Announces a new achievement, or says a line from a film (game/career/movie_lines.h), over whatever the window shows, in the middle, at the top or (a line) at the bottom: the race's corners have their own figures.
#include <chrono>
#include <vector>

#include "achievements_page.h"
#include "wheel_feel_page.h"
#include "game/career/achievements.h"
#include "game/career/movie_lines.h"
#include "gt2view/hud.h"
#include "line_sticker.h"
#include "gt2view/movie_view.h"

namespace gt2game {
class AchievementToast {
public:
    // Adds the window to the frame's list; false when there is nothing to show.
    bool Append(gt2view::SceneRenderer& r, std::vector<gt2view::DrawItem>& items) {
        using Clock = std::chrono::steady_clock;
        const auto now = Clock::now();
        shown_ += std::min<Clock::duration>(now - last_, std::chrono::milliseconds(100)), last_ = now; // a loading screen stands still: that does not count
        if (id_ == kLine && results_ != gt2::career::lines::onResults) shown_ = std::max<Clock::duration>(shown_, std::chrono::milliseconds(kFor - 250)); // the results have their own
        results_ = gt2::career::lines::onResults;
        if (id_ < 0 || shown_ >= std::chrono::milliseconds(kFor)) {
            const auto next = gt2::career::feats::Take();
            gt2::input::wheel::Notice notice; // a racing wheel came or went
            const int H = int(r.Extent().height), W = int(r.Extent().width);
            id_ = next ? *next : gt2::input::wheel::TakeNotice(notice) ? kWheel : -1;
            if (id_ < 0 && W > 0 && H > 0)
                if (auto words = gt2::career::lines::TakeComment(); words || (words = Film())) {
                    id_ = kLine, shown_ = {};
                    const auto board = LineSticker(*words, std::clamp(std::min(W / 1920., H / 1080.), .5, 1.333));
                    w_ = board.W, h_ = board.H;
                    r.UploadExternalTexture(kTexels, uint32_t(board.px.size()), board.px.data());
                }
            if (id_ < 0) return false;
            shown_ = {};
            if (id_ != kLine) {
            w_ = kToastW, h_ = kToastH;
            const auto pixels = id_ == kWheel ? DrawWheelToast(notice) : DrawAchievementToast(id_, gt2::career::feats::Unlocked());
            r.UploadExternalTexture(kTexels, uint32_t(pixels.size()), pixels.data());
            }
        }
        const int W = int(r.Extent().width), H = int(r.Extent().height);
        if (W <= 0 || H <= 0) return false;
        const auto ms = [](auto d) { return float(std::chrono::duration<double, std::milli>(d).count()); };
        const float in = std::min({1.f, ms(shown_) / 250, (kFor - ms(shown_)) / 250}), ease = 1 - (1 - in) * (1 - in);
        const float unit = std::min(float(H) / 800, float(W) / 1000), fit = std::min(float(W) / 1920, float(H) / 1080), w = id_ == kLine ? float(kStickerW) * fit : kToastW * unit, h = id_ == kLine ? float(kStickerH) * fit : kToastH * unit, left = std::round((float(W) - w) / 2), top = std::round(id_ == kLine ? float(H) - ease * (h + 8 * fit) : 34 * unit - (1 - ease) * (h + 34 * unit)); // a line stands at the bottom: the mirror and the results stay clear
        std::vector<gt2view::SceneVertex> vertices;
        for (int i : {0, 1, 2, 0, 2, 3}) {
            const float u = i == 1 || i == 2 ? 1.f : 0.f, v = i >= 2 ? 1.f : 0.f;
            gt2view::SceneVertex o{};
            o.pos[0] = (left + u * w) / float(W) * 2 - 1, o.pos[1] = (top + v * h) / float(H) * 2 - 1, o.pos[2] = 1;
            o.texel[0] = u * float(w_), o.texel[1] = v * float(h_);
            o.color[0] = o.color[1] = o.color[2] = 1;
            o.flags = gt2view::kTextured | gt2view::kExternalTexture | gt2view::kReconstructedUi | gt2view::kModelClampU | gt2view::kModelClampV; // filtered, straight alpha
            o.page = kTexels, o.clut = uint32_t(w_) | uint32_t(h_) << 16;
            vertices.push_back(o);
        }
        r.SetVertices(kVertices, vertices);
        gt2view::DrawItem item;
        item.firstVertex = kVertices, item.vertexCount = 6;
        item.mvp[0] = item.mvp[5] = item.mvp[10] = item.mvp[15] = 1;
        item.blend = gt2view::kBlendAlpha;
        items.push_back(item);
        return true;
    }

private:
    static std::optional<std::string> Film() {
        const auto line = gt2::career::lines::Take();
        return line ? std::optional<std::string>(gt2::career::lines::Text(*line)) : std::nullopt;
    }
    static constexpr int kFor = 5000, kWheel = 1 << 20, kLine = 1 << 21;
    // Of the movies' store: above our pages (1280 x 720), below the race's gauges and the title's labels. The profiler's last vertices.
    static constexpr uint32_t kTexels = gt2view::MovieView::kTexelBase + 1024 * 1024, kVertices = gt2view::SceneRenderer::kProfilerVertexBase + 8192 - 6;
    static_assert(kTexels + uint32_t(kStickerW * 1.333 + 1) * uint32_t(kStickerH * 1.333 + 1) <= gt2view::Hud::kTyreTexelBase);
    int results_ = 0;
    int id_ = -1, w_ = kToastW, h_ = kToastH; // the picture's size
    std::chrono::steady_clock::time_point last_{};
    std::chrono::steady_clock::duration shown_{};
};
} // namespace gt2game

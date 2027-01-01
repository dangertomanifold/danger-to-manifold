#pragma once
// Announces a new achievement over whatever the window shows, at the top in the middle: the race's corners have their own figures.
#include <chrono>
#include <vector>

#include "achievements_page.h"
#include "wheel_feel_page.h"
#include "game/career/achievements.h"
#include "gt2view/movie_view.h"

namespace gt2game {
class AchievementToast {
public:
    // Adds the window to the frame's list; false when there is nothing to show.
    bool Append(gt2view::SceneRenderer& r, std::vector<gt2view::DrawItem>& items) {
        using Clock = std::chrono::steady_clock;
        const auto now = Clock::now();
        if (id_ < 0 || now >= until_) {
            const auto next = gt2::career::feats::Take();
            gt2::input::wheel::Notice notice; // a racing wheel came or went
            id_ = next ? *next : gt2::input::wheel::TakeNotice(notice) ? kWheel : -1;
            if (id_ < 0) return false;
            from_ = now, until_ = now + std::chrono::milliseconds(kFor);
            const auto pixels = id_ == kWheel ? DrawWheelToast(notice) : DrawAchievementToast(id_, gt2::career::feats::Unlocked());
            r.UploadExternalTexture(kTexels, uint32_t(pixels.size()), pixels.data());
        }
        const int W = int(r.Extent().width), H = int(r.Extent().height);
        if (W <= 0 || H <= 0) return false;
        const auto ms = [](auto d) { return float(std::chrono::duration<double, std::milli>(d).count()); };
        const float in = std::min({1.f, ms(now - from_) / 250, ms(until_ - now) / 250}), ease = 1 - (1 - in) * (1 - in);
        const float unit = std::min(float(H) / 800, float(W) / 1000), w = kToastW * unit, h = kToastH * unit, left = std::round((float(W) - w) / 2), top = std::round(34 * unit - (1 - ease) * (h + 34 * unit));
        std::vector<gt2view::SceneVertex> vertices;
        for (int i : {0, 1, 2, 0, 2, 3}) {
            const float u = i == 1 || i == 2 ? 1.f : 0.f, v = i >= 2 ? 1.f : 0.f;
            gt2view::SceneVertex o{};
            o.pos[0] = (left + u * w) / float(W) * 2 - 1, o.pos[1] = (top + v * h) / float(H) * 2 - 1, o.pos[2] = 1;
            o.texel[0] = u * kToastW, o.texel[1] = v * kToastH;
            o.color[0] = o.color[1] = o.color[2] = 1;
            o.flags = gt2view::kTextured | gt2view::kExternalTexture | gt2view::kReconstructedUi | gt2view::kModelClampU | gt2view::kModelClampV; // filtered, straight alpha
            o.page = kTexels, o.clut = uint32_t(kToastW) | uint32_t(kToastH) << 16;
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
    static constexpr int kFor = 5000, kWheel = 1 << 20;
    // Of the movies' store: above our pages (1280 x 720), below the race's gauges and the title's labels. The profiler's last vertices.
    static constexpr uint32_t kTexels = gt2view::MovieView::kTexelBase + 1024 * 1024, kVertices = gt2view::SceneRenderer::kProfilerVertexBase + 8192 - 6;
    int id_ = -1;
    std::chrono::steady_clock::time_point from_{}, until_{};
};
} // namespace gt2game

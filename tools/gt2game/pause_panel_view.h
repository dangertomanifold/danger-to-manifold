#pragma once
// Puts the pause's menu and the tables after the finish (pause_panel.h) into the picture of a race. Not in a headset and not with
// GT2_OLD_COLOURS=1: there the disc's own bars stay (gt2::raceui).
#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <vector>

#include "gt2formats/translate.h"
#include "gt2formats/ui_colours.h"
#include "gt2view/movie_view.h"
#include "gt2view/race_overlay_screens.h"
#include "pause_panel.h"
#include "rally_board.h"

namespace gt2game {
inline PausePanel PausePanelOf(const gt2::raceui::PauseMenu& m) {
    using Menu = gt2::raceui::PauseMenu;
    const auto tr = [](const char* text) { return std::string(gt2::lang::TrAs("hud:", text)); };
    PausePanel p;
    p.selected = m.selection;
    if (!m.page.empty()) { // the gauges: "Size: 80%", the last row goes back
        p.title = tr("GAUGES");
        for (size_t i = 0; i < m.page.size(); i++) {
            const std::string& s = m.page[i];
            const size_t at = s.find(": ");
            p.rows.push_back(at == s.npos ? PausePanel::Row{s, {}, PauseIcon::kNone} : PausePanel::Row{s.substr(0, at), s.substr(at + 2), PauseIcon::kNone});
        }
        p.rows.front().icon = PauseIcon::kGauges, p.rows.back().icon = PauseIcon::kBack;
        return p;
    }
    p.title = tr("PAUSED");
    p.rows.assign(size_t(m.Rows()), {});
    p.rows.front() = {std::string(gt2::lang::TrAs("pause:", "Continue")), {}, PauseIcon::kResume};
    p.rows.back() = {tr("Exit"), {}, PauseIcon::kExit};
    if (m.photo) p.rows[size_t(m.RowOf(Menu::kPhoto))] = {tr("Photo mode"), {}, PauseIcon::kPhoto};
    if (m.gauges) p.rows[size_t(m.RowOf(Menu::kGauges))] = {tr("Gauges"), {}, PauseIcon::kGauges};
    if (m.menu) p.rows[size_t(m.RowOf(Menu::kMenu))] = {tr("Game Menu"), {}, PauseIcon::kMenu};
    return p;
}
inline ResultPanel ResultPanelOf(const gt2::raceui::RaceEndTable& t) {
    const auto tr = [](const std::string& text) { return std::string(gt2::lang::TrAs("hud:", text)); };
    std::string title = t.title;
    for (char& c : title) if (c >= 'a' && c <= 'z') c = char(c - 32);
    ResultPanel p{t.winner ? tr("PLAYER " + std::to_string(t.winner) + " WINS!") : tr(title), t.first, t.cars, {}};
    for (const auto& r : t.rows) p.rows.push_back({r.name, tr(r.value), r.player || (t.winner && p.rows.empty())});
    return p;
}

class PausePanelView {
public:
    static bool Used(bool headset) { return !headset && !gt2::ui::Old(); }
    void Hide() { pause_.reset(), result_.reset(); } // another page may take the texels
    void Append(gt2view::SceneRenderer& r, std::vector<gt2view::DrawItem>& items, const PausePanel& p) {
        result_.reset();
        const double scale = Scale(r);
        if (!pause_ || !(*pause_ == p) || scale != scale_ || Lost()) Send(r, DrawPausePanel(p, scale)), pause_ = p, scale_ = scale;
        const bool gauges = !p.rows.front().value.empty(); // their page stands above the gauges, which show every change
        Quads(r, items, gauges ? .3f : .47f, !gauges);
    }
    void Append(gt2view::SceneRenderer& r, std::vector<gt2view::DrawItem>& items, const ResultPanel& p) {
        pause_.reset();
        const double scale = std::min(Scale(r), 1.35); // within 2048 x 1280, the words of the race stand behind it (hud.h)
        if (!result_ || !(*result_ == p) || scale != scale_ || Lost()) Send(r, DrawResultPanel(p, scale)), result_ = p, scale_ = scale;
        Quads(r, items, .46f, true);
    }

private:
    // In a race the store of the menus' large pictures is free; they come back by themselves.
    static constexpr uint32_t kTexels = gt2view::SceneRenderer::kHdMenuTexelBase;
    static double Scale(gt2view::SceneRenderer& r) { return std::clamp(std::min(double(r.Extent().height) / 1080, double(r.Extent().width) / 1440), .3, 1.6); }
    void Send(gt2view::SceneRenderer& r, PanelPicture p) {
        w_ = p.w, h_ = p.h;
        p.px.push_back(0x8820100Bu); // one more, for the shade over the race
        r.UploadExternalTexture(kTexels, uint32_t(p.px.size()), p.px.data());
        r.MarkHdPictureUploaded(), mine_ = ++rally::pages;
    }
    bool Lost() const { return mine_ != rally::pages; } // the Game Menu took the place
    void Quads(gt2view::SceneRenderer& r, std::vector<gt2view::DrawItem>& items, float middle, bool shade) const {
        const float W = float(r.Extent().width), H = float(r.Extent().height);
        if (W <= 0 || H <= 0) return;
        const float fit = std::min({1.f, W * .97f / float(w_), H * .97f / float(h_)}) * std::max(1.f, std::min(H / 1080, W / 1440) / float(scale_));
        const float w = std::round(float(w_) * fit), h = std::round(float(h_) * fit);
        const float left = std::round((W - w) / 2), top = std::round(std::clamp(H * middle - h / 2, H * .02f, std::max(H * .02f, H * .99f - h)));
        std::vector<gt2view::SceneVertex> vertices;
        const auto quad = [&](float x0, float y0, float x1, float y1, uint32_t texels, int tw, int th) {
            for (int i : {0, 1, 2, 0, 2, 3}) {
                const float u = i == 1 || i == 2 ? 1.f : 0.f, v = i >= 2 ? 1.f : 0.f;
                gt2view::SceneVertex o{};
                o.pos[0] = (x0 + u * (x1 - x0)) / W * 2 - 1, o.pos[1] = (y0 + v * (y1 - y0)) / H * 2 - 1, o.pos[2] = 1;
                o.texel[0] = u * float(tw), o.texel[1] = v * float(th);
                o.color[0] = o.color[1] = o.color[2] = 1;
                o.flags = gt2view::kTextured | gt2view::kExternalTexture | gt2view::kReconstructedUi | gt2view::kModelClampU | gt2view::kModelClampV;
                o.page = texels, o.clut = uint32_t(tw) | uint32_t(th) << 16;
                vertices.push_back(o);
            }
        };
        if (shade) quad(0, 0, W, H, kTexels + uint32_t(w_) * uint32_t(h_), 1, 1);
        quad(left, top, left + w, top + h, kTexels, w_, h_);
        constexpr uint32_t kVertices = gt2view::SceneRenderer::kProfilerVertexBase + 8192 - 18; // before the achievement's window
        r.SetVertices(kVertices, vertices);
        gt2view::DrawItem item;
        item.firstVertex = kVertices, item.vertexCount = uint32_t(vertices.size());
        item.mvp[0] = item.mvp[5] = item.mvp[10] = item.mvp[15] = 1;
        item.blend = gt2view::kBlendAlpha;
        items.push_back(item);
    }
    double scale_ = 0;
    uint32_t mine_ = 0;
    std::optional<PausePanel> pause_;
    std::optional<ResultPanel> result_;
    int w_ = 1, h_ = 1;
};
} // namespace gt2game

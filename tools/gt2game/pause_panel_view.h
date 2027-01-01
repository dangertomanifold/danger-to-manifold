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
        if (!pause_ || !(*pause_ == p)) Send(r, DrawPausePanel(p)), pause_ = p;
        Quad(r, items, p.rows.front().value.empty() ? .43f : .3f); // the gauges' page stands above the gauges, which show every change
    }
    void Append(gt2view::SceneRenderer& r, std::vector<gt2view::DrawItem>& items, const ResultPanel& p) {
        pause_.reset();
        if (!result_ || !(*result_ == p)) Send(r, DrawResultPanel(p)), result_ = p;
        Quad(r, items, .43f);
    }

private:
    void Send(gt2view::SceneRenderer& r, const PanelPicture& p) {
        w_ = p.w, h_ = p.h;
        r.UploadExternalTexture(gt2view::MovieView::kTexelBase, uint32_t(p.px.size()), p.px.data()); // our pages' place
    }
    void Quad(gt2view::SceneRenderer& r, std::vector<gt2view::DrawItem>& items, float middle) const {
        const float W = float(r.Extent().width), H = float(r.Extent().height);
        if (W <= 0 || H <= 0) return;
        const float unit = std::min(H / kPanelScreen, W * .94f / float(w_)), w = std::round(float(w_) * unit), h = std::round(float(h_) * unit);
        const float left = std::round((W - w) / 2), top = std::round(std::max(H * .03f, H * middle - h / 2));
        std::vector<gt2view::SceneVertex> vertices;
        for (int i : {0, 1, 2, 0, 2, 3}) {
            const float u = i == 1 || i == 2 ? 1.f : 0.f, v = i >= 2 ? 1.f : 0.f;
            gt2view::SceneVertex o{};
            o.pos[0] = (left + u * w) / W * 2 - 1, o.pos[1] = (top + v * h) / H * 2 - 1, o.pos[2] = 1;
            o.texel[0] = u * float(w_), o.texel[1] = v * float(h_);
            o.color[0] = o.color[1] = o.color[2] = 1;
            o.flags = gt2view::kTextured | gt2view::kExternalTexture | gt2view::kReconstructedUi | gt2view::kModelClampU | gt2view::kModelClampV;
            o.page = gt2view::MovieView::kTexelBase, o.clut = uint32_t(w_) | uint32_t(h_) << 16;
            vertices.push_back(o);
        }
        constexpr uint32_t kVertices = gt2view::SceneRenderer::kProfilerVertexBase + 8192 - 12; // before the achievement's window
        r.SetVertices(kVertices, vertices);
        gt2view::DrawItem item;
        item.firstVertex = kVertices, item.vertexCount = 6;
        item.mvp[0] = item.mvp[5] = item.mvp[10] = item.mvp[15] = 1;
        item.blend = gt2view::kBlendAlpha;
        items.push_back(item);
    }
    std::optional<PausePanel> pause_;
    std::optional<ResultPanel> result_;
    int w_ = 1, h_ = 1;
};
} // namespace gt2game

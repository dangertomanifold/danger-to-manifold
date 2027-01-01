#pragma once
// A full-screen page of ours over the menus: the window's state around it and its picture as draw items.
#include <algorithm>
#include <vector>

#include "game_window.h"
#include "gt2view/movie_view.h"

namespace gt2game {
constexpr int kPageWidth = 1280, kPageHeight = 720;

struct PageWindow { // the menus' window state around the page
    GameWindow& w;
    bool native, input;
    float clear[3];
    explicit PageWindow(GameWindow& window) : w(window), native(w.NativeMenuEnabled()), input(w.PageInput()) {
        std::copy_n(w.Renderer().clearColor, 3, clear);
        w.EnableNativeMenu(false);
        w.EnablePageInput(true);
        w.BlockMenuInputUntilRelease();
    }
    ~PageWindow() {
        w.EnableNativeMenu(native);
        w.EnablePageInput(input);
        w.BlockMenuInputUntilRelease();
        std::copy_n(clear, 3, w.Renderer().clearColor);
        w.ResetPacing();
    }
};

inline std::vector<gt2view::DrawItem> PageItems(gt2view::SceneRenderer& r, float light = 1) { // the picture fitted into the window, 16:9
    const float aspect = r.AspectRatio(), kx = std::min(1.f, (16.f / 9.f) / aspect), ky = std::min(1.f, aspect / (16.f / 9.f));
    constexpr float w = kPageWidth, h = kPageHeight;
    const float corners[4][4] = {{-kx, -ky, 0, 0}, {kx, -ky, w, 0}, {kx, ky, w, h}, {-kx, ky, 0, h}};
    std::vector<gt2view::SceneVertex> vertices;
    for (int i : {0, 1, 2, 0, 2, 3}) {
        gt2view::SceneVertex v{};
        v.pos[0] = corners[i][0], v.pos[1] = corners[i][1], v.pos[2] = 0; // behind the 3D car (reversed Z)
        v.texel[0] = corners[i][2], v.texel[1] = corners[i][3];
        v.color[0] = v.color[1] = v.color[2] = light;
        v.flags = gt2view::kTextured | gt2view::kExternalTexture;
        v.page = gt2view::MovieView::kTexelBase;
        v.clut = uint32_t(kPageWidth) | uint32_t(kPageHeight) << 16;
        vertices.push_back(v);
    }
    r.SetVertices(gt2view::MovieView::kVertexBase, vertices);
    gt2view::DrawItem item;
    item.firstVertex = gt2view::MovieView::kVertexBase, item.vertexCount = 6;
    item.mvp[0] = item.mvp[5] = item.mvp[10] = item.mvp[15] = 1;
    return {item};
}
} // namespace gt2game

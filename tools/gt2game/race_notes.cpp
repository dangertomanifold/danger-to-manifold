#include "race_notes.h"

#include <chrono>

#include "game_window.h"
#include "gt2view/movie_view.h"
#include "page_window.h"
#include "platform/os/keys.h"

namespace gt2game {
void RunRaceNotes(GameWindow& window, const std::string& car, const gt2::wear::Wear& before, const gt2::wear::Wear& after, const gt2::dyno::Parts& parts, double km, double clock, const std::vector<std::string>& notes, const gt2::chassis::Wear* chassisBefore, const gt2::chassis::Wear* chassis, const gt2::chassis::Kit* kit) {
    namespace ps = gt2::input::ps1;
    namespace keys = gt2::keys;
    const auto pixels = DrawRaceNotes(car, before, after, parts, km, clock, notes, chassisBefore, chassis, kit);
    const PageWindow restore(window);
    auto& renderer = window.Renderer();
    std::fill_n(renderer.clearColor, 3, 0.f);
    renderer.UploadExternalTexture(gt2view::MovieView::kTexelBase, uint32_t(pixels.size()), pixels.data());
    while (window.BeginFrame()) {
        const auto press = [&](int key, uint16_t button) { return window.Pressed(key) || window.PadPressed(button); };
        const bool leave = LeavePressed(window) || press(keys::kReturn, ps::kCross);
        window.EndFrame(PageItems(renderer), {}, std::chrono::nanoseconds(16'683'333));
        if (leave) break;
    }
}
} // namespace gt2game

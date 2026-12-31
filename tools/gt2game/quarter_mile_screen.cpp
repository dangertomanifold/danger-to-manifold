#include <chrono>
#include <utility>

#include "game_window.h"
#include "menu_shortcuts.h"
#include "page_window.h"
#include "platform/os/keys.h"
#include "quarter_mile.h"

namespace gt2game::quarter {
namespace {
void ShowBoard(GameWindow& window, const Slip& slip) {
    namespace ps = gt2::input::ps1;
    auto& renderer = window.Renderer();
    const int last = std::max(0, int(slip.board.size()) - kBoardRows);
    int first = std::clamp(slip.place - kBoardRows / 2, 0, last), held = 0, shown = -1;
    window.BlockMenuInputUntilRelease();
    while (window.BeginFrame()) {
        const int way = int(window.KeyHeld(gt2::keys::kDown) || window.PadHeld(ps::kDown)) - int(window.KeyHeld(gt2::keys::kUp) || window.PadHeld(ps::kUp));
        held = way ? held + 1 : 0;
        if (held == 1 || (held > 20 && held % 3 == 0)) first += way;
        first += kBoardRows * (int(window.KeyPressed(gt2::keys::kPageDown) || window.PadPressed(ps::kR1)) - int(window.KeyPressed(gt2::keys::kPageUp) || window.PadPressed(ps::kL1)));
        first = std::clamp(first, 0, last);
        if (first != shown) {
            const auto pixels = DrawBoard(slip, shown = first);
            renderer.UploadExternalTexture(gt2view::MovieView::kTexelBase, uint32_t(pixels.size()), pixels.data());
        }
        const bool leave = LeavePressed(window);
        window.EndFrame(PageItems(renderer), {}, std::chrono::nanoseconds(16'683'333));
        if (leave) break;
    }
    window.BlockMenuInputUntilRelease();
}
} // namespace

bool ShowSlip(GameWindow& window, const Slip& slip) {
    const PageWindow restore(window);
    auto& renderer = window.Renderer();
    std::fill_n(renderer.clearColor, 3, 0.f);
    window.SetTitle("Quarter mile");
    const auto pixels = DrawSlip(slip);
    const auto upload = [&] { renderer.UploadExternalTexture(gt2view::MovieView::kTexelBase, uint32_t(pixels.size()), pixels.data()); };
    upload();
    while (window.BeginFrame()) {
        const bool again = window.Pressed(gt2::keys::kReturn) || window.PadPressed(gt2::input::ps1::kCross), back = LeavePressed(window, false);
        const bool board = window.KeyPressed('Y') || window.PadPressed(gt2::input::ps1::kTriangle);
        window.EndFrame(PageItems(renderer), {}, std::chrono::nanoseconds(16'683'333));
        if (back) return false;
        if (again) return true;
        if (board) ShowBoard(window, slip), upload();
    }
    return false;
}

bool ShowDuelSlip(GameWindow& window, const DuelSlip& slip) {
    const PageWindow restore(window);
    auto& renderer = window.Renderer();
    std::fill_n(renderer.clearColor, 3, 0.f);
    window.SetTitle("Drag race");
    const auto pixels = DrawDuelSlip(slip);
    renderer.UploadExternalTexture(gt2view::MovieView::kTexelBase, uint32_t(pixels.size()), pixels.data());
    while (window.BeginFrame()) {
        const bool again = window.Pressed(gt2::keys::kReturn) || window.PadPressed(gt2::input::ps1::kCross), back = LeavePressed(window);
        window.EndFrame(PageItems(renderer), {}, std::chrono::nanoseconds(16'683'333));
        if (back) return false;
        if (again) return true;
    }
    return false;
}

Asked ChooseRival(GameWindow& window, const Field& field, Choice& choice) {
    namespace ps = gt2::input::ps1;
    const PageWindow restore(window);
    auto& renderer = window.Renderer();
    std::fill_n(renderer.clearColor, 3, 0.f);
    window.SetTitle("Quarter mile");
    const int last = int(field.rivals.size()) - 1;
    choice.rival = std::clamp(choice.rival, 0, last);
    int held = 0;
    bool dirty = true;
    while (window.BeginFrame()) {
        const int way = int(window.KeyHeld(gt2::keys::kDown) || window.PadHeld(ps::kDown)) - int(window.KeyHeld(gt2::keys::kUp) || window.PadHeld(ps::kUp));
        held = way ? held + 1 : 0;
        if (held == 1 || (held > 20 && held % 5 == 0)) choice.rival = std::clamp(choice.rival + way, 0, last), dirty |= way != 0;
        if (const int side = int(window.Pressed(gt2::keys::kRight) || window.PadPressed(ps::kRight)) - int(window.Pressed(gt2::keys::kLeft) || window.PadPressed(ps::kLeft)))
            choice.Drives() = Who(std::clamp(int(choice.Drives()) + side, 0, int(Who::kDriver))), dirty = true;
        if (std::exchange(dirty, false)) {
            const auto pixels = DrawRivals(field, choice);
            renderer.UploadExternalTexture(gt2view::MovieView::kTexelBase, uint32_t(pixels.size()), pixels.data());
        }
        const bool start = window.Pressed(gt2::keys::kReturn) || window.PadPressed(ps::kCross), back = LeavePressed(window, false);
        const bool other = window.KeyPressed('Y') || window.PadPressed(ps::kTriangle);
        window.EndFrame(PageItems(renderer), {}, std::chrono::nanoseconds(16'683'333));
        if (back) return Asked::kBack;
        if (start) return Asked::kStart;
        if (other) return Asked::kOthers;
    }
    return Asked::kBack;
}
} // namespace gt2game::quarter

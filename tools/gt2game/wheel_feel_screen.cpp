// The racing wheel's pages in the window (wheel_feel_page.h). Over a race they take the place F10 uses there.
#include <cstdlib>
#include <utility>

#include "game_window.h"
#include "gt2view/movie_view.h"
#include "menu_shortcuts.h"
#include "pc_overlay.h"
#include "platform/input/ps1_pad.h"
#include "wheel_feel_page.h"

namespace gt2game {
namespace w = gt2::input::wheel;
namespace ps = gt2::input::ps1;
namespace keys = gt2::keys;
namespace {
std::vector<gt2view::DrawItem> Shown(GameWindow& window, const std::vector<uint32_t>* fresh, bool race) {
    const uint32_t texels = gt2view::MovieView::kTexelBase + (race ? 0 : 2048 * 1024);
    auto& r = window.Renderer();
    if (fresh) r.UploadExternalTexture(texels, uint32_t(fresh->size()), fresh->data());
    const float aspect = r.AspectRatio(), kx = std::min(1.f, 16.f / 9.f / aspect), ky = std::min(1.f, aspect / (16.f / 9.f));
    std::vector<gt2view::SceneVertex> vertices;
    for (int i : {0, 1, 2, 0, 2, 3}) {
        const bool right = i == 1 || i == 2, low = i >= 2;
        gt2view::SceneVertex v{};
        v.pos[0] = right ? kx : -kx, v.pos[1] = low ? ky : -ky, v.pos[2] = 1;
        v.texel[0] = right ? float(page::Canvas::W) : 0, v.texel[1] = low ? float(page::Canvas::H) : 0;
        v.color[0] = v.color[1] = v.color[2] = 1;
        v.flags = gt2view::kTextured | gt2view::kExternalTexture | gt2view::kReconstructedUi | gt2view::kModelClampU | gt2view::kModelClampV;
        v.page = texels, v.clut = uint32_t(page::Canvas::W) | uint32_t(page::Canvas::H) << 16;
        vertices.push_back(v);
    }
    r.SetVertices(gt2view::MovieView::kVertexBase, vertices);
    gt2view::DrawItem item;
    item.firstVertex = gt2view::MovieView::kVertexBase, item.vertexCount = 6;
    item.mvp[0] = item.mvp[5] = item.mvp[10] = item.mvp[15] = 1;
    return {item};
}
struct BlackBehind {
    GameWindow& window;
    float clear[3];
    explicit BlackBehind(GameWindow& w) : window(w) { std::copy_n(w.Renderer().clearColor, 3, clear), std::fill_n(w.Renderer().clearColor, 3, 0.f); }
    ~BlackBehind() { std::copy_n(clear, 3, window.Renderer().clearColor); }
};
const w::DeviceState* Online(GameWindow& window, const std::string& id) {
    for (const auto& d : window.Input().Wheel().Devices()) if (d.online && d.id == id) return &d;
    return nullptr;
}
std::string Saved() {
    try { w::SaveSettings(); return {}; }
    catch (const std::exception& e) { return std::string("Not saved: ") + e.what(); }
}
WheelLive LiveOf(GameWindow& window, std::vector<float>& trial, int& trying) {
    auto& rig = window.Input().Wheel();
    WheelLive live;
    live.state = rig.Current(), live.status = rig.Status();
    if (const auto* d = Online(window, w::Config().axes[w::Steering].device)) live.name = w::DeviceName(*d);
    if (trying > 0) {
        if (--trying % 2 == 0) trial.push_back(rig.OutputForce());
        if (trial.size() > 180) trial.erase(trial.begin());
    }
    live.trying = trying > 0, live.force = live.trying ? trial : rig.ForceHistory();
    return live;
}
bool KeyboardHints() { return page::controls == page::Controls::kKeyboard; }
}

bool WheelsWork() {
#ifdef _WIN32
    return true;
#else
    return std::getenv("GT2_TEST_WHEEL") != nullptr;
#endif
}

bool ShowWheelSetup(GameWindow& window, bool offer, bool race) {
    auto& rig = window.Input().Wheel();
    auto& config = w::Config();
    const BlackBehind black(window);
    std::string name = "Steering wheel";
    if (const auto* d = w::NewWheel(config, rig.Devices())) name = w::DeviceName(*d), config.asked = d->id, Saved();
    else if (const auto* own = Online(window, config.axes[w::Steering].device)) name = w::DeviceName(*own);
    const w::Settings before = config;
    w::QuickSetup setup;
    if (!offer) setup.Start(rig.Devices());
    rig.Learn(true);
    page::Canvas base, shown;
    std::vector<float> trial;
    int trying = 0, step = -1;
    float progress = -1;
    WheelLive last;
    bool saved = false, drawn = false;
    while (!window.Closed() && window.BeginFrame()) {
        rig.Stop();
        const bool done = !offer && setup.At() == w::QuickSetup::Done;
        // While the wheel's buttons are being learned they press nothing here.
        const uint16_t wheel = done ? uint16_t(0) : rig.MenuButtons();
        const auto pad = [&](uint16_t b) { return window.PadPressed(b) && !(wheel & b); };
        const bool yes = window.KeyPressed(keys::kReturn) || pad(ps::kCross), no = window.KeyPressed(keys::kEscape) || window.KeyPressed(keys::kBack) || pad(ps::kSquare) || pad(ps::kCircle);
        if (no) break;
        if (offer) {
            if (yes) offer = false, drawn = false, setup.Start(rig.Devices());
        } else if (done) {
            if (yes) { saved = Saved().empty(); break; }
        } else {
            if (yes) setup.Skip(rig.Devices());
            setup.Sample(rig.Devices());
            if (setup.At() == w::QuickSetup::Done) { // tried out before it is saved
                if (!setup.ApplyTo(config, rig.Devices())) break;
                window.BlockMenuInputUntilRelease();
            }
        }
        const WheelLive live = LiveOf(window, trial, trying);
        const bool now = done; // from the next frame on: the wheel is read with its new settings first
        bool fresh = false;
        if (!drawn || step != int(setup.At()) || std::abs(progress - setup.Progress()) > .004f || (now && !(live == last))) {
            DrawWheelSetup(shown, name, setup, offer, KeyboardHints());
            if (now) WheelFeelPage::Live(shown, live, config);
            fresh = true, drawn = now == (setup.At() == w::QuickSetup::Done), step = int(setup.At()), progress = setup.Progress(), last = live;
        }
        window.EndFrame(Shown(window, fresh ? &shown.px : nullptr, race), {}, std::chrono::nanoseconds(16'683'333));
    }
    rig.Learn(false);
    if (!saved && !offer) { const auto asked = config.asked; config = before, config.asked = asked; }
    rig.Stop(), window.BlockMenuInputUntilRelease(), window.ResetPacing();
    return saved;
}

void ShowWheelFeel(GameWindow& window, bool race) {
    auto& rig = window.Input().Wheel();
    auto& config = w::Config();
    const BlackBehind black(window);
    WheelFeelPage list(config);
    page::Canvas base, shown;
    std::vector<float> trial;
    WheelLive last;
    int held = 0, trying = 0;
    bool dirty = true, keyboard = KeyboardHints(), first = true;
    while (!window.Closed() && window.BeginFrame()) {
        rig.Stop();
        if (LeavePressed(window, false)) break;
        const auto pressed = [&](int key, uint16_t b) { return window.Pressed(key) || window.PadPressed(b); };
        const auto down = [&](int key, uint16_t b) { return window.KeyHeld(key) || (window.Pad().buttons & b); };
        int side = int(pressed(keys::kRight, ps::kRight)) - int(pressed(keys::kLeft, ps::kLeft)), move = int(pressed(keys::kDown, ps::kDown)) - int(pressed(keys::kUp, ps::kUp));
        const int holds = int(down(keys::kRight, ps::kRight)) - int(down(keys::kLeft, ps::kLeft)), walks = int(down(keys::kDown, ps::kDown)) - int(down(keys::kUp, ps::kUp));
        held = holds || walks ? held + 1 : 0;
        if (held > 22 && held % 4 == 0) side = holds, move = walks;
        if (move) list.Move(move), dirty = true;
        if (side && list.Change(side)) dirty = true, list.Say(Saved());
        if (pressed(keys::kReturn, ps::kCross)) {
            dirty = true;
            const auto usual = [&] {
                const auto* d = Online(window, config.axes[w::Steering].device);
                w::UsualFeel(config, d ? w::DriveOf(*d) : w::Drive::Unknown);
                config.lockDegrees = 0, config.invertForce = false, config.countersteer = config.tractionControl = 0, config.crunch = true;
                for (int a = 0; a < w::AxisCount; a++) config.axes[size_t(a)].deadzone = a == w::Steering ? 0 : 2, config.axes[size_t(a)].saturation = config.axes[size_t(a)].curve = 100;
            };
            switch (list.Press()) {
            case WheelFeelPage::Ask::None: list.Say(Saved()); break;
            case WheelFeelPage::Ask::Setup: if (ShowWheelSetup(window, false, race)) list.Build(), list.Say("Saved. Have a good drive!"); break;
            case WheelFeelPage::Ask::Automatic: w::ResetAutomatic(config), list.Build(), list.Say("The game sets the wheel up by itself again"), Saved(); break;
            case WheelFeelPage::Ask::Buttons: ShowWheelDevices(window), list.Build(); break;
            case WheelFeelPage::Ask::Usual: usual(), list.Build(), list.Say("Normal settings are back"), Saved(); break;
            }
            first = true;
        }
        if (list.Effect() >= 0 && (window.Pressed(keys::kTab) || window.PadPressed(ps::kTriangle))) {
            rig.Try(w::MixerSource(list.Effect())), trial.clear(), trying = 84;
            dirty = true;
            if (!rig.Current().ready) list.Say("Connect the wheel first");
            else if (!config.feedback) list.Say("Turn force feedback on first");
        }
        if (keyboard != KeyboardHints()) keyboard = !keyboard, dirty = true;
        const WheelLive live = LiveOf(window, trial, trying);
        bool fresh = false;
        if (std::exchange(dirty, false)) list.Draw(base, keyboard), base.cursor[0] = -1, first = true;
        if (first || (!(live == last) && window.Field() % 2 == 0)) shown.px = base.px, WheelFeelPage::Live(shown, live, config), last = live, fresh = true, first = false;
        window.EndFrame(Shown(window, fresh ? &shown.px : nullptr, race), {}, std::chrono::nanoseconds(16'683'333));
    }
    rig.Stop(), window.BlockMenuInputUntilRelease(), window.ResetPacing();
}
} // namespace gt2game

#pragma once
// SAVE and LOAD on the world map: one question over the menus, with the game being played beside the one on the memory card.
// The card is the title's (slot 1); its other files (replays, ghosts) stay as they are.
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>

#include "game/career/career_state.h"
#include "game/menu/menu_runtime.h"
#include "menu_shortcuts.h"
#include "page_canvas.h"
#include "page_window.h"
#include "parts_screen.h"
#include "platform/os/keys.h"

namespace gt2game {
struct SaveQuestion {
    struct Game { uint32_t days = 0; int32_t money = 0, cars = 0; };
    bool load = false, yes = false;
    Game now;
    std::optional<Game> card;
    std::string error, done; // `error`: the card cannot be read or written; `done`: it is over
    static Game Of(const gt2::career::CareerState& s) { return {s.record.days, s.garage.money, s.garage.count}; }
    bool Possible() const { return error.empty() && (!load || card); }
};

inline std::vector<uint32_t> DrawSaveQuestion(const SaveQuestion& q) {
    using namespace page;
    Canvas c;
    const auto &small = font::kSmall, &medium = font::kMedium;
    constexpr int kMiddle = Canvas::W / 2, kW = 440, kGap = 60, kLeft = kMiddle - kW - kGap / 2, kY = 190, kH = 220;
    Header(c, q.load ? "Load Game" : "Save Game", "Memory card", -1);
    const auto game = [&](int x, const std::string& title, const std::optional<SaveQuestion::Game>& g, bool lit) {
        Panel(c, x, kY, kW, kH, lit);
        c.Text(medium, x + kW / 2, kY + 22, title, lit ? kOrange : kDim, 1);
        if (!g) return c.Text(small, x + kW / 2, kY + 120, "No saved game", kDim, 1);
        const std::pair<const char*, std::string> rows[] = {{"Days", Thousands(int(g->days))}, {"Money", "$" + Thousands(g->money)}, {"Cars", Thousands(g->cars)}};
        for (int i = 0; i < 3; i++) c.Text(small, x + 50, kY + 86 + i * 38, rows[i].first, kDim), c.Text(small, x + kW - 50, kY + 86 + i * 38, rows[i].second, kText, 2);
    };
    game(kLeft, "Now", q.now, !q.load);
    game(kLeft + kW + kGap, "On the card", q.card, q.load);
    const auto say = [&](const std::string& line, const std::string& more, uint32_t colour) {
        c.Text(medium, kMiddle, 448, line, colour, 1), c.Text(small, kMiddle, 506, more, kText, 1);
    };
    if (!q.done.empty()) say(q.done, "", kGood), Footer(c, "{A}continue");
    else if (!q.error.empty()) say(q.load ? "The game cannot be loaded" : "The game was not saved", q.error, kBad), Footer(c, "{X}back");
    else if (!q.Possible()) say("There is no saved game", "Save your game first.", kOrange), Footer(c, "{X}back");
    else {
        if (q.load) say("Load the saved game?", "Everything since your last save will be lost.", kOrange);
        else say("Save your game?", q.card ? "It replaces the saved game on the card." : "This will be the first saved game on the card.", kOrange);
        Pill(c, kMiddle - 200, 564, 180, 50, "YES", q.yes), Pill(c, kMiddle + 20, 564, 180, 50, "NO", !q.yes);
        Footer(c, "{S}choose     {A}accept     {X}back");
    }
    return std::move(c.px);
}

// True when `state` has become the card's game: the menus start again with it.
inline bool RunSaveQuestion(GameWindow& window, const gt2::career::CareerSave& save, gt2::career::CareerState& state, const std::string& path, bool load, const PartsShopSound& sound) {
    namespace ps = gt2::input::ps1;
    namespace keys = gt2::keys;
    namespace career = gt2::career;
    SaveQuestion q;
    q.load = load, q.yes = !load, q.now = SaveQuestion::Of(state);
    const auto read = [&]() -> std::optional<career::CareerSave> {
        if (path.empty()) throw std::runtime_error("There is no memory card.");
        if (!std::filesystem::exists(path)) return std::nullopt;
        career::CareerSave s;
        try { s = career::LoadCareer(path); } catch (const std::exception& e) {
            std::printf("save page: %s\n", e.what());
            if (!load) return std::nullopt; // a card without a game yet; a broken one refuses the save itself
            if (std::string(e.what()).starts_with("no ")) return std::nullopt;
            throw std::runtime_error("The memory card cannot be read.");
        }
        if (!s.CrcOk()) throw std::runtime_error("The saved game is damaged.");
        return s;
    };
    try {
        if (const auto s = read()) q.card = SaveQuestion::Of(s->state);
    } catch (const std::exception& e) {
        if (load || path.empty()) q.error = e.what(); // over a damaged one a good one may be saved
    }
    const PageWindow restore(window);
    auto& renderer = window.Renderer();
    std::fill_n(renderer.clearColor, 3, 0.f);
    bool dirty = true, loaded = false;
    while (window.BeginFrame()) {
        const auto press = [&](int key, uint16_t button) { return window.Pressed(key) || window.PadPressed(button); };
        const bool open = q.Possible() && q.done.empty();
        if (open && (press(keys::kLeft, ps::kLeft) ? !q.yes : press(keys::kRight, ps::kRight) && q.yes)) q.yes = !q.yes, dirty = true, sound.effect(gt2::menu::kSoundListMove);
        const bool accept = press(keys::kReturn, ps::kCross), back = LeavePressed(window);
        if (dirty) {
            const auto pixels = DrawSaveQuestion(q);
            renderer.UploadExternalTexture(gt2view::MovieView::kTexelBase, uint32_t(pixels.size()), pixels.data());
            dirty = false;
        }
        sound.field();
        window.EndFrame(PageItems(renderer), {}, std::chrono::nanoseconds(16'683'333));
        if (back || (accept && (!open || !q.yes))) {
            sound.effect(gt2::menu::kSoundBack);
            break;
        }
        if (!accept) continue;
        try {
            if (load) {
                const auto s = read();
                if (!s) throw std::runtime_error("There is no saved game on the card.");
                state = s->state;
                std::printf("save page: loaded %s (day %u, money %d, %d car(s))\n", path.c_str(), state.record.days, state.garage.money, state.garage.count);
                loaded = true;
            } else {
                career::SaveCareer(path, save);
                const auto s = read();
                if (!s || !career::CareerStatesEqual(s->state, state)) throw std::runtime_error("The card does not hold what was written.");
                q.card = q.now, q.done = "Game saved";
                std::printf("save page: saved to %s\n", path.c_str());
            }
            sound.effect(gt2::menu::kSoundAccept);
        } catch (const std::exception& e) {
            std::printf("save page: %s\n", e.what());
            q.error = e.what();
            sound.effect(gt2::menu::kSoundBuzzer);
        }
        if (loaded) break;
        dirty = true;
    }
    return loaded;
}
} // namespace gt2game

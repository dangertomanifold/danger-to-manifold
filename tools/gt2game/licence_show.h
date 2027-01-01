#pragma once
// What is played when something is won in the Racing Licence: a whole licence (its card flies in, the stamp comes down, confetti, the
// player's car under the light) and, in a second, the medal of one lap. Pictures, movement and sound are made here.
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "gt2view/scene_renderer.h"
#include "racing_licence.h"

namespace gt2 { class GtfsVolume; }

namespace gt2game {
class GameWindow;
namespace licence {

struct Piece { int sprite = 0; double x = 0, y = 0, w = 0, h = 0, turn = 0, alpha = 1; uint32_t colour = 0xFFFFFFFF; }; // centre, on the 1280 x 720 page; turn in radians

struct Won {
    Centre card;                  // as the centre shows it, with the new grade
    std::string name, next;       // "International C"; what is open now
    int medals[rl::kTests]{};
    bool gold = false;            // all of them
};
Won WonOf(const Centre& card, int grade);

// The licence's scene at any moment.
class Scene {
public:
    explicit Scene(const Won& won);
    static constexpr double kLand = .62, kStamp = 1.35, kMedals = 2.0, kSettled = 3.2; // seconds
    std::vector<Piece> At(double seconds) const;
    std::vector<uint32_t> Page() const;       // behind it all, 1280 x 720
    std::vector<int16_t> Sound() const;       // 44.1 kHz stereo
    std::vector<Sprite> sprites;
private:
    Won won_;
};

// The medal of a lap, over the page after it.
class MedalDrop {
public:
    explicit MedalDrop(int medal);
    static constexpr double kLand = .28, kEnd = 1.6;
    std::vector<Piece> At(double seconds) const;
    std::vector<int16_t> Sound() const;
    std::vector<Sprite> sprites;
private:
    int medal_;
};

// Sprites in the renderer and pieces as one draw item. `first`: the first texel after the page's own.
class Pieces {
public:
    Pieces(gt2view::SceneRenderer& renderer, const std::vector<Sprite>& sprites);
    void Append(std::vector<gt2view::DrawItem>& items, const std::vector<Piece>& pieces);
private:
    gt2view::SceneRenderer& renderer_;
    std::vector<uint32_t> at_, size_;
};
class Player { // a sound of ours, once; silent where there is no device
public:
    Player(std::vector<int16_t> samples, double volume);
    ~Player();
private:
    struct Device;
    std::unique_ptr<Device> device_;
};
void PlayWon(GameWindow& window, const gt2::GtfsVolume& vol, const gt2::career::CareerState& s, const gt2::career::CareerData& data, const Won& won); // until the player goes on
} // namespace licence
} // namespace gt2game

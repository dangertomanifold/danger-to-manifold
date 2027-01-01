#pragma once
// The drift contest: a minute and a half on any course, alone, always with the Street physics. A slide earns
// points for its angle and its speed, and the longer it is held the more they are multiplied. Its points are banked once the
// car grips again; a spin, a wall or the grass takes them away. Everything that decides about points is in Rules.
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace gt2::sim { class RaceSim; }

namespace gt2game {
class GameWindow;
namespace drift {

struct Rules {
    double seconds = 90;                             // a run, from the green light
    double fromAngle = 10, fullAngle = 30, mostAngle = 55; // degrees: a slide begins, earns once the points, earns no more
    double spinAngle = 110;                          // further round it is a spin
    double fromSpeed = 30, fullSpeed = 80, mostSpeed = 200; // km/h, the same
    double rate = 100;                               // points a second at the full angle and speed
    std::array<double, 4> longer{2, 5, 9, 14};       // seconds of sliding after which the points count x2, x3, x4, x5
    double hold = 1;                                 // seconds without a slide until it is banked: time to change direction
    int least = 50;                                  // a slide worth less is not mentioned
};

struct Result {
    int points = 0, best = 0;                        // all of them, and the best single slide
    double angle = 0, longest = 0, sliding = 0;      // of the banked slides: the largest angle, the longest and all their seconds
    int slides = 0, lost = 0;
};

// Follows one run. Step after every step of the race.
class Judge {
public:
    struct Sample { double angle = 0, kmh = 0; bool wall = false, off = false; };
    enum class News { kNone, kBanked, kSpin, kWall, kOff };
    explicit Judge(const Rules& rules = {}) : rules_(rules) {}
    void Step(const Sample& at, double dt);
    void End() { Bank(); }                           // a slide over the end still counts
    bool Done() const { return time_ >= rules_.seconds; }
    double Left() const { return rules_.seconds - time_; }
    const Result& Total() const { return total_; }
    // The slide that is running.
    bool Sliding() const { return chain_.points > 0; }
    int Points() const { return int(chain_.points); }
    int Times() const;
    double Angle() const { return angle_; }          // now, without its side
    // What happened to the last one, for two seconds.
    News Last() const { return since_ < 2 ? news_ : News::kNone; }
    int LastPoints() const { return newsPoints_; }
private:
    void Bank();
    void Lose(News why);
    Rules rules_;
    Result total_;
    struct Chain { double points = 0, seconds = 0, angle = 0, gap = 0; } chain_;
    double time_ = 0, angle_ = 0, since_ = 1e9;
    News news_ = News::kNone;
    int newsPoints_ = 0;
};

// A judge that watches car 0 of a race.
class Contest {
public:
    explicit Contest(int record = 0, const Rules& rules = {}) : judge(rules), record(record) {}
    void After(const gt2::sim::RaceSim& race);
    bool Over() const { return after_ > 75; }        // the time is up, and the player has seen it
    bool Started() const { return started_; }
    std::vector<uint32_t> Board() const;             // the display's banner
    std::string BoardKey() const;                    // changes with what it shows
    Judge judge;
    int record = 0;                                  // the best on this course before
private:
    bool started_ = false, loose_ = false;           // loose: a dirt course, where the grass is no fault
    int after_ = 0;
    double kmh_ = 0;
};

// The page after a run (drift_page.cpp).
struct Card {
    std::string car, course;
    Result result;
    int power = 0;
    int before = 0;                                  // the car's own best on this course, 0 = none
    struct Place { std::string car; int points = 0, best = 0; double angle = 0; uint32_t day = 0; int power = 0; };
    std::vector<Place> board;                        // the best runs on this course, at most kBoard
    int place = -1;                                  // this run's in the board
    std::string trouble;
};
inline constexpr size_t kBoard = 100;
inline constexpr int kBoardRows = 12;                // seen at once
std::vector<uint32_t> DrawCard(const Card& card);    // 1280 x 720
std::vector<uint32_t> DrawBoard(const Card& card, int first);
bool ShowCard(GameWindow& window, const Card& card); // true = run again
} // namespace drift
} // namespace gt2game

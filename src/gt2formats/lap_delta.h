#pragma once
// The live difference to the best lap: the lap's clock at every ten metres of the course, kept for each course and car.
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace gt2 {

class LapDelta {
public:
    static constexpr double kStep = 10; // metres
    // `file`: where the best lap is kept, empty = for this race only.
    void Start(double courseMetres, std::filesystem::path file = {});
    // Once a step: the lap counter, the way from the line, the lap's clock. `lastLapMs` = the official time of the lap
    // recorded last (used when the counter goes up), `own` = the player drives.
    void Step(int lap, double metres, int32_t lapMs, int32_t lastLapMs, bool own);
    // Seconds behind (+) or ahead of (-) the best lap at this point; none without a best lap and before the line.
    std::optional<double> Difference() const { return difference_; }
    int32_t BestMs() const { return best_.empty() ? -1 : best_.back(); }

private:
    void Finish(int32_t ms);
    void Load();
    void Save() const;
    double length_ = 0;
    std::filesystem::path file_;
    std::vector<int32_t> best_, now_; // ms at 0, 10, 20... metres; best_ ends with the lap's time
    int lap_ = -1;
    size_t filled_ = 0;
    bool late_ = false;
    bool whole_ = false; // from the line on, without a gap, driven by the player
    std::optional<double> difference_;
};

} // namespace gt2

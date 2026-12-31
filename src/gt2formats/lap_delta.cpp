#include "gt2formats/lap_delta.h"

#include <algorithm>
#include <cmath>
#include <fstream>

namespace gt2 {
namespace {
constexpr double kReach = 150; // metres: a longer jump in one step is not driving
constexpr int32_t kLateLine = 15000; // ms
constexpr int32_t kLongest = 60 * 60 * 1000;
}

void LapDelta::Start(double courseMetres, std::filesystem::path file) {
    *this = {};
    length_ = courseMetres;
    file_ = std::move(file);
    if (length_ < 5 * kStep) { length_ = 0; return; }
    now_.assign(size_t(length_ / kStep) + 1, 0);
    Load();
}

void LapDelta::Step(int lap, double metres, int32_t lapMs, int32_t lastLapMs, bool own) {
    if (length_ <= 0) return;
    if (lap != lap_) {
        if (lap == lap_ + 1 && whole_ && double(filled_) * kStep > length_ - kReach) Finish(lastLapMs);
        lap_ = lap, filled_ = 0, whole_ = true, late_ = false;
        difference_.reset();
    }
    // On the grid the cars stand before the line: nothing counts until it is crossed.
    if (filled_ == 0 && metres > kReach) { difference_.reset(); return; }
    if (metres < 0 || metres > length_ || lapMs < 0) return;
    // Some grids are a long way before the line, and the first lap's official clock runs from the start of the race.
    if (filled_ == 0 && lapMs > kLateLine) late_ = true;
    if (late_) return;
    whole_ = whole_ && own;
    const double front = double(filled_) * kStep;
    if (metres > front + kReach) whole_ = false;
    for (; filled_ < now_.size() && double(filled_) * kStep <= metres; filled_++) {
        // the clock at the mark, between the last mark and here
        const double from = filled_ ? double(filled_ - 1) * kStep : 0, before = filled_ ? now_[filled_ - 1] : 0;
        const double part = metres > from ? (double(filled_) * kStep - from) / (metres - from) : 1;
        now_[filled_] = int32_t(std::lround(before + (lapMs - before) * std::clamp(part, 0.0, 1.0)));
    }
    if (best_.empty()) return;
    const size_t mark = std::min(size_t(metres / kStep), best_.size() - 2);
    const double at = double(mark) * kStep, next = mark + 2 == best_.size() ? length_ : at + kStep;
    const double there = best_[mark] + (best_[mark + 1] - best_[mark]) * std::clamp((metres - at) / std::max(.1, next - at), 0.0, 1.0);
    difference_ = (lapMs - there) / 1000;
}

void LapDelta::Finish(int32_t ms) {
    if (ms <= 0 || ms > kLongest || (!best_.empty() && ms >= best_.back())) return;
    std::vector<int32_t> marks(now_.begin(), now_.begin() + ptrdiff_t(filled_));
    while (marks.size() < now_.size()) { // the last metres were crossed within the step over the line
        const double from = double(marks.size() - 1) * kStep;
        marks.push_back(int32_t(marks.back() + (ms - marks.back()) * kStep / (length_ - from)));
    }
    for (int32_t& mark : marks) mark = std::min(mark, ms);
    marks.push_back(ms);
    best_ = std::move(marks);
    Save();
}

void LapDelta::Load() {
    if (file_.empty()) return;
    std::ifstream in(file_);
    std::string format;
    size_t count = 0;
    if (!(in >> format >> count) || format != "lap-1" || count != now_.size() + 1) return; // no lap yet, or another layout of the course
    std::vector<int32_t> marks(count);
    int32_t before = 0;
    for (int32_t& mark : marks) {
        if (!(in >> mark) || mark < before || mark > kLongest) return;
        before = mark;
    }
    best_ = std::move(marks);
}

void LapDelta::Save() const {
    if (file_.empty()) return;
    std::error_code error;
    std::filesystem::create_directories(file_.parent_path(), error);
    std::ofstream out(file_, std::ios::trunc);
    out << "lap-1 " << best_.size();
    for (const int32_t mark : best_) out << ' ' << mark;
    out << '\n';
}

} // namespace gt2

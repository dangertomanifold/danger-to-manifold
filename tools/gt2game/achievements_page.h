#pragma once
// The achievements (game/career/achievements.h) behind My Home: a page of cards by category, 1280 x 720, and the window that announces a new one.
#include <cstdint>
#include <vector>

namespace gt2game {
class AchievementsPage {
public:
    AchievementsPage(int money, int days) : money_(money), days_(days) {}
    bool Category(int by);
    bool Move(int by); // by rows
    int Category() const { return category_; }
    int Top() const { return top_; }
    std::vector<uint32_t> Draw() const;

private:
    int Rows() const;
    int money_, days_, category_ = 0, top_ = 0;
};
inline constexpr int kToastW = 680, kToastH = 136;
namespace page { struct Canvas; }
std::vector<uint32_t> ToastPixels(const page::Canvas& c, uint32_t colour); // what ToastPlate and the words on it make; the plate lets the picture behind it through
void ToastPlate(page::Canvas& c, uint32_t colour); // the empty sticker; words from x = 148 on
std::vector<uint32_t> DrawAchievementToast(int id, int unlocked); // kToastW x kToastH, straight alpha
} // namespace gt2game

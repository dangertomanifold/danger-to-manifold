#pragma once
// The disc's small dialogs ("Not enough credits.", YES / NO) are pictures with English words in them. In another language they
// are drawn here instead, on the same places: the menu puts the car's name, the figures and the arrow on top.
#include <map>
#include <string>

#include "gt2formats/city_map.h"
#include "gt2formats/gt_menu.h"
#include "gt2formats/translate.h"
#include "page_canvas.h"

namespace gt2game::dialog_page {
inline constexpr int kNumber = 900000; // + the page's id: MenuFrame::cityMap

// The disc's words, a line each, "|" before the box of its figures.
inline const char* Words(uint32_t page) {
    switch (page) {
    case 761: return "You are not qualified for this race.";
    case 762: return "is your new car.";
    case 763: return "equipped. Max power has changed.|";
    case 764: return "Garage is full.";
    case 765: case 806: return page == 765 ? "purchased." : "purchased. Get in the car now?";
    case 766: return "Already purchased.";
    case 767: return "Weight Reduction Stage 1 is required.";
    case 768: return "Weight Reduction Stage 2 is required.";
    case 769: return "Weight Reduction Stage 3 is required.";
    case 770: return "A License is required.";
    case 771: return "B License is required.";
    case 772: return "International C License is required.";
    case 773: return "International A License is required.";
    case 774: return "International B License is required.";
    case 775: return "Super License is required.";
    case 776: return "Your car does not have the qualified drivetrain.";
    case 777: return "performed.";
    case 778: return "Dirt tires are required for this race.\nEquip dirt tires?";
    case 779: case 805: return "purchase?";
    case 780: return "You must win all National races before\nentering the Euro-Pacific League.";
    case 781: return "You must win all Euro-Pacific League races\nbefore entering the World League.";
    case 782: return "Dirt tires are required.";
    case 783: return "Turbo charged & supercharged cars\ncannot participate.";
    case 784: return "Non-aspirated cars cannot participate.";
    case 785: return "Racing modification is not performed yet.\nRacing paint schemes are required.";
    case 786: return "Racing modification has been performed.\nCars with racing paint schemes cannot participate.";
    case 787: return "Supercharged cars cannot participate.";
    case 788: return "Your car's performance exceeds the regulations.";
    case 789: return "Tuned cars cannot participate.";
    case 790: return "Turbo-charged cars cannot participate.";
    case 794: return "Not enough credits.";
    case 795: return "You need to pass all tests\nbefore taking the final test.";
    case 796: return "Your car cannot participate.";
    case 797: return "Parts/modification not available.";
    case 798: return "Your car cannot be tuned here.";
    case 799: return "performed. Max power has changed.|";
    case 800: return "Already equipped with Racing Modification.";
    case 801: return "Get in a car.";
    case 802: return "Save complete.";
    case 803: return "has been sold.";
    case 804: return "perform?";
    case 807: return "Equip?";
    case 808: return "Your car is worth|Do you want to sell?";
    case 809: return "purchased. Equip now?";
    default: return nullptr;
    }
}

// The dialog in the language in use; null: the disc's page stays. Every line of it has to be known.
inline const gt2::city_map::Image* Picture(const gt2::MenuPage& page) {
    using namespace page;
    namespace lang = gt2::lang;
    const char* words = Words(page.id);
    if (!words || lang::Current() == lang::Language::kEnglish) return nullptr;
    static std::map<uint32_t, gt2::city_map::Image> drawn; // the languages other than English: one
    if (const auto it = drawn.find(page.id); it != drawn.end()) return it->second.width ? &it->second : nullptr;
    auto& image = drawn[page.id];
    const auto said = [](std::string_view line) { return lang::TrAs("dialog:", line); };
    std::vector<std::string> lines;
    std::string_view rest = words;
    int boxAfter = -1;
    while (!rest.empty()) {
        const size_t end = rest.find_first_of("\n|");
        const std::string_view line = rest.substr(0, end);
        if (said(line) == line) return nullptr;
        lines.emplace_back(said(line));
        if (end == rest.npos) break;
        if (rest[end] == '|') boxAfter = int(lines.size()) - 1;
        rest.remove_prefix(end + 1);
    }
    Canvas c;
    std::fill(c.px.begin(), c.px.end(), Grey(0));
    const auto X = [](double x) { return int(std::lround(160 + x * 1.875)); };
    const auto Y = [](double y) { return int(std::lround(y * 1.5)); };
    const auto text = [&](double y, const std::string& s) { c.Text(font::kMedium, X(256), Y(y) - font::kMedium.height / 2, s, kText, 1); };
    if (page.id == 808) {
        text(158, lines[0]), text(258, lines[1]);
        c.Round(X(147), Y(183), X(371) - X(147), Y(236) - Y(183), 8, kMain, 2.5);
        c.Arc(X(170), Y(209.5), 0, 28, -181, 181, kMain), c.Text(font::kMedium, X(170), Y(209.5) - 20, "$", Grey(255), 1);
    } else if (boxAfter >= 0) {
        text(186, lines[0]);
        c.Round(X(155), Y(209), X(352) - X(155), Y(259) - Y(209), 8, kMain, 2.5);
        for (int k = -9; k <= 9; k++) c.Box(X(254) + 2, Y(234) + k, 11 - std::abs(k), 1, kDim);
        c.Box(X(254) - 12, Y(234) - 3, 15, 7, kDim);
    } else
        for (size_t i = 0; i < lines.size(); i++) text(231 + 34.0 * double(i), lines[i]);
    for (const gt2::MenuItem& it : page.items) { // the buttons, by what they do
        const uint16_t type = it.Type();
        const bool yes = type == 0x02, no = type == 0x03;
        if (!yes && !no && type != 0x10 && type > 1) continue;
        const int cx = X(yes ? 182 : no ? 328 : 255), cy = Y(335);
        if (yes || no) c.Arc(cx, cy, 51, 57, -181, 181, kMain), c.Text(font::kMedium, cx, cy - 20, said(yes ? "YES" : "NO"), Grey(240), 1);
        else c.Arc(cx, cy, 0, 54, -181, 181, kMain), c.Text(font::kMedium, cx, cy - 20, "OK", Grey(255), 1);
    }
    image.width = Canvas::W, image.height = Canvas::H, image.rgba = std::move(c.px);
    return &image;
}
} // namespace gt2game::dialog_page

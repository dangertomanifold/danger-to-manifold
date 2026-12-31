#include "gt2formats/used_sign.h"

#include <algorithm>
#include <cstring>
#include <optional>

#include "gt2formats/gt_menu_images.h"

namespace gt2 {
namespace {
using Box = MenuSignRow::Box;
constexpr int kLeft = 32, kRight = 480; // the row of five on the disc's own pages
constexpr int kPitch = 91;
constexpr int kMargin = 2;               // the shade around a sign

bool Orange(uint16_t c) { return (c & 31) >= 24 && (c >> 5 & 31) >= 13 && (c >> 5 & 31) <= 20 && (c >> 10 & 31) <= 4; }

// The page's own tiles without the background behind them.
MenuCanvas OwnPicture(const MenuPage& page) {
    MenuVram vram;
    std::vector<uint8_t> clut(page.own.clut.size() * 2);
    std::memcpy(clut.data(), page.own.clut.data(), clut.size());
    vram.Upload(576, 248, 64, 8, clut);
    vram.Upload(640, 256, 128, page.own.Rows(), page.own.pixels);
    MenuCanvas out;
    for (const uint32_t w : page.own.tiles)
        if (const MenuTile t = DecodePageTile(w); !t.flat) out.Sprite(vram, t.x, t.y, 16, 8, t.u, t.v, t.tpage, t.clut);
    return out;
}

// The orange plate at an item, with the dark line around it.
std::optional<Box> PlateAt(const MenuCanvas& picture, const MenuItem& it) {
    constexpr int kSlack = 5;
    const int left = std::max(it.x0 - kSlack, 1), right = std::min(it.x1 + kSlack, MenuCanvas::kWidth - 2);
    const int top = std::max(it.y0 - kSlack, 1), bottom = std::min(it.y1 + kSlack, MenuCanvas::kHeight - 2);
    int x0 = right, x1 = left, y0 = bottom, y1 = top;
    for (int y = top; y <= bottom; y++) {
        int n = 0;
        for (int x = left; x <= right; x++) n += Orange(picture.At(x, y));
        if (n > 60) y0 = std::min(y0, y), y1 = y; // the plate's edges are solid, the text above the row is not
    }
    for (int x = left; x <= right; x++) {
        int n = 0;
        for (int y = y0; y <= y1; y++) n += Orange(picture.At(x, y));
        if (n > 40) x0 = std::min(x0, x), x1 = x;
    }
    if (x1 - x0 < 70 || x1 - x0 > 88 || y1 - y0 < 50 || y1 - y0 > 70) return std::nullopt;
    return Box{x0 - 1, y0 - 1, x1 - x0 + 3, y1 - y0 + 3};
}

MenuCanvas PictureOf(const MenuAssets& assets, MenuPage page) {
    page.items.clear(), page.groups.clear(), page.signRow.reset();
    MenuVram vram;
    ComposeMenuPictures(assets, page, vram);
    MenuRenderState state;
    state.cursor = false;
    MenuCanvas out;
    for (const MenuPrim& p : BuildMenuFrame(assets, page, state).prims) out.Draw(vram, p);
    return out;
}

} // namespace

void LayOutUsedSign(MenuPage& page, std::shared_ptr<const MenuPage> model, const MenuItem& used, uint32_t target) {
    std::vector<size_t> items;
    for (size_t i = 0; i < page.items.size(); i++)
        if (const MenuItem& it = page.items[i]; it.y0 > 300 && it.y1 <= 411 && (it.Type() == 0 || it.Type() == 6 || it.Type() == 0x98)) items.push_back(i);
    std::sort(items.begin(), items.end(), [&](size_t a, size_t b) { return page.items[a].x0 < page.items[b].x0; });
    if (items.empty() || items.size() > 4) return;
    const MenuCanvas own = OwnPicture(page);
    auto row = std::make_shared<MenuSignRow>();
    for (const size_t i : items) {
        const auto plate = PlateAt(own, page.items[i]);
        if (!plate) return;
        row->signs.push_back({*plate, 0});
    }
    const auto plate = PlateAt(OwnPicture(*model), used);
    if (!plate) return;
    row->used = *plate;

    const int first = row->signs.front().from.x, last = row->signs.back().from.x + row->signs.back().from.w;
    const int width = int(items.size()) * kPitch + row->signs.back().from.w, middle = (first + last) / 2;
    const bool centred = std::abs(middle - MenuCanvas::kWidth / 2) < 16;
    const int x = std::clamp(centred ? middle - width / 2 : first, kLeft, std::max(kLeft, kRight - width));
    for (size_t k = 0; k < items.size(); k++) {
        auto& s = row->signs[k];
        s.to = x + int(k ? k + 1 : 0) * kPitch;
        MenuItem& it = page.items[items[k]];
        it.x0 = int16_t(it.x0 + s.to - s.from.x), it.x1 = int16_t(it.x1 + s.to - s.from.x);
    }
    row->usedX = x + kPitch, row->usedY = row->signs.front().from.y;

    MenuItem sign;
    sign.x0 = int16_t(row->usedX), sign.y0 = int16_t(row->usedY);
    sign.x1 = int16_t(row->usedX + row->used.w - 1), sign.y1 = int16_t(row->usedY + row->used.h - 1);
    sign.flags = menu_item_flag::kAction;
    std::memcpy(sign.data.data(), &target, sizeof target);
    page.items.push_back(std::move(sign));

    int x0 = std::min(x, first), x1 = std::max(x + width, last), y0 = row->usedY, y1 = row->usedY + row->used.h;
    for (const auto& s : row->signs) y0 = std::min(y0, s.from.y), y1 = std::max(y1, s.from.y + s.from.h);
    x0 -= kMargin + 1, x1 += kMargin + 1, y0 -= kMargin, y1 += kMargin;
    row->area = {x0, y0, x1 - x0, y1 - y0};
    row->model = std::move(model);
    page.signRow = std::move(row);
}

void UploadSignRow(const MenuAssets& assets, const MenuPage& page, MenuVram& vram) {
    const MenuSignRow& row = *page.signRow;
    const Box& area = row.area;
    const MenuCanvas picture = PictureOf(assets, page), model = PictureOf(assets, *row.model);
    std::vector<uint16_t> out(size_t(area.w) * size_t(area.h));
    const auto at = [&](int x, int y) -> uint16_t& { return out[size_t(y - area.y) * size_t(area.w) + size_t(x - area.x)]; };
    for (int y = area.y; y < area.y + area.h; y++)
        for (int x = area.x; x < area.x + area.w; x++) at(x, y) = picture.At(x, y);
    // Where a sign was: from the picture left of it to the picture right of it, at the middle of a gap between two.
    for (size_t k = 0; k < row.signs.size(); k++) {
        const Box& b = row.signs[k].from;
        const int x0 = k ? (row.signs[k - 1].from.x + row.signs[k - 1].from.w + b.x) / 2 : b.x - kMargin - 1;
        const int x1 = k + 1 < row.signs.size() ? (b.x + b.w + row.signs[k + 1].from.x) / 2 : b.x + b.w + kMargin;
        for (int y = b.y - kMargin; y < b.y + b.h + kMargin; y++) {
            const int from = picture.At(x0, y), to = picture.At(x1, y);
            for (int x = x0; x <= x1; x++) {
                int c = 0;
                for (int n = 0; n < 15; n += 5) c |= ((from >> n & 31) * (x1 - x) + (to >> n & 31) * (x - x0) + (x1 - x0) / 2) / (x1 - x0) << n;
                at(x, y) = uint16_t(c);
            }
        }
    }
    const auto plate = [&](const MenuCanvas& from, const Box& b, int toX, int toY) {
        for (int y = 0; y < b.h; y++)
            for (int x = 0; x < b.w; x++)
                if (std::min(x, b.w - 1 - x) + std::min(y, b.h - 1 - y) >= 2) at(toX + x, toY + y) = from.At(b.x + x, b.y + y); // round corners
    };
    for (const auto& s : row.signs) plate(picture, s.from, s.to, s.from.y);
    plate(model, row.used, row.usedX, row.usedY);
    std::vector<uint8_t> bytes(out.size() * 2);
    for (uint16_t& c : out) c |= 0x8000; // black is not "nothing"
    std::memcpy(bytes.data(), out.data(), bytes.size());
    vram.Upload(kSignRowX, kSignRowY, area.w, area.h, bytes);
}

} // namespace gt2

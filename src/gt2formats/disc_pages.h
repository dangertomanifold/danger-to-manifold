#pragma once
// The menu pages of baked_pages.h without the pack's pictures: put together here from the player's own disc (the maker's photograph
// and sign, read when the page opens) and our drawn pieces (disc_pages.inc). Used when the pack brings no pictures of its own.
#include "gt2formats/baked_pages.h"
namespace gt2::disc_page {
std::string List(); // as pages.txt; its pictures are @photo, @scene and @black
inline bool Ours(const std::string& picture) { return !picture.empty() && picture[0] == '@'; }
city_map::Image Compose(const baked_page::Page& page, const baked_page::Photo& photo, bool polish);
} // namespace gt2::disc_page

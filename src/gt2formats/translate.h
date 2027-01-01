#pragma once
// The language of our own pages. The code speaks English everywhere; a text is translated at the moment it is drawn
// (page_canvas.h, NativeCanvas, Panels::Text), so what has no translation yet simply stays English.
// The Polish texts are one file, texts/polish.txt; scripts/polish/build.py makes polish_texts.inc of it and lists what is
// new, changed or no longer used in the code.
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace gt2::lang {

enum class Language { kEnglish, kPolish };
Language Current();
void Use(Language language);
// saves/language.txt, "en" or "pl": the installer and the launcher write and read the same file.
void Load(const std::string& path);
void Choose(Language language); // Use, and keep it in the file

// The text in the language in use; `text` itself when there is none. The view lives as long as the program.
std::string_view Tr(std::string_view text);
// The same for a place where a word needs another Polish one: "hud:Finish" is the line, "Finish" the paint of a wheel.
// polish.txt has such a text with the place in front; without one it is Tr.
std::string_view TrAs(const std::string& place, std::string_view text);
// The words of a text in lines of at most `width` letters.
std::vector<std::string> Wrapped(std::string_view text, size_t width);

// A Polish letter as the plain one under it and its mark, for the fonts of the disc that have no such glyph.
enum class Mark { kNone, kAcute, kDot, kTail, kStroke };
struct Plain { char letter; Mark mark; };
// Reads the letter at text[at] and moves on; every other code is returned as it is, byte by byte.
Plain Take(std::string_view text, size_t& at);

} // namespace gt2::lang

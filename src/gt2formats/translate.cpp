#include "gt2formats/translate.h"
#include "gt2formats/units.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <fstream>
#include <mutex>
#include <set>
#include <unordered_map>
#include <vector>

namespace gt2::lang {
namespace {
struct Entry { const char* english; const char* polish; };
constexpr Entry kPolishTexts[] = {
#include "polish_texts.inc"
};

// GT2_LANGUAGE is for the test programs, which draw pages without a saves folder.
Language AtStart() {
    const char* asked = std::getenv("GT2_LANGUAGE");
    return asked && std::string_view(asked) == "pl" ? Language::kPolish : Language::kEnglish;
}
std::atomic<Language> current{AtStart()};
std::string file;

bool Digit(char c) { return c >= '0' && c <= '9'; }
bool Alpha(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (uint8_t(c) & 0x80); }

// The figures of a text taken out: "Boost 1.25 bar" -> "Boost # bar" and "1.25". A sign that stands alone goes with its figure.
std::string Shape(std::string_view s, std::vector<std::string>& figures) {
    std::string out;
    for (size_t i = 0; i < s.size();) {
        const bool alone = i == 0 || !(Alpha(s[i - 1]) || Digit(s[i - 1]));
        const bool sign = (s[i] == '+' || s[i] == '-') && i + 1 < s.size() && Digit(s[i + 1]) && alone;
        if (Digit(s[i]) && i && Alpha(s[i - 1])) { // the 20 of "EJ20" is part of a name
            while (i < s.size() && Digit(s[i])) out += s[i++];
            continue;
        }
        if (!sign && !Digit(s[i])) { out += s[i++]; continue; }
        size_t end = i + 1;
        while (end < s.size() && (Digit(s[end]) || ((s[end] == '.' || s[end] == ',' || s[end] == ':') && end + 1 < s.size() && Digit(s[end + 1]) && Digit(s[end - 1])))) end++;
        figures.emplace_back(s.substr(i, end - i)), out += '#', i = end;
    }
    return out;
}
std::string Low(std::string_view s) {
    std::string out(s);
    for (char& c : out) if (c >= 'A' && c <= 'Z') c = char(c + 32);
    return out;
}
bool AllCapitals(std::string_view s) {
    int letters = 0;
    for (const char c : s) { if (c >= 'a' && c <= 'z') return false; letters += c >= 'A' && c <= 'Z'; }
    return letters > 1;
}
std::string Capitals(std::string_view s) {
    std::string out(s);
    for (size_t i = 0; i < out.size(); i++) {
        const uint8_t c = uint8_t(out[i]), n = i + 1 < out.size() ? uint8_t(out[i + 1]) : 0;
        if (c >= 'a' && c <= 'z') out[i] = char(c - 32);
        else if (c == 0xC3 && n == 0xB3) out[++i] = char(0x93);                                              // ó
        else if ((c == 0xC4 && (n == 0x85 || n == 0x87 || n == 0x99)) || (c == 0xC5 && (n == 0x84 || n == 0x82 || n == 0x9B || n == 0xBA || n == 0xBC)))
            out[++i] = char(n - 1);                                                                          // each capital stands before its small letter
        else if (c >= 0xC0) i++;
    }
    return out;
}
// The figures put back in, and "[lap|laps|laps]" by the figure before it: 1, 2 to 4, the rest.
std::string Fill(std::string_view s, const std::vector<std::string>& figures, const std::vector<std::string>& names) {
    std::string out;
    size_t f = 0, n = 0;
    std::string last;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '#' && f < figures.size()) { last = figures[f++], out += last; continue; }
        if (s[i] == '*' && n < names.size()) { out += names[n++]; continue; }
        if (const size_t close = s[i] == '[' ? s.find(']', i) : s.npos; close != s.npos && s.substr(i, close - i).find('|') != s.npos) {
            const std::string_view forms = s.substr(i + 1, close - i - 1);
            const size_t a = forms.find('|'), b = forms.find('|', a + 1);
            const bool whole = last.find('.') == last.npos && last.find(':') == last.npos;
            std::string digits;
            for (const char c : last) if (Digit(c)) digits += c;
            const long long v = std::atoll(digits.substr(digits.size() > 12 ? digits.size() - 12 : 0).c_str());
            const int form = !whole ? 1 : v == 1 ? 0 : v % 10 >= 2 && v % 10 <= 4 && (v % 100 < 12 || v % 100 > 14) ? 1 : 2;
            out += form == 0 ? forms.substr(0, a) : form == 1 ? forms.substr(a + 1, b == forms.npos ? forms.npos : b - a - 1) : b == forms.npos ? forms.substr(a + 1) : forms.substr(b + 1);
            i = close;
            continue;
        }
        out += s[i];
    }
    return out;
}

struct Pattern { std::vector<std::string> parts; std::string_view polish; size_t weight; }; // the English pieces between the names

struct Book {
    std::unordered_map<std::string, std::string_view> exact, low;
    std::vector<Pattern> patterns;
    std::vector<std::pair<std::string_view, std::string_view>> mixed; // with figures of their own next to a '#'
    std::unordered_map<std::string, std::string_view> known; // what was asked for before
    std::deque<std::string> kept;
    std::set<std::string> missing;
    std::set<std::string, std::less<>> given; // our own answers, when they come back to be drawn
    std::FILE* log = nullptr;
    std::mutex lock;

    Book() {
        for (const auto& [english, polish] : kPolishTexts) {
            const std::string_view e(english);
            if (e.find('*') == e.npos || e.find("*click*") != e.npos) {
                exact.emplace(e, polish), low.emplace(Low(e), polish);
                // "Simple stops at 90%" next to a '#': the 90 is itself, so the shape of such a text is not its key.
                std::vector<std::string> own;
                if (e.find('#') != e.npos && (Shape(e, own), !own.empty())) mixed.emplace_back(e, polish);
                continue;
            }
            Pattern p{{}, polish, 0};
            size_t at = 0;
            for (size_t star; (star = e.find('*', at)) != e.npos; at = star + 1) p.parts.emplace_back(e.substr(at, star - at));
            p.parts.emplace_back(e.substr(at));
            for (const auto& part : p.parts) p.weight += part.size();
            patterns.push_back(std::move(p));
        }
        std::stable_sort(patterns.begin(), patterns.end(), [](const Pattern& a, const Pattern& b) { return a.weight > b.weight; });
        if (const char* path = std::getenv("GT2_TEXT_LOG"); path && *path) log = std::fopen(path, "a"); // what has no translation yet, as it is drawn
    }
    std::string_view Keep(std::string s) { return kept.emplace_back(std::move(s)); }

    bool Whole(std::string_view s, std::string& out) {
        if (const auto it = exact.find(std::string(s)); it != exact.end()) { out = it->second; return true; }
        std::vector<std::string> figures;
        const std::string shape = Shape(s, figures);
        if (const auto it = exact.find(shape); it != exact.end()) { out = Fill(it->second, figures, {}); return true; }
        const bool capitals = AllCapitals(s);
        for (const std::string& key : {Low(s), Low(shape)})
            if (const auto it = low.find(key); it != low.end()) {
                const std::string said = Fill(it->second, figures, {});
                out = capitals ? Capitals(said) : said;
                return true;
            }
        for (const auto& [english, polish] : mixed) {
            size_t end = 0;
            std::vector<std::string> got;
            if (Fits(s, 0, english, end, got) && end == s.size()) { out = Fill(polish, got, {}); return true; }
        }
        return false;
    }
    bool Matched(std::string_view s, std::string& out, int depth, bool oneSentence = false) { // oneSentence: a name may not run over the end of a sentence
        for (const Pattern& p : patterns) {
            std::vector<std::string> figures, names;
            // The pieces are matched on the text itself; a '#' in them stands for a figure.
            size_t at = 0;
            bool ok = true;
            for (size_t n = 0; n < p.parts.size() && ok; n++) {
                const bool lastPart = n + 1 == p.parts.size();
                size_t from = at, end = 0;
                std::vector<std::string> got;
                for (;; from++) {
                    if (from > s.size()) { ok = false; break; }
                    got.clear();
                    if (Fits(s, from, p.parts[n], end, got) && (!lastPart || end == s.size() || p.parts[n].empty())) break;
                    if (n == 0) { ok = false; break; }
                }
                if (!ok) break;
                if (lastPart && p.parts[n].empty()) from = end = s.size();
                if (n) {
                    if (from == at) { ok = false; break; }
                    const std::string_view name = s.substr(at, from - at);
                    if (oneSentence && (name.find(". ") != s.npos || name.find("! ") != s.npos || name.find("? ") != s.npos)) { ok = false; break; }
                    std::string said;
                    names.push_back(depth < 3 && Say(name, said, depth + 1) ? said : std::string(name));
                }
                figures.insert(figures.end(), got.begin(), got.end()), at = end;
            }
            if (ok && at == s.size()) { out = Fill(p.polish, figures, names); return true; }
        }
        return false;
    }
    static bool Fits(std::string_view s, size_t at, std::string_view part, size_t& end, std::vector<std::string>& figures) {
        for (size_t i = 0; i < part.size(); i++) {
            if (part[i] == '#') {
                size_t e = at;
                if (e < s.size() && (s[e] == '+' || s[e] == '-')) e++;
                const size_t digits = e;
                while (e < s.size() && (Digit(s[e]) || ((s[e] == '.' || s[e] == ',' || s[e] == ':') && e > digits && e + 1 < s.size() && Digit(s[e + 1])))) e++;
                if (e == digits) return false;
                figures.emplace_back(s.substr(at, e - at)), at = e;
            } else if (at < s.size() && s[at] == part[i]) at++;
            else return false;
        }
        end = at;
        return true;
    }
    // "Fitted. Map the engine on the dyno." is put together by the code: every sentence by itself, if all of them are known.
    // A text of two or three sentences may stand among them, so the longest known run goes first.
    bool Sentences(std::string_view s, std::string& out, int depth) {
        if (depth > 3) return false;
        std::vector<size_t> ends; // behind each sentence
        for (size_t i = 0; i < s.size(); i++)
            if (i + 1 == s.size() || ((s[i] == '.' || s[i] == '?' || s[i] == '!') && s[i + 1] == ' ')) ends.push_back(i + 1);
        if (ends.size() < 2) return false;
        std::string all, lost;
        bool any = false;
        for (size_t at = 0, n = 0; at < s.size();) {
            size_t last = std::min(ends.size(), n + 4);
            std::string said;
            for (;; last--) {
                if (last == n) { // nobody knows this one: it stays English among the others
                    if (depth) return false;
                    last = n + 1, said = s.substr(at, ends[n] - at), lost = said;
                    break;
                }
                const std::string_view run = s.substr(at, ends[last - 1] - at);
                if (at == 0 && last == ends.size()) continue; // the whole text has been tried
                if (Whole(run, said) || Matched(run, said, depth + 1, true)) { any = true; break; }
                if (last == n + 1 && run.size() > 2 && run.back() == '.' && Whole(run.substr(0, run.size() - 1), said)) { said += '.', any = true; break; }
            }
            all += said, at = ends[last - 1], n = last;
            while (at < s.size() && s[at] == ' ') all += ' ', at++;
        }
        if (!any) return false;
        if (log && !lost.empty() && missing.insert(lost).second) std::fprintf(log, "%s\n", lost.c_str()), std::fflush(log);
        return out = all, true;
    }
    // "Sports ECU, Turbo Kit, Stage 2": a list of names, each with a capital. A name we do not know stays as it is.
    bool Listed(std::string_view s, std::string& out, int depth) {
        if (depth > 3 || s.find(", ") == s.npos) return false;
        if (s.back() == '.') return Listed(s.substr(0, s.size() - 1), out, depth) && (out += '.', true);
        std::string all;
        bool any = false;
        for (size_t at = 0; at <= s.size();) {
            const size_t end = std::min(s.find(", ", at), s.size());
            const std::string_view one = s.substr(at, end - at);
            const bool name = !one.empty() && one[0] >= 'A' && one[0] <= 'Z';
            if (one.empty() || (!name && !depth)) return false;
            std::string said;
            const bool known = Whole(one, said) || Matched(one, said, depth + 1);
            if (!known && !name) return false; // "engine 55%, turbo dead" within a longer text: small letters only if we know them
            any |= known, all += (at ? ", " : "") + (known ? said : std::string(one)), at = end + 2;
        }
        if (any) out = all;
        return any;
    }
    bool Say(std::string_view s, std::string& out, int depth = 0) {
        if (std::none_of(s.begin(), s.end(), Alpha)) return false;
        if (Whole(s, out)) return true;
        // A line of hints: "{A} OK     {B} Back", each word between the buttons and the gaps by itself.
        if (s.find('{') != s.npos || s.find("  ") != s.npos) {
            std::string line;
            bool any = false;
            for (size_t at = 0; at < s.size();) {
                size_t end = at;
                if (s[at] == '{') end = std::min(s.find('}', at), s.size() - 1) + 1;
                else if (s[at] == ' ') while (end < s.size() && s[end] == ' ') end++;
                else {
                    while (end < s.size() && s[end] != '{' && s.compare(end, 2, "  ") != 0) end++;
                    size_t trimmed = end;
                    while (trimmed > at && s[trimmed - 1] == ' ') trimmed--;
                    std::string said;
                    // The same word may need another Polish one behind another button: "{RB} change" goes before "change".
                    const size_t button = s.substr(0, at).rfind('{');
                    if (button != s.npos && exact.contains(std::string(s.substr(button, trimmed - button)))) {
                        Whole(s.substr(button, trimmed - button), said);
                        line.resize(line.size() - (at - button)), line += said, any = true;
                    } else if (Say(s.substr(at, trimmed - at), said, depth + 1)) line += said, any = true;
                    else line += s.substr(at, trimmed - at);
                    line += s.substr(trimmed, end - trimmed), at = end;
                    continue;
                }
                line += s.substr(at, end - at), at = end;
            }
            if (any) { out = line; return true; }
        }
        if (s.size() > 2 && s.front() == '"' && s.back() == '"') {
            std::string said;
            if (Say(s.substr(1, s.size() - 2), said, depth + 1)) { out = "\"" + said + "\""; return true; }
        }
        if (Sentences(s, out, depth)) return true;
        if (std::string said; s.size() > 2 && s.back() == '.' && s[s.size() - 2] != '.' && Whole(s.substr(0, s.size() - 1), said)) return out = said + ".", true;
        if (Matched(s, out, depth) || Listed(s, out, depth)) return true;
        if (log && depth == 0 && !given.contains(s) && missing.insert(std::string(s)).second) std::fprintf(log, "%.*s\n", int(s.size()), s.data()), std::fflush(log);
        return false;
    }
    std::string_view Ask(std::string_view s) {
        const std::lock_guard hold(lock);
        if (const auto it = known.find(std::string(s)); it != known.end()) return it->second;
        std::string said;
        const std::string_view answer = Keep(!given.contains(s) && Say(s, said) ? said : std::string(s));
        if (!said.empty()) given.emplace(answer);
        if (known.size() < 60000) known.emplace(std::string(s), answer);
        return answer;
    }
    std::string_view AskAs(const std::string& place, std::string_view s) {
        {
            const std::lock_guard hold(lock);
            const std::string key = place + std::string(s);
            if (const auto it = known.find(key); it != known.end()) return it->second;
            std::string said;
            std::vector<std::string> figures;
            const auto found = [&](const std::string& k, const std::vector<std::string>& f) {
                const auto it = exact.find(k);
                if (it == exact.end()) return false;
                return said = Fill(it->second, f, {}), true;
            };
            if (found(key, {}) || found(place + Shape(s, figures), figures)) {
                const std::string_view answer = Keep(said);
                given.emplace(answer);
                if (known.size() < 60000) known.emplace(key, answer);
                return answer;
            }
        }
        return {};
    }
    bool Entire(std::string_view s) { // the book has this very line, not just pieces of it
        const std::lock_guard hold(lock);
        std::string said;
        return Whole(s, said);
    }
    void Gave(std::string_view answer) {
        const std::lock_guard hold(lock);
        given.emplace(answer);
    }
};
Book& TheBook() { static Book book; return book; }
} // namespace

Language Current() { return current; }
void Use(Language language) { current = language; }

void Load(const std::string& path) {
    file = path;
    std::ifstream in(path);
    std::string word;
    if (in >> word) Use(word == "pl" ? Language::kPolish : Language::kEnglish);
    if (const char* asked = std::getenv("GT2_LANGUAGE"); asked && *asked) Use(std::string_view(asked) == "pl" ? Language::kPolish : Language::kEnglish);
}
void Choose(Language language) {
    Use(language);
    if (!file.empty()) std::ofstream(file, std::ios::trunc) << (language == Language::kPolish ? "pl\n" : "en\n");
}

// polish.txt has the sentences with hp, HP and kg. With another unit in them they are read as those, and the unit is put back.
static std::string_view InOtherUnits(std::string_view text) {
    if (text.find(" PS") == text.npos && text.find(" kW") == text.npos && text.find(" lb") == text.npos) return text;
    const auto swapped = [](std::string s, std::string_view from, std::string_view to) { // whole words after a figure or a stroke
        for (size_t at = 0; (at = s.find(from, at)) != s.npos; at += to.size()) {
            const size_t end = at + from.size();
            if (at < 2 || s[at - 1] != ' ' || !(Digit(s[at - 2]) || s[at - 2] == '/') || (end < s.size() && (Alpha(s[end]) || Digit(s[end])))) { at += from.size() - to.size(); continue; }
            s.replace(at, from.size(), to);
        }
        return s;
    };
    const std::string now(text), shown = now.find(" PS") != now.npos ? "PS" : "kW", polish = shown == "PS" ? "KM" : "kW";
    const std::string kilos = swapped(now, "lb", "kg");
    for (const char* known : {"HP", "hp", ""}) {
        const std::string asked = *known ? swapped(kilos, shown, known) : kilos;
        if (asked == now || (*known && asked == kilos)) continue;
        const std::string_view answer = TheBook().Ask(asked);
        if (answer == asked) continue;
        static std::mutex lock;
        static std::set<std::string, std::less<>> kept;
        std::string said(answer);
        if (*known) for (const char* word : {"HP", "hp", "KM"}) said = swapped(said, word, polish);
        if (kilos != now) said = swapped(said, "kg", "lb");
        const std::lock_guard hold(lock);
        const auto [at, fresh] = kept.insert(std::move(said));
        if (fresh) TheBook().Gave(*at);
        return *at;
    }
    return text;
}

static std::string_view Said(std::string_view text) {
    const std::string_view answer = TheBook().Entire(text) ? text : InOtherUnits(text); // pieces of the line only when the whole is in no unit
    return answer == text ? TheBook().Ask(text) : answer;
}

// Figures written in the texts themselves, "About 600 HP at 1.5 bar": last of all they go into the units chosen. What the code has converted
// already has the new unit's word and stays as it is.
namespace {
struct Measure { std::string_view from; const char* to; double by, plus; int kind; }; // kind 0 = whole, 1 = pressure, 2 = power
std::string InChosenUnits(std::string s, const Measure& m) {
    for (size_t at = 0; (at = s.find(m.from, at)) != s.npos;) {
        const size_t end = at + m.from.size();
        if (end < s.size() && (Alpha(s[end]) || Digit(s[end]))) { at = end; continue; }
        // The figure, and those joined to it: "+20 to +60 Nm", "120 > 150 Nm".
        std::vector<std::pair<size_t, size_t>> figures;
        for (size_t stop = at; stop;) {
            size_t from = stop;
            while (from && (Digit(s[from - 1]) || ((s[from - 1] == '.' || s[from - 1] == ',') && from > 1 && Digit(s[from - 2]) && from < stop))) from--;
            if (from == stop || (from && Alpha(s[from - 1]))) break;
            if (from && (s[from - 1] == '+' || s[from - 1] == '-') && (from < 2 || !Digit(s[from - 2]))) from--;
            figures.emplace_back(from, stop), stop = 0;
            for (const std::string_view link : {" to ", " do ", " > ", " / ", "-"})
                if (from > link.size() && s.compare(from - link.size(), link.size(), link) == 0 && Digit(s[from - link.size() - 1])) { stop = from - link.size(); break; }
        }
        if (figures.empty()) { at = end; continue; }
        std::string tail = std::string(" ") + m.to;
        s.replace(at, m.from.size(), tail);
        size_t next = at + tail.size();
        if (m.by != 1) for (const auto& [from, stop] : figures) { // from the last to the first
            std::string digits;
            for (size_t i = from; i < stop; i++) if (s[i] != ',') digits += s[i];
            const double was = std::atof(digits.c_str()), now = was * m.by + m.plus;
            const bool round = m.kind == 2 && was >= 100 && std::fmod(was, 10) == 0; // "about 600" stays a round figure
            char text[32];
            std::snprintf(text, sizeof text, digits[0] == '+' ? "%+.*f" : "%.*f", (m.kind == 1 && std::abs(now) < 100) || (m.kind == 2 && std::abs(now) < 10 && figures.size() == 1) ? 1 : 0, round ? std::round(now / 5) * 5 : now);
            std::string said = text;
            if (std::abs(now) >= 1000 && s.substr(from, stop - from).find(',') != std::string::npos) said.insert(said.size() - 3, ",");
            s.replace(from, stop - from, said), next = next + said.size() - (stop - from);
        }
        at = next;
    }
    return s;
}
std::string_view Chosen(std::string_view text) {
    const bool power = kilowatts || metricPower;
    if (!power && !footPounds && !psi && !fahrenheit) return text;
    if (std::none_of(text.begin(), text.end(), Digit)) return text;
    static std::mutex lock;
    static std::unordered_map<std::string, std::string> known;
    const std::lock_guard hold(lock);
    const int now = kilowatts | metricPower << 1 | footPounds << 2 | psi << 3 | fahrenheit << 4;
    const std::string key = std::to_string(now) + ":" + std::string(text);
    if (const auto it = known.find(key); it != known.end()) return it->second.empty() ? text : std::string_view(it->second);
    std::string said(text);
    if (power) for (const std::string_view word : {" HP", " hp", " KM"}) said = InChosenUnits(said, {word, kilowatts ? "kW" : current == Language::kPolish ? "KM" : "PS", kilowatts ? .74569987 : 1, 0, 2});
    if (footPounds) said = InChosenUnits(said, {" Nm", "lb-ft", .73756215, 0, 0});
    if (psi && text.find(" psi") == text.npos) said = InChosenUnits(said, {" bar", "psi", 14.5037738, 0, 1});
    if (fahrenheit) said = InChosenUnits(said, {" °C", "°F", 1.8, 32, 0});
    if (said == text) said.clear();
    const auto& kept = known.emplace(key, std::move(said)).first->second;
    if (kept.empty()) return text;
    if (current != Language::kEnglish) TheBook().Gave(kept);
    return kept;
}
} // namespace

std::string_view Tr(std::string_view text) {
    if (text.empty()) return text;
    return Chosen(current == Language::kEnglish ? text : Said(text));
}
std::string_view TrAs(const std::string& place, std::string_view text) {
    if (current == Language::kEnglish || text.empty()) return text;
    const std::string_view answer = TheBook().AskAs(place, text);
    return answer.empty() ? Tr(text) : Chosen(answer);
}

std::vector<std::string> Wrapped(std::string_view text, size_t width) {
    std::vector<std::string> lines(1);
    size_t used = 0;
    for (size_t at = 0; at < text.size();) {
        size_t end = std::min(text.find(' ', at), text.size()), letters = 0;
        for (size_t i = at; i < end; i++) letters += (uint8_t(text[i]) & 0xC0) != 0x80;
        if (used && used + 1 + letters > width) lines.emplace_back(), used = 0;
        if (used) lines.back() += ' ', used++;
        lines.back() += text.substr(at, end - at), used += letters, at = end + 1;
    }
    return lines;
}

Plain Take(std::string_view text, size_t& at) {
    const uint8_t c = uint8_t(text[at++]);
    if (c < 0xC3 || c > 0xC5 || at >= text.size()) return {char(c), Mark::kNone};
    const int code = (c & 31) << 6 | (uint8_t(text[at]) & 63);
    static constexpr struct { int code; char letter; Mark mark; } kLetters[] = {
        {0x104, 'A', Mark::kTail}, {0x105, 'a', Mark::kTail}, {0x106, 'C', Mark::kAcute}, {0x107, 'c', Mark::kAcute}, {0x118, 'E', Mark::kTail},
        {0x119, 'e', Mark::kTail}, {0x141, 'L', Mark::kStroke}, {0x142, 'l', Mark::kStroke}, {0x143, 'N', Mark::kAcute}, {0x144, 'n', Mark::kAcute},
        {0xD3, 'O', Mark::kAcute}, {0xF3, 'o', Mark::kAcute}, {0x15A, 'S', Mark::kAcute}, {0x15B, 's', Mark::kAcute}, {0x179, 'Z', Mark::kAcute},
        {0x17A, 'z', Mark::kAcute}, {0x17B, 'Z', Mark::kDot}, {0x17C, 'z', Mark::kDot}};
    for (const auto& l : kLetters) if (l.code == code) { at++; return {l.letter, l.mark}; }
    return {char(c), Mark::kNone};
}
} // namespace gt2::lang

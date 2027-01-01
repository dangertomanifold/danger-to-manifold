#pragma once
// A name in a place too short for it: ours.
#include <cstddef>
#include <string>

namespace gt2 {
// Double spaces made one. While `fits` refuses the name: first without its brackets, then without its last words, but the year
// at its end ("'04") stays as long as it can. At least the first word is left.
template <class C, class Fits> std::basic_string<C> ShortName(std::basic_string<C> s, const Fits& fits) {
    using S = std::basic_string<C>;
    const auto tidy = [](const S& from) {
        S to;
        for (C c : from)
            if (c != C(' ') || (!to.empty() && to.back() != C(' '))) to += c;
        while (!to.empty() && to.back() == C(' ')) to.pop_back();
        return to;
    };
    s = tidy(s);
    if (fits(s)) return s;
    for (size_t open; (open = s.rfind(C('('))) != S::npos;) {
        const size_t close = s.find(C(')'), open);
        s = tidy(s.substr(0, open) + (close == S::npos ? S() : C(' ') + s.substr(close + 1)));
        if (fits(s)) return s;
    }
    const S dots(3, C('.'));
    S year;
    if (const size_t at = s.rfind(C(' ')); at != S::npos && at + 1 < s.size() && s[at + 1] == C('\'')) year = s.substr(at), s.resize(at);
    for (const S& tail : {year, S()})
        for (S head = s; !head.empty();) {
            if (const S all = head + dots + tail; fits(all)) return all;
            const size_t at = head.rfind(C(' '));
            if (at == S::npos) break;
            head = tidy(head.substr(0, at));
        }
    return s.substr(0, s.find(C(' ')));
}
} // namespace gt2

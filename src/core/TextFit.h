#pragma once

#include <functional>
#include <sstream>
#include <string>
#include <vector>

// Fitting text into a box by its measured width (#173): word wrap for blurbs, and a single line cut with an
// ellipsis. The caller passes how wide a string draws in the current font, so the layout follows the font, not a
// character count. Platform independent (tests measure with a fixed width).
namespace textfit {

using Measure = std::function<double(const std::string&)>;

inline constexpr const char* kEllipsis = "...";

// `text` on one line no wider than `maxWidth`: as it is when it fits, otherwise cut (at a space when one is near)
// with an ellipsis.
inline std::string fit(const std::string& text, double maxWidth, const Measure& width) {
    if (width(text) <= maxWidth) {
        return text;
    }
    if (width(kEllipsis) > maxWidth) {
        return {};   // not even the ellipsis fits
    }
    std::string t = text;
    while (!t.empty() && width(t + kEllipsis) > maxWidth) {
        t.pop_back();
    }
    // Prefer to stop at the end of a word, when the cut fell inside one near the end of a long enough line (a cut
    // that already landed on a word's end keeps that word).
    const bool midWord = t.size() < text.size() && text[t.size()] != ' ';
    const size_t sp = t.rfind(' ');
    if (midWord && sp != std::string::npos && sp >= t.size() / 2 && t.size() - sp <= 6) {
        t.erase(sp);
    }
    while (!t.empty() && t.back() == ' ') {
        t.pop_back();
    }
    return t + kEllipsis;
}

// `text` word-wrapped into lines no wider than `maxWidth`, at most `maxLines` of them. When it needs more, the last
// line ends in an ellipsis. Words are never split, except a single word wider than the box, which is cut to fit.
inline std::vector<std::string> wrap(const std::string& text, double maxWidth, int maxLines, const Measure& width) {
    std::vector<std::string> words;
    {
        std::istringstream in(text);
        std::string w;
        while (in >> w) {
            words.push_back(w);
        }
    }
    std::vector<std::string> lines;
    size_t i = 0;
    while (i < words.size() && static_cast<int>(lines.size()) < maxLines) {
        std::string line = words[i++];
        while (i < words.size() && width(line + " " + words[i]) <= maxWidth) {
            line += " " + words[i++];
        }
        lines.push_back(width(line) <= maxWidth ? line : fit(line, maxWidth, width));
    }
    if (i < words.size() && !lines.empty()) {
        // More than fits: the last line takes the rest and is cut with an ellipsis.
        std::string rest = lines.back();
        for (; i < words.size(); i++) {
            rest += " " + words[i];
        }
        lines.back() = fit(rest, maxWidth, width);
    }
    return lines;
}

} // namespace textfit

#include "util/StringUtils.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>

namespace redis {

std::optional<int64_t> parseInt64(std::string_view text) {
    int64_t value = 0;
    const char* begin = text.data();
    const char* end = text.data() + text.size();
    const auto [ptr, ec] = std::from_chars(begin, end, value);
    if (text.empty() || ec != std::errc() || ptr != end) {
        return std::nullopt;
    }
    return value;
}

std::optional<double> parseDouble(std::string_view text) {
    if (equalsIgnoreCase(text, "inf") || equalsIgnoreCase(text, "+inf")) {
        return std::numeric_limits<double>::infinity();
    }
    if (equalsIgnoreCase(text, "-inf")) {
        return -std::numeric_limits<double>::infinity();
    }
    if (text.empty() || std::isspace(static_cast<unsigned char>(text.front()))) {
        return std::nullopt;
    }
    // strtod needs a NUL-terminated string.
    const std::string copy(text);
    char* end = nullptr;
    const double value = std::strtod(copy.c_str(), &end);
    if (end != copy.c_str() + copy.size() || std::isnan(value)) {
        return std::nullopt;
    }
    return value;
}

std::string formatDouble(double value) {
    if (std::isinf(value)) {
        return value > 0 ? "inf" : "-inf";
    }
    char buffer[32];

    // Whole numbers print as plain integers: "110", not "1.1e+02".
    if (value == std::floor(value) && std::fabs(value) < 1e17) {
        std::snprintf(buffer, sizeof(buffer), "%.0f", value);
        return std::strcmp(buffer, "-0") == 0 ? "0" : buffer;
    }

    // Otherwise use the fewest digits that still read back as exactly the same
    // number, so 1.1 prints as "1.1" rather than "1.1000000000000001".
    for (int precision = 1; precision <= 17; ++precision) {
        std::snprintf(buffer, sizeof(buffer), "%.*g", precision, value);
        if (std::strtod(buffer, nullptr) == value) break;
    }
    return buffer;
}

std::optional<int64_t> checkedAdd(int64_t a, int64_t b) {
    const bool overflows = (b > 0 && a > std::numeric_limits<int64_t>::max() - b) ||
                           (b < 0 && a < std::numeric_limits<int64_t>::min() - b);
    if (overflows) {
        return std::nullopt;
    }
    return a + b;
}

std::string toUpper(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return text;
}

std::string toLower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

bool equalsIgnoreCase(std::string_view a, std::string_view b) {
    return a.size() == b.size() &&
           std::equal(a.begin(), a.end(), b.begin(), [](unsigned char x, unsigned char y) {
               return std::tolower(x) == std::tolower(y);
           });
}

namespace {

// Matches a [...] character class starting at pattern[p] == '['.
// On return, `p` points just past the closing ']'.
bool matchCharClass(std::string_view pattern, size_t& p, char c) {
    ++p;  // skip '['
    bool negate = false;
    if (p < pattern.size() && pattern[p] == '^') {
        negate = true;
        ++p;
    }

    bool matched = false;
    while (p < pattern.size() && pattern[p] != ']') {
        if (pattern[p] == '\\' && p + 1 < pattern.size()) {
            ++p;
            matched |= pattern[p] == c;
            ++p;
        } else if (p + 2 < pattern.size() && pattern[p + 1] == '-' && pattern[p + 2] != ']') {
            char low = pattern[p];
            char high = pattern[p + 2];
            if (low > high) std::swap(low, high);
            matched |= (c >= low && c <= high);
            p += 3;
        } else {
            matched |= pattern[p] == c;
            ++p;
        }
    }
    if (p < pattern.size()) ++p;  // skip ']'
    return negate ? !matched : matched;
}

}  // namespace

bool globMatch(std::string_view pattern, std::string_view text) {
    size_t p = 0;  // position in pattern
    size_t t = 0;  // position in text

    // Where to resume after the most recent '*', for backtracking.
    size_t starPattern = std::string_view::npos;
    size_t starText = 0;

    while (t < text.size()) {
        if (p < pattern.size()) {
            const char pc = pattern[p];
            if (pc == '*') {
                starPattern = ++p;
                starText = t;
                continue;
            }
            if (pc == '?') {
                ++p;
                ++t;
                continue;
            }
            if (pc == '[') {
                size_t next = p;
                if (matchCharClass(pattern, next, text[t])) {
                    p = next;
                    ++t;
                    continue;
                }
            } else {
                const bool escaped = pc == '\\' && p + 1 < pattern.size();
                const char literal = escaped ? pattern[p + 1] : pc;
                if (literal == text[t]) {
                    p += escaped ? 2 : 1;
                    ++t;
                    continue;
                }
            }
        }
        // Mismatch: let the last '*' swallow one more character, or fail.
        if (starPattern == std::string_view::npos) {
            return false;
        }
        p = starPattern;
        t = ++starText;
    }

    // Text consumed; the rest of the pattern must be only '*'.
    while (p < pattern.size() && pattern[p] == '*') ++p;
    return p == pattern.size();
}

}  // namespace redis

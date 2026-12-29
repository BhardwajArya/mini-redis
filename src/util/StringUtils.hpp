#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace redis {

// Parses a whole string as a signed 64-bit integer ("12", "-3").
// Returns std::nullopt for anything else ("", "1.5", "12abc", overflow).
std::optional<int64_t> parseInt64(std::string_view text);

// Parses a floating point number, accepting "inf", "+inf" and "-inf" as Redis does.
// Returns std::nullopt for anything else, including NaN.
std::optional<double> parseDouble(std::string_view text);

// Formats a score the way Redis does: "3" rather than "3.000000", and "inf" / "-inf".
std::string formatDouble(double value);

// Returns a + b, or std::nullopt if the result would overflow int64_t.
std::optional<int64_t> checkedAdd(int64_t a, int64_t b);

std::string toUpper(std::string text);
std::string toLower(std::string text);

// Case-insensitive comparison, used for options like "EX" / "ex".
bool equalsIgnoreCase(std::string_view a, std::string_view b);

// Redis-style glob matching used by KEYS:
//   *       any sequence of characters
//   ?       any single character
//   [abc]   one of a, b, c      [a-z] a range      [^a] anything but a
//   \x      the literal character x
bool globMatch(std::string_view pattern, std::string_view text);

}  // namespace redis

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace redis {

// Parses a whole string as a signed 64-bit integer ("12", "-3").
// Returns std::nullopt for anything else ("", "1.5", "12abc", overflow).
std::optional<int64_t> parseInt64(std::string_view text);

std::string toUpper(std::string text);

// Case-insensitive comparison, used for options like "EX" / "ex".
bool equalsIgnoreCase(std::string_view a, std::string_view b);

// Redis-style glob matching used by KEYS:
//   *       any sequence of characters
//   ?       any single character
//   [abc]   one of a, b, c      [a-z] a range      [^a] anything but a
//   \x      the literal character x
bool globMatch(std::string_view pattern, std::string_view text);

}  // namespace redis

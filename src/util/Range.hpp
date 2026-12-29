#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace redis {

// Redis allows negative indexes: -1 is the last element, -2 the one before...
// Converts such an index into a plain 0-based one (which may still be out of range).
inline int64_t normalizeIndex(int64_t index, size_t size) {
    return index < 0 ? static_cast<int64_t>(size) + index : index;
}

// An inclusive [first, last] range of positions, as used by LRANGE and ZRANGE.
struct IndexRange {
    size_t first;
    size_t last;
};

// Turns user-supplied start/stop (negative allowed, out of bounds allowed) into
// a valid range over a container of `size` elements, or nullopt if it is empty.
inline std::optional<IndexRange> clampRange(int64_t start, int64_t stop, size_t size) {
    const int64_t first = std::max<int64_t>(0, normalizeIndex(start, size));
    const int64_t last =
        std::min<int64_t>(static_cast<int64_t>(size) - 1, normalizeIndex(stop, size));
    if (size == 0 || first > last) {
        return std::nullopt;
    }
    return IndexRange{static_cast<size_t>(first), static_cast<size_t>(last)};
}

}  // namespace redis

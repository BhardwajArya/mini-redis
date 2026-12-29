#pragma once

#include <cstdint>
#include <deque>
#include <functional>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

#include "store/SortedSet.hpp"

namespace redis {

// The Redis data types we support, each mapped to a standard container.
using StringValue = std::string;
using ListValue = std::deque<std::string>;  // fast push/pop at both ends
using HashValue = std::unordered_map<std::string, std::string>;
using SetValue = std::unordered_set<std::string>;
using ZSetValue = SortedSet;  // members ordered by score

// The order matters: it is the type tag written to snapshot files.
using Value = std::variant<StringValue, ListValue, HashValue, SetValue, ZSetValue>;

// Human-readable type name, as returned by the TYPE command.
std::string typeName(const Value& value);

// Thrown when a command uses a key holding the wrong kind of value,
// e.g. LPUSH on a string. The command layer turns it into a WRONGTYPE reply.
struct WrongTypeError : std::runtime_error {
    WrongTypeError()
        : std::runtime_error(
              "WRONGTYPE Operation against a key holding the wrong kind of value") {}
};

// Milliseconds since the Unix epoch. Wall-clock time is used (rather than a
// monotonic clock) so that expiry times can be saved to disk and reloaded.
using TimestampMs = int64_t;

// An in-memory key-value store with optional per-key expiry.
//
// Expiry works the same way as in Redis:
//   - Lazily: every lookup first checks whether the key has expired.
//   - Actively: removeExpiredKeys() is called periodically by the server so
//     that keys nobody reads again still get freed.
class Database {
public:
    using Clock = std::function<TimestampMs()>;

    Database();

    // ---- Typed access -----------------------------------------------------

    // Returns the value stored at `key` if it holds a T, nullptr if the key
    // does not exist, and throws WrongTypeError if it holds another type.
    template <typename T>
    T* find(const std::string& key);

    // Like find(), but creates an empty T when the key does not exist.
    template <typename T>
    T& findOrCreate(const std::string& key);

    // ---- Generic key operations -------------------------------------------

    // Stores `value` at `key`, replacing anything there and clearing its expiry.
    void set(const std::string& key, Value value);

    // Returns the raw value (of any type), or nullptr if missing.
    const Value* get(const std::string& key);

    bool exists(const std::string& key);
    bool erase(const std::string& key);
    bool rename(const std::string& from, const std::string& to);
    std::vector<std::string> keys(const std::string& pattern);
    size_t size() const { return entries_.size(); }
    void clear();

    // Removes `key` if it holds an empty container. Commands call this after
    // removing elements, because Redis never keeps empty lists/hashes/sets.
    void eraseIfEmpty(const std::string& key);

    // ---- Expiry ------------------------------------------------------------

    bool setExpiry(const std::string& key, TimestampMs expiresAt);
    bool clearExpiry(const std::string& key);
    std::optional<TimestampMs> expiryOf(const std::string& key);

    // Deletes every key whose expiry time has passed. Returns how many.
    size_t removeExpiredKeys();

    TimestampMs now() const { return clock_(); }
    void setClock(Clock clock) { clock_ = std::move(clock); }  // for tests

    // Calls `visit(key, value, expiresAt)` for every live key (used for saving).
    void forEach(const std::function<void(const std::string&, const Value&,
                                          std::optional<TimestampMs>)>& visit);

private:
    struct Entry {
        Value value;
        std::optional<TimestampMs> expiresAt;
    };

    // Looks up a key, deleting it first if it has expired.
    Entry* findEntry(const std::string& key);
    void eraseEntry(std::unordered_map<std::string, Entry>::iterator it);

    std::unordered_map<std::string, Entry> entries_;

    // Keys with an expiry, ordered by expiry time, so active expiry only has
    // to look at the front of the set.
    std::set<std::pair<TimestampMs, std::string>> expiryQueue_;

    Clock clock_;
};

// ---- Template implementations (must live in the header) ----------------------

template <typename T>
T* Database::find(const std::string& key) {
    Entry* entry = findEntry(key);
    if (!entry) {
        return nullptr;
    }
    T* value = std::get_if<T>(&entry->value);
    if (!value) {
        throw WrongTypeError();
    }
    return value;
}

template <typename T>
T& Database::findOrCreate(const std::string& key) {
    if (T* existing = find<T>(key)) {
        return *existing;
    }
    Entry& entry = entries_[key];
    entry.value = T{};
    return std::get<T>(entry.value);
}

}  // namespace redis

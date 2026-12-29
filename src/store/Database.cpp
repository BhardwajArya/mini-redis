#include "store/Database.hpp"

#include <chrono>

#include "util/StringUtils.hpp"

namespace redis {

namespace {

TimestampMs systemNowMs() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
}

// True for an empty list/hash/set. Strings are allowed to be empty.
bool isEmptyContainer(const Value& value) {
    return std::visit(
        [](const auto& v) {
            using T = std::decay_t<decltype(v)>;
            if constexpr (std::is_same_v<T, StringValue>) {
                return false;
            } else {
                return v.empty();
            }
        },
        value);
}

}  // namespace

std::string typeName(const Value& value) {
    switch (value.index()) {
        case 0: return "string";
        case 1: return "list";
        case 2: return "hash";
        case 3: return "set";
        case 4: return "zset";
    }
    return "none";
}

Database::Database() : clock_(systemNowMs) {}

Database::Entry* Database::findEntry(const std::string& key) {
    auto it = entries_.find(key);
    if (it == entries_.end()) {
        return nullptr;
    }
    if (it->second.expiresAt && *it->second.expiresAt <= now()) {
        eraseEntry(it);  // lazy expiry
        return nullptr;
    }
    return &it->second;
}

void Database::eraseEntry(std::unordered_map<std::string, Entry>::iterator it) {
    if (it->second.expiresAt) {
        expiryQueue_.erase({*it->second.expiresAt, it->first});
    }
    entries_.erase(it);
}

void Database::set(const std::string& key, Value value) {
    erase(key);
    entries_[key] = Entry{std::move(value), std::nullopt};
}

const Value* Database::get(const std::string& key) {
    Entry* entry = findEntry(key);
    return entry ? &entry->value : nullptr;
}

bool Database::exists(const std::string& key) { return findEntry(key) != nullptr; }

bool Database::erase(const std::string& key) {
    auto it = entries_.find(key);
    if (it == entries_.end()) {
        return false;
    }
    const bool wasAlive = !(it->second.expiresAt && *it->second.expiresAt <= now());
    eraseEntry(it);
    return wasAlive;
}

bool Database::rename(const std::string& from, const std::string& to) {
    Entry* source = findEntry(from);
    if (!source) {
        return false;
    }
    if (from == to) {
        return true;
    }
    Entry moved = std::move(*source);
    erase(from);
    erase(to);
    if (moved.expiresAt) {
        expiryQueue_.insert({*moved.expiresAt, to});
    }
    entries_[to] = std::move(moved);
    return true;
}

std::vector<std::string> Database::keys(const std::string& pattern) {
    const TimestampMs currentTime = now();
    std::vector<std::string> result;
    for (const auto& [key, entry] : entries_) {
        const bool expired = entry.expiresAt && *entry.expiresAt <= currentTime;
        if (!expired && globMatch(pattern, key)) {
            result.push_back(key);
        }
    }
    return result;
}

void Database::clear() {
    entries_.clear();
    expiryQueue_.clear();
}

void Database::eraseIfEmpty(const std::string& key) {
    auto it = entries_.find(key);
    if (it != entries_.end() && isEmptyContainer(it->second.value)) {
        eraseEntry(it);
    }
}

bool Database::setExpiry(const std::string& key, TimestampMs expiresAt) {
    Entry* entry = findEntry(key);
    if (!entry) {
        return false;
    }
    if (entry->expiresAt) {
        expiryQueue_.erase({*entry->expiresAt, key});
    }
    entry->expiresAt = expiresAt;
    expiryQueue_.insert({expiresAt, key});
    return true;
}

bool Database::clearExpiry(const std::string& key) {
    Entry* entry = findEntry(key);
    if (!entry || !entry->expiresAt) {
        return false;
    }
    expiryQueue_.erase({*entry->expiresAt, key});
    entry->expiresAt.reset();
    return true;
}

std::optional<TimestampMs> Database::expiryOf(const std::string& key) {
    Entry* entry = findEntry(key);
    return entry ? entry->expiresAt : std::nullopt;
}

size_t Database::removeExpiredKeys() {
    const TimestampMs currentTime = now();
    size_t removed = 0;
    while (!expiryQueue_.empty() && expiryQueue_.begin()->first <= currentTime) {
        const std::string key = expiryQueue_.begin()->second;
        expiryQueue_.erase(expiryQueue_.begin());
        entries_.erase(key);
        ++removed;
    }
    return removed;
}

void Database::forEach(const std::function<void(const std::string&, const Value&,
                                                std::optional<TimestampMs>)>& visit) {
    const TimestampMs currentTime = now();
    for (const auto& [key, entry] : entries_) {
        if (!(entry.expiresAt && *entry.expiresAt <= currentTime)) {
            visit(key, entry.value, entry.expiresAt);
        }
    }
}

}  // namespace redis

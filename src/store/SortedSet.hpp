#pragma once

#include <cstddef>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace redis {

// A set of unique members, each with a score, kept ordered by (score, member).
//
// Two containers are kept in sync:
//   scores_  member -> score          O(1) "what is the score of X?"
//   ordered_ (score, member) sorted   ordered iteration and range queries
//
// Real Redis uses a skip list so that "what is the rank of X?" is O(log n).
// std::set cannot answer that directly, so rank() here walks the set in O(n).
// That is a deliberate trade: the code stays short and obviously correct.
class SortedSet {
public:
    struct Entry {
        std::string member;
        double score;
        bool operator==(const Entry& other) const {
            return member == other.member && score == other.score;
        }
    };

    // One end of a score range. `exclusive` is set by the "(" prefix, e.g. "(5".
    struct ScoreBound {
        double value;
        bool exclusive = false;
    };

    // Inserts the member or updates its score. Returns true if it was new.
    bool add(const std::string& member, double score);
    bool remove(const std::string& member);

    std::optional<double> score(const std::string& member) const;

    // 0-based position in ascending score order.
    std::optional<size_t> rank(const std::string& member) const;

    // Entries at positions [first, last] in ascending order (both inclusive).
    std::vector<Entry> rangeByRank(size_t first, size_t last) const;

    // Entries whose score lies between min and max, in ascending order.
    std::vector<Entry> rangeByScore(ScoreBound min, ScoreBound max) const;

    size_t size() const { return scores_.size(); }
    bool empty() const { return scores_.empty(); }

    // Ascending iteration over (score, member) pairs, e.g. for saving to disk.
    auto begin() const { return ordered_.begin(); }
    auto end() const { return ordered_.end(); }

    bool operator==(const SortedSet& other) const { return scores_ == other.scores_; }

private:
    std::unordered_map<std::string, double> scores_;
    std::set<std::pair<double, std::string>> ordered_;
};

}  // namespace redis

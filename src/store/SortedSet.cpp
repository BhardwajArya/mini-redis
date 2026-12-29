#include "store/SortedSet.hpp"

#include <iterator>

namespace redis {

bool SortedSet::add(const std::string& member, double score) {
    const auto existing = scores_.find(member);
    if (existing != scores_.end()) {
        ordered_.erase({existing->second, member});
        existing->second = score;
        ordered_.insert({score, member});
        return false;
    }
    scores_.emplace(member, score);
    ordered_.insert({score, member});
    return true;
}

bool SortedSet::remove(const std::string& member) {
    const auto existing = scores_.find(member);
    if (existing == scores_.end()) {
        return false;
    }
    ordered_.erase({existing->second, member});
    scores_.erase(existing);
    return true;
}

std::optional<double> SortedSet::score(const std::string& member) const {
    const auto existing = scores_.find(member);
    if (existing == scores_.end()) {
        return std::nullopt;
    }
    return existing->second;
}

std::optional<size_t> SortedSet::rank(const std::string& member) const {
    const auto memberScore = score(member);
    if (!memberScore) {
        return std::nullopt;
    }
    const auto position = ordered_.find({*memberScore, member});
    return static_cast<size_t>(std::distance(ordered_.begin(), position));
}

std::vector<SortedSet::Entry> SortedSet::rangeByRank(size_t first, size_t last) const {
    std::vector<Entry> result;
    auto it = ordered_.begin();
    std::advance(it, static_cast<std::ptrdiff_t>(first));
    for (size_t i = first; i <= last && it != ordered_.end(); ++i, ++it) {
        result.push_back({it->second, it->first});
    }
    return result;
}

std::vector<SortedSet::Entry> SortedSet::rangeByScore(ScoreBound min, ScoreBound max) const {
    const auto aboveMin = [&](double s) { return min.exclusive ? s > min.value : s >= min.value; };
    const auto belowMax = [&](double s) { return max.exclusive ? s < max.value : s <= max.value; };

    std::vector<Entry> result;
    // Jump straight to the first entry with score >= min, then walk forward.
    // (An empty member string sorts before every other member with the same score.)
    for (auto it = ordered_.lower_bound({min.value, std::string()}); it != ordered_.end(); ++it) {
        const double s = it->first;
        if (!belowMax(s)) break;
        if (aboveMin(s)) result.push_back({it->second, s});
    }
    return result;
}

}  // namespace redis

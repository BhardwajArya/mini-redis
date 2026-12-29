// Commands for the sorted set type: unique members ordered by a numeric score.
// Typical use: leaderboards, priority queues, time-ordered indexes.

#include <algorithm>
#include <cmath>

#include "commands/Commands.hpp"
#include "util/Range.hpp"
#include "util/StringUtils.hpp"

namespace redis {

namespace {

RespValue notFloat() { return RespValue::error("ERR value is not a valid float"); }

// Turns entries into a reply: [member, member, ...] or, with scores,
// [member, score, member, score, ...].
RespValue entriesReply(const std::vector<SortedSet::Entry>& entries, bool withScores) {
    std::vector<std::string> out;
    for (const auto& entry : entries) {
        out.push_back(entry.member);
        if (withScores) out.push_back(formatDouble(entry.score));
    }
    return RespValue::bulkStringArray(out);
}

// Parses one end of a score range: "5", "(5" (exclusive), "-inf", "+inf".
std::optional<SortedSet::ScoreBound> parseScoreBound(const std::string& text) {
    const bool exclusive = !text.empty() && text[0] == '(';
    const auto value = parseDouble(exclusive ? std::string_view(text).substr(1) : text);
    if (!value) {
        return std::nullopt;
    }
    return SortedSet::ScoreBound{*value, exclusive};
}

// ---- Adding and removing --------------------------------------------------------

// ZADD key [NX | XX] [CH] score member [score member ...]
//   NX  only add new members        XX  only update existing members
//   CH  reply with the number of members added *or changed* (default: added)
RespValue zadd(CommandContext& ctx, const Args& args) {
    bool onlyNew = false;
    bool onlyExisting = false;
    bool countChanged = false;

    // Options come first, before the score/member pairs.
    size_t i = 1;
    for (; i < args.size(); ++i) {
        const std::string option = toUpper(args[i]);
        if (option == "NX") {
            onlyNew = true;
        } else if (option == "XX") {
            onlyExisting = true;
        } else if (option == "CH") {
            countChanged = true;
        } else {
            break;
        }
    }

    const size_t pairArgs = args.size() - i;
    if (pairArgs == 0 || pairArgs % 2 != 0 || (onlyNew && onlyExisting)) {
        return errors::syntax();
    }

    // Validate every score before changing anything, so a bad score adds nothing.
    std::vector<std::pair<double, std::string>> pairs;
    for (; i < args.size(); i += 2) {
        const auto score = parseDouble(args[i]);
        if (!score) return notFloat();
        pairs.push_back({*score, args[i + 1]});
    }

    ZSetValue& zset = ctx.db.findOrCreate<ZSetValue>(args[0]);
    int64_t added = 0;
    int64_t changed = 0;
    for (const auto& [score, member] : pairs) {
        const auto oldScore = zset.score(member);
        if ((onlyNew && oldScore) || (onlyExisting && !oldScore)) {
            continue;
        }
        zset.add(member, score);
        if (!oldScore) {
            ++added;
        } else if (*oldScore != score) {
            ++changed;
        }
    }
    ctx.db.eraseIfEmpty(args[0]);  // e.g. ZADD XX on a new key creates nothing
    return RespValue::integer(countChanged ? added + changed : added);
}

RespValue zrem(CommandContext& ctx, const Args& args) {
    ZSetValue* zset = ctx.db.find<ZSetValue>(args[0]);
    if (!zset) {
        return RespValue::integer(0);
    }
    int64_t removed = 0;
    for (size_t i = 1; i < args.size(); ++i) {
        if (zset->remove(args[i])) ++removed;
    }
    ctx.db.eraseIfEmpty(args[0]);
    return RespValue::integer(removed);
}

RespValue zincrby(CommandContext& ctx, const Args& args) {
    const auto delta = parseDouble(args[1]);
    if (!delta) {
        return notFloat();
    }
    ZSetValue& zset = ctx.db.findOrCreate<ZSetValue>(args[0]);
    const double updated = zset.score(args[2]).value_or(0) + *delta;
    if (std::isnan(updated)) {  // e.g. +inf plus -inf
        ctx.db.eraseIfEmpty(args[0]);
        return RespValue::error("ERR resulting score is not a number (NaN)");
    }
    zset.add(args[2], updated);
    return RespValue::bulkString(formatDouble(updated));
}

// ---- Lookups ----------------------------------------------------------------------

RespValue zscore(CommandContext& ctx, const Args& args) {
    const ZSetValue* zset = ctx.db.find<ZSetValue>(args[0]);
    const auto score = zset ? zset->score(args[1]) : std::nullopt;
    return score ? RespValue::bulkString(formatDouble(*score)) : RespValue::null();
}

RespValue zcard(CommandContext& ctx, const Args& args) {
    const ZSetValue* zset = ctx.db.find<ZSetValue>(args[0]);
    return RespValue::integer(zset ? static_cast<int64_t>(zset->size()) : 0);
}

// Shared by ZRANK (lowest score = rank 0) and ZREVRANK (highest score = rank 0).
RespValue rankOf(CommandContext& ctx, const Args& args, bool reverse) {
    const ZSetValue* zset = ctx.db.find<ZSetValue>(args[0]);
    const auto rank = zset ? zset->rank(args[1]) : std::nullopt;
    if (!rank) {
        return RespValue::null();
    }
    const size_t position = reverse ? zset->size() - 1 - *rank : *rank;
    return RespValue::integer(static_cast<int64_t>(position));
}

RespValue zrank(CommandContext& ctx, const Args& args) { return rankOf(ctx, args, false); }
RespValue zrevrank(CommandContext& ctx, const Args& args) { return rankOf(ctx, args, true); }

// ---- Ranges -------------------------------------------------------------------------

// Shared by ZRANGE and ZREVRANGE: key start stop [WITHSCORES]
RespValue rangeByRank(CommandContext& ctx, const Args& args, bool reverse) {
    const auto start = parseInt64(args[1]);
    const auto stop = parseInt64(args[2]);
    if (!start || !stop) {
        return errors::notInteger();
    }
    const bool withScores = args.size() == 4 && equalsIgnoreCase(args[3], "WITHSCORES");
    if (args.size() == 4 && !withScores) {
        return errors::syntax();
    }

    const ZSetValue* zset = ctx.db.find<ZSetValue>(args[0]);
    const auto range = zset ? clampRange(*start, *stop, zset->size()) : std::nullopt;
    if (!range) {
        return RespValue::array({});
    }

    if (!reverse) {
        return entriesReply(zset->rangeByRank(range->first, range->last), withScores);
    }
    // In reverse, position 0 is the *last* element, so mirror the range.
    const size_t last = zset->size() - 1;
    auto entries = zset->rangeByRank(last - range->last, last - range->first);
    std::reverse(entries.begin(), entries.end());
    return entriesReply(entries, withScores);
}

RespValue zrange(CommandContext& ctx, const Args& args) { return rangeByRank(ctx, args, false); }
RespValue zrevrange(CommandContext& ctx, const Args& args) { return rangeByRank(ctx, args, true); }

// ZRANGEBYSCORE key min max [WITHSCORES]
RespValue zrangebyscore(CommandContext& ctx, const Args& args) {
    const auto min = parseScoreBound(args[1]);
    const auto max = parseScoreBound(args[2]);
    if (!min || !max) {
        return RespValue::error("ERR min or max is not a float");
    }
    const bool withScores = args.size() == 4 && equalsIgnoreCase(args[3], "WITHSCORES");
    if (args.size() == 4 && !withScores) {
        return errors::syntax();
    }

    const ZSetValue* zset = ctx.db.find<ZSetValue>(args[0]);
    if (!zset) {
        return RespValue::array({});
    }
    return entriesReply(zset->rangeByScore(*min, *max), withScores);
}

// ZCOUNT key min max
RespValue zcount(CommandContext& ctx, const Args& args) {
    const auto min = parseScoreBound(args[1]);
    const auto max = parseScoreBound(args[2]);
    if (!min || !max) {
        return RespValue::error("ERR min or max is not a float");
    }
    const ZSetValue* zset = ctx.db.find<ZSetValue>(args[0]);
    const size_t count = zset ? zset->rangeByScore(*min, *max).size() : 0;
    return RespValue::integer(static_cast<int64_t>(count));
}

}  // namespace

void registerSortedSetCommands(CommandRegistry& registry) {
    //            name             min  max         handler
    registry.add({"ZADD",          3,   kUnlimited, zadd});
    registry.add({"ZREM",          2,   kUnlimited, zrem});
    registry.add({"ZINCRBY",       3,   3,          zincrby});
    registry.add({"ZSCORE",        2,   2,          zscore});
    registry.add({"ZCARD",         1,   1,          zcard});
    registry.add({"ZRANK",         2,   2,          zrank});
    registry.add({"ZREVRANK",      2,   2,          zrevrank});
    registry.add({"ZRANGE",        3,   4,          zrange});
    registry.add({"ZREVRANGE",     3,   4,          zrevrange});
    registry.add({"ZRANGEBYSCORE", 3,   4,          zrangebyscore});
    registry.add({"ZCOUNT",        3,   3,          zcount});
}

}  // namespace redis

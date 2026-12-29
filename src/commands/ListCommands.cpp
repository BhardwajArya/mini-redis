// Commands for the list type, stored as a std::deque<std::string>.

#include <algorithm>
#include <cstdint>
#include <cstdlib>

#include "commands/Commands.hpp"
#include "util/StringUtils.hpp"

namespace redis {

namespace {

// Redis allows negative indexes: -1 is the last element, -2 the one before...
// Converts such an index into a plain 0-based one (which may still be out of range).
int64_t normalizeIndex(int64_t index, size_t size) {
    return index < 0 ? static_cast<int64_t>(size) + index : index;
}

// ---- Push / pop ---------------------------------------------------------------

enum class End { Left, Right };

RespValue push(CommandContext& ctx, const Args& args, End end) {
    ListValue& list = ctx.db.findOrCreate<ListValue>(args[0]);
    for (size_t i = 1; i < args.size(); ++i) {
        if (end == End::Left) {
            list.push_front(args[i]);
        } else {
            list.push_back(args[i]);
        }
    }
    return RespValue::integer(static_cast<int64_t>(list.size()));
}

// LPOP/RPOP key [count]. Without count, replies with a single element.
RespValue pop(CommandContext& ctx, const Args& args, End end) {
    std::optional<int64_t> count;
    if (args.size() == 2) {
        count = parseInt64(args[1]);
        if (!count || *count < 0) {
            return RespValue::error("ERR value is out of range, must be positive");
        }
    }

    ListValue* list = ctx.db.find<ListValue>(args[0]);
    if (!list) {
        return count ? RespValue::nullArray() : RespValue::null();
    }

    std::vector<std::string> popped;
    const int64_t wanted = count.value_or(1);
    while (static_cast<int64_t>(popped.size()) < wanted && !list->empty()) {
        if (end == End::Left) {
            popped.push_back(std::move(list->front()));
            list->pop_front();
        } else {
            popped.push_back(std::move(list->back()));
            list->pop_back();
        }
    }
    ctx.db.eraseIfEmpty(args[0]);

    if (!count) {
        return RespValue::bulkString(popped.front());
    }
    return RespValue::bulkStringArray(popped);
}

RespValue lpush(CommandContext& ctx, const Args& args) { return push(ctx, args, End::Left); }
RespValue rpush(CommandContext& ctx, const Args& args) { return push(ctx, args, End::Right); }
RespValue lpop(CommandContext& ctx, const Args& args) { return pop(ctx, args, End::Left); }
RespValue rpop(CommandContext& ctx, const Args& args) { return pop(ctx, args, End::Right); }

// ---- Inspection -------------------------------------------------------------

RespValue llen(CommandContext& ctx, const Args& args) {
    const ListValue* list = ctx.db.find<ListValue>(args[0]);
    return RespValue::integer(list ? static_cast<int64_t>(list->size()) : 0);
}

// LRANGE key start stop  (both ends inclusive, negative indexes allowed)
RespValue lrange(CommandContext& ctx, const Args& args) {
    const auto start = parseInt64(args[1]);
    const auto stop = parseInt64(args[2]);
    if (!start || !stop) {
        return errors::notInteger();
    }

    const ListValue* list = ctx.db.find<ListValue>(args[0]);
    if (!list || list->empty()) {
        return RespValue::array({});
    }

    const int64_t size = static_cast<int64_t>(list->size());
    const int64_t first = std::max<int64_t>(0, normalizeIndex(*start, list->size()));
    const int64_t last = std::min<int64_t>(size - 1, normalizeIndex(*stop, list->size()));

    std::vector<std::string> range;
    for (int64_t i = first; i <= last; ++i) {
        range.push_back((*list)[static_cast<size_t>(i)]);
    }
    return RespValue::bulkStringArray(range);
}

RespValue lindex(CommandContext& ctx, const Args& args) {
    const auto index = parseInt64(args[1]);
    if (!index) {
        return errors::notInteger();
    }
    const ListValue* list = ctx.db.find<ListValue>(args[0]);
    if (!list) {
        return RespValue::null();
    }
    const int64_t i = normalizeIndex(*index, list->size());
    if (i < 0 || i >= static_cast<int64_t>(list->size())) {
        return RespValue::null();
    }
    return RespValue::bulkString((*list)[static_cast<size_t>(i)]);
}

// ---- Modification -------------------------------------------------------------

RespValue lset(CommandContext& ctx, const Args& args) {
    const auto index = parseInt64(args[1]);
    if (!index) {
        return errors::notInteger();
    }
    ListValue* list = ctx.db.find<ListValue>(args[0]);
    if (!list) {
        return RespValue::error("ERR no such key");
    }
    const int64_t i = normalizeIndex(*index, list->size());
    if (i < 0 || i >= static_cast<int64_t>(list->size())) {
        return RespValue::error("ERR index out of range");
    }
    (*list)[static_cast<size_t>(i)] = args[2];
    return RespValue::ok();
}

// LREM key count element
//   count > 0: remove the first `count` matches (head to tail)
//   count < 0: remove the last `|count|` matches (tail to head)
//   count = 0: remove all matches
RespValue lrem(CommandContext& ctx, const Args& args) {
    const auto count = parseInt64(args[1]);
    if (!count) {
        return errors::notInteger();
    }
    ListValue* list = ctx.db.find<ListValue>(args[0]);
    if (!list) {
        return RespValue::integer(0);
    }

    const std::string& element = args[2];
    const int64_t limit = *count == 0 ? INT64_MAX : std::abs(*count);
    int64_t removed = 0;

    if (*count >= 0) {
        for (auto it = list->begin(); it != list->end() && removed < limit;) {
            if (*it == element) {
                it = list->erase(it);
                ++removed;
            } else {
                ++it;
            }
        }
    } else {
        // Walk backwards using indexes, since erasing invalidates reverse iterators.
        for (size_t i = list->size(); i-- > 0 && removed < limit;) {
            if ((*list)[i] == element) {
                list->erase(list->begin() + static_cast<std::ptrdiff_t>(i));
                ++removed;
            }
        }
    }

    ctx.db.eraseIfEmpty(args[0]);
    return RespValue::integer(removed);
}

}  // namespace

void registerListCommands(CommandRegistry& registry) {
    //            name      min  max         handler
    registry.add({"LPUSH",  2,   kUnlimited, lpush});
    registry.add({"RPUSH",  2,   kUnlimited, rpush});
    registry.add({"LPOP",   1,   2,          lpop});
    registry.add({"RPOP",   1,   2,          rpop});
    registry.add({"LLEN",   1,   1,          llen});
    registry.add({"LRANGE", 3,   3,          lrange});
    registry.add({"LINDEX", 2,   2,          lindex});
    registry.add({"LSET",   3,   3,          lset});
    registry.add({"LREM",   3,   3,          lrem});
}

}  // namespace redis

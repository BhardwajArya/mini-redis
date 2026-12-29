// Commands for the set type: an unordered collection of unique strings.

#include "commands/Commands.hpp"

namespace redis {

namespace {

RespValue sadd(CommandContext& ctx, const Args& args) {
    SetValue& set = ctx.db.findOrCreate<SetValue>(args[0]);
    int64_t added = 0;
    for (size_t i = 1; i < args.size(); ++i) {
        if (set.insert(args[i]).second) ++added;
    }
    return RespValue::integer(added);
}

RespValue srem(CommandContext& ctx, const Args& args) {
    SetValue* set = ctx.db.find<SetValue>(args[0]);
    if (!set) {
        return RespValue::integer(0);
    }
    int64_t removed = 0;
    for (size_t i = 1; i < args.size(); ++i) {
        removed += static_cast<int64_t>(set->erase(args[i]));
    }
    ctx.db.eraseIfEmpty(args[0]);
    return RespValue::integer(removed);
}

RespValue sismember(CommandContext& ctx, const Args& args) {
    const SetValue* set = ctx.db.find<SetValue>(args[0]);
    return RespValue::integer(set && set->count(args[1]) ? 1 : 0);
}

RespValue scard(CommandContext& ctx, const Args& args) {
    const SetValue* set = ctx.db.find<SetValue>(args[0]);
    return RespValue::integer(set ? static_cast<int64_t>(set->size()) : 0);
}

RespValue toReply(const SetValue& set) {
    return RespValue::bulkStringArray(std::vector<std::string>(set.begin(), set.end()));
}

RespValue smembers(CommandContext& ctx, const Args& args) {
    const SetValue* set = ctx.db.find<SetValue>(args[0]);
    return set ? toReply(*set) : RespValue::array({});
}

// ---- Set algebra --------------------------------------------------------------
// A missing key behaves like an empty set.

SetValue loadSet(CommandContext& ctx, const std::string& key) {
    const SetValue* set = ctx.db.find<SetValue>(key);
    return set ? *set : SetValue{};
}

RespValue sinter(CommandContext& ctx, const Args& args) {
    SetValue result = loadSet(ctx, args[0]);
    for (size_t i = 1; i < args.size(); ++i) {
        const SetValue other = loadSet(ctx, args[i]);
        for (auto it = result.begin(); it != result.end();) {
            it = other.count(*it) ? std::next(it) : result.erase(it);
        }
    }
    return toReply(result);
}

RespValue sunion(CommandContext& ctx, const Args& args) {
    SetValue result;
    for (const auto& key : args) {
        const SetValue members = loadSet(ctx, key);
        result.insert(members.begin(), members.end());
    }
    return toReply(result);
}

RespValue sdiff(CommandContext& ctx, const Args& args) {
    SetValue result = loadSet(ctx, args[0]);
    for (size_t i = 1; i < args.size(); ++i) {
        for (const auto& member : loadSet(ctx, args[i])) {
            result.erase(member);
        }
    }
    return toReply(result);
}

}  // namespace

void registerSetCommands(CommandRegistry& registry) {
    //            name         min  max         handler
    registry.add({"SADD",      2,   kUnlimited, sadd});
    registry.add({"SREM",      2,   kUnlimited, srem});
    registry.add({"SISMEMBER", 2,   2,          sismember});
    registry.add({"SCARD",     1,   1,          scard});
    registry.add({"SMEMBERS",  1,   1,          smembers});
    registry.add({"SINTER",    1,   kUnlimited, sinter});
    registry.add({"SUNION",    1,   kUnlimited, sunion});
    registry.add({"SDIFF",     1,   kUnlimited, sdiff});
}

}  // namespace redis

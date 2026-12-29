// Commands that work on keys regardless of the type of value they hold.

#include "commands/Commands.hpp"
#include "util/StringUtils.hpp"

namespace redis {

namespace {

RespValue del(CommandContext& ctx, const Args& args) {
    int64_t deleted = 0;
    for (const auto& key : args) {
        if (ctx.db.erase(key)) ++deleted;
    }
    return RespValue::integer(deleted);
}

RespValue exists(CommandContext& ctx, const Args& args) {
    int64_t found = 0;
    for (const auto& key : args) {
        if (ctx.db.exists(key)) ++found;
    }
    return RespValue::integer(found);
}

RespValue keys(CommandContext& ctx, const Args& args) {
    return RespValue::bulkStringArray(ctx.db.keys(args[0]));
}

RespValue type(CommandContext& ctx, const Args& args) {
    const Value* value = ctx.db.get(args[0]);
    return RespValue::simpleString(value ? typeName(*value) : "none");
}

RespValue rename(CommandContext& ctx, const Args& args) {
    if (!ctx.db.rename(args[0], args[1])) {
        return RespValue::error("ERR no such key");
    }
    return RespValue::ok();
}

RespValue dbsize(CommandContext& ctx, const Args&) {
    return RespValue::integer(static_cast<int64_t>(ctx.db.size()));
}

RespValue flushdb(CommandContext& ctx, const Args&) {
    ctx.db.clear();
    return RespValue::ok();
}

// ---- Expiry -----------------------------------------------------------------

// Shared by EXPIRE (seconds) and PEXPIRE (milliseconds).
RespValue expireWithUnit(CommandContext& ctx, const Args& args, int64_t msPerUnit) {
    const auto amount = parseInt64(args[1]);
    if (!amount) {
        return errors::notInteger();
    }
    const TimestampMs expiresAt = ctx.db.now() + *amount * msPerUnit;
    // A deadline in the past deletes the key straight away, as in Redis.
    if (expiresAt <= ctx.db.now()) {
        return RespValue::integer(ctx.db.erase(args[0]) ? 1 : 0);
    }
    return RespValue::integer(ctx.db.setExpiry(args[0], expiresAt) ? 1 : 0);
}

RespValue expire(CommandContext& ctx, const Args& args) { return expireWithUnit(ctx, args, 1000); }
RespValue pexpire(CommandContext& ctx, const Args& args) { return expireWithUnit(ctx, args, 1); }

// Shared by TTL and PTTL. Redis returns -2 for a missing key, -1 for no expiry.
RespValue ttlWithUnit(CommandContext& ctx, const Args& args, int64_t msPerUnit) {
    if (!ctx.db.exists(args[0])) {
        return RespValue::integer(-2);
    }
    const auto expiresAt = ctx.db.expiryOf(args[0]);
    if (!expiresAt) {
        return RespValue::integer(-1);
    }
    const int64_t remainingMs = *expiresAt - ctx.db.now();
    // Round up so a key with 1500ms left reports TTL 2, like Redis.
    return RespValue::integer((remainingMs + msPerUnit - 1) / msPerUnit);
}

RespValue ttl(CommandContext& ctx, const Args& args) { return ttlWithUnit(ctx, args, 1000); }
RespValue pttl(CommandContext& ctx, const Args& args) { return ttlWithUnit(ctx, args, 1); }

RespValue persist(CommandContext& ctx, const Args& args) {
    return RespValue::integer(ctx.db.clearExpiry(args[0]) ? 1 : 0);
}

}  // namespace

void registerKeyCommands(CommandRegistry& registry) {
    //            name        min  max         handler
    registry.add({"DEL",      1,   kUnlimited, del});
    registry.add({"EXISTS",   1,   kUnlimited, exists});
    registry.add({"KEYS",     1,   1,          keys});
    registry.add({"TYPE",     1,   1,          type});
    registry.add({"RENAME",   2,   2,          rename});
    registry.add({"DBSIZE",   0,   0,          dbsize});
    registry.add({"FLUSHDB",  0,   1,          flushdb});
    registry.add({"FLUSHALL", 0,   1,          flushdb});
    registry.add({"EXPIRE",   2,   2,          expire});
    registry.add({"PEXPIRE",  2,   2,          pexpire});
    registry.add({"TTL",      1,   1,          ttl});
    registry.add({"PTTL",     1,   1,          pttl});
    registry.add({"PERSIST",  1,   1,          persist});
}

}  // namespace redis

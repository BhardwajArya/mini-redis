// Commands for the string type (which also covers integers stored as text).

#include <limits>

#include "commands/Commands.hpp"
#include "util/StringUtils.hpp"

namespace redis {

namespace {

// SET key value [NX | XX] [GET] [EX seconds | PX milliseconds | KEEPTTL]
RespValue set(CommandContext& ctx, const Args& args) {
    const std::string& key = args[0];
    const std::string& value = args[1];

    bool onlyIfMissing = false;   // NX
    bool onlyIfExists = false;    // XX
    bool returnOldValue = false;  // GET
    bool keepTtl = false;         // KEEPTTL
    std::optional<TimestampMs> expiresAt;

    // Parse the optional flags after "key value".
    for (size_t i = 2; i < args.size(); ++i) {
        const std::string option = toUpper(args[i]);
        const bool hasNext = i + 1 < args.size();

        if (option == "NX") {
            onlyIfMissing = true;
        } else if (option == "XX") {
            onlyIfExists = true;
        } else if (option == "GET") {
            returnOldValue = true;
        } else if (option == "KEEPTTL") {
            keepTtl = true;
        } else if ((option == "EX" || option == "PX") && hasNext && !expiresAt) {
            const auto amount = parseInt64(args[++i]);
            if (!amount) return errors::notInteger();
            if (*amount <= 0) return RespValue::error("ERR invalid expire time in 'set' command");
            expiresAt = ctx.db.now() + *amount * (option == "EX" ? 1000 : 1);
        } else {
            return errors::syntax();
        }
    }
    if ((onlyIfMissing && onlyIfExists) || (keepTtl && expiresAt)) {
        return errors::syntax();
    }

    // Look up the current value (this also throws WRONGTYPE for GET on a non-string).
    std::optional<std::string> oldValue;
    if (returnOldValue) {
        if (const StringValue* current = ctx.db.find<StringValue>(key)) oldValue = *current;
    }
    const bool keyExists = ctx.db.exists(key);
    const auto previousExpiry = ctx.db.expiryOf(key);

    const bool conditionFailed = (onlyIfMissing && keyExists) || (onlyIfExists && !keyExists);
    if (!conditionFailed) {
        ctx.db.set(key, value);
        if (expiresAt) {
            ctx.db.setExpiry(key, *expiresAt);
        } else if (keepTtl && previousExpiry) {
            ctx.db.setExpiry(key, *previousExpiry);
        }
    }

    if (returnOldValue) {
        return oldValue ? RespValue::bulkString(*oldValue) : RespValue::null();
    }
    return conditionFailed ? RespValue::null() : RespValue::ok();
}

RespValue get(CommandContext& ctx, const Args& args) {
    const StringValue* value = ctx.db.find<StringValue>(args[0]);
    return value ? RespValue::bulkString(*value) : RespValue::null();
}

RespValue getdel(CommandContext& ctx, const Args& args) {
    const StringValue* value = ctx.db.find<StringValue>(args[0]);
    if (!value) {
        return RespValue::null();
    }
    RespValue reply = RespValue::bulkString(*value);
    ctx.db.erase(args[0]);
    return reply;
}

RespValue mset(CommandContext& ctx, const Args& args) {
    if (args.size() % 2 != 0) {
        return errors::wrongArgCount("MSET");
    }
    for (size_t i = 0; i < args.size(); i += 2) {
        ctx.db.set(args[i], args[i + 1]);
    }
    return RespValue::ok();
}

RespValue mget(CommandContext& ctx, const Args& args) {
    std::vector<RespValue> values;
    for (const auto& key : args) {
        // MGET never fails with WRONGTYPE; non-strings just come back as nil.
        const Value* value = ctx.db.get(key);
        const auto* text = value ? std::get_if<StringValue>(value) : nullptr;
        values.push_back(text ? RespValue::bulkString(*text) : RespValue::null());
    }
    return RespValue::array(std::move(values));
}

// Shared by INCR, DECR, INCRBY and DECRBY.
RespValue incrementBy(CommandContext& ctx, const std::string& key, int64_t delta) {
    StringValue* current = ctx.db.find<StringValue>(key);

    int64_t number = 0;
    if (current) {
        const auto parsed = parseInt64(*current);
        if (!parsed) return errors::notInteger();
        number = *parsed;
    }

    const bool overflows =
        (delta > 0 && number > std::numeric_limits<int64_t>::max() - delta) ||
        (delta < 0 && number < std::numeric_limits<int64_t>::min() - delta);
    if (overflows) {
        return RespValue::error("ERR increment or decrement would overflow");
    }
    number += delta;

    // Update in place so an existing TTL is preserved, as in Redis.
    ctx.db.findOrCreate<StringValue>(key) = std::to_string(number);
    return RespValue::integer(number);
}

RespValue incr(CommandContext& ctx, const Args& args) { return incrementBy(ctx, args[0], 1); }
RespValue decr(CommandContext& ctx, const Args& args) { return incrementBy(ctx, args[0], -1); }

RespValue incrby(CommandContext& ctx, const Args& args) {
    const auto delta = parseInt64(args[1]);
    return delta ? incrementBy(ctx, args[0], *delta) : errors::notInteger();
}

RespValue decrby(CommandContext& ctx, const Args& args) {
    const auto delta = parseInt64(args[1]);
    if (!delta || *delta == std::numeric_limits<int64_t>::min()) return errors::notInteger();
    return incrementBy(ctx, args[0], -*delta);
}

RespValue append(CommandContext& ctx, const Args& args) {
    StringValue& value = ctx.db.findOrCreate<StringValue>(args[0]);
    value += args[1];
    return RespValue::integer(static_cast<int64_t>(value.size()));
}

RespValue strlen(CommandContext& ctx, const Args& args) {
    const StringValue* value = ctx.db.find<StringValue>(args[0]);
    return RespValue::integer(value ? static_cast<int64_t>(value->size()) : 0);
}

}  // namespace

void registerStringCommands(CommandRegistry& registry) {
    //            name      min  max         handler
    registry.add({"SET",    2,   kUnlimited, set});
    registry.add({"GET",    1,   1,          get});
    registry.add({"GETDEL", 1,   1,          getdel});
    registry.add({"MSET",   2,   kUnlimited, mset});
    registry.add({"MGET",   1,   kUnlimited, mget});
    registry.add({"INCR",   1,   1,          incr});
    registry.add({"DECR",   1,   1,          decr});
    registry.add({"INCRBY", 2,   2,          incrby});
    registry.add({"DECRBY", 2,   2,          decrby});
    registry.add({"APPEND", 2,   2,          append});
    registry.add({"STRLEN", 1,   1,          strlen});
}

}  // namespace redis

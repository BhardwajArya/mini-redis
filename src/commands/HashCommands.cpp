// Commands for the hash type: a map of field -> value stored under one key.

#include "commands/Commands.hpp"
#include "util/StringUtils.hpp"

namespace redis {

namespace {

// HSET key field value [field value ...]  -> number of *new* fields
RespValue hset(CommandContext& ctx, const Args& args) {
    if (args.size() % 2 != 1) {
        return errors::wrongArgCount("HSET");
    }
    HashValue& hash = ctx.db.findOrCreate<HashValue>(args[0]);
    int64_t added = 0;
    for (size_t i = 1; i < args.size(); i += 2) {
        const bool isNew = hash.insert_or_assign(args[i], args[i + 1]).second;
        if (isNew) ++added;
    }
    return RespValue::integer(added);
}

RespValue hget(CommandContext& ctx, const Args& args) {
    const HashValue* hash = ctx.db.find<HashValue>(args[0]);
    if (!hash) {
        return RespValue::null();
    }
    const auto field = hash->find(args[1]);
    return field == hash->end() ? RespValue::null() : RespValue::bulkString(field->second);
}

RespValue hmget(CommandContext& ctx, const Args& args) {
    const HashValue* hash = ctx.db.find<HashValue>(args[0]);
    std::vector<RespValue> values;
    for (size_t i = 1; i < args.size(); ++i) {
        const std::string* value = nullptr;
        if (hash) {
            const auto field = hash->find(args[i]);
            if (field != hash->end()) value = &field->second;
        }
        values.push_back(value ? RespValue::bulkString(*value) : RespValue::null());
    }
    return RespValue::array(std::move(values));
}

RespValue hdel(CommandContext& ctx, const Args& args) {
    HashValue* hash = ctx.db.find<HashValue>(args[0]);
    if (!hash) {
        return RespValue::integer(0);
    }
    int64_t removed = 0;
    for (size_t i = 1; i < args.size(); ++i) {
        removed += static_cast<int64_t>(hash->erase(args[i]));
    }
    ctx.db.eraseIfEmpty(args[0]);
    return RespValue::integer(removed);
}

RespValue hexists(CommandContext& ctx, const Args& args) {
    const HashValue* hash = ctx.db.find<HashValue>(args[0]);
    return RespValue::integer(hash && hash->count(args[1]) ? 1 : 0);
}

RespValue hlen(CommandContext& ctx, const Args& args) {
    const HashValue* hash = ctx.db.find<HashValue>(args[0]);
    return RespValue::integer(hash ? static_cast<int64_t>(hash->size()) : 0);
}

// HGETALL, HKEYS and HVALS differ only in what they include per field.
enum class Include { FieldsAndValues, Fields, Values };

RespValue listHash(CommandContext& ctx, const std::string& key, Include include) {
    const HashValue* hash = ctx.db.find<HashValue>(key);
    std::vector<std::string> out;
    if (hash) {
        for (const auto& [field, value] : *hash) {
            if (include != Include::Values) out.push_back(field);
            if (include != Include::Fields) out.push_back(value);
        }
    }
    return RespValue::bulkStringArray(out);
}

RespValue hgetall(CommandContext& ctx, const Args& args) {
    return listHash(ctx, args[0], Include::FieldsAndValues);
}
RespValue hkeys(CommandContext& ctx, const Args& args) {
    return listHash(ctx, args[0], Include::Fields);
}
RespValue hvals(CommandContext& ctx, const Args& args) {
    return listHash(ctx, args[0], Include::Values);
}

RespValue hincrby(CommandContext& ctx, const Args& args) {
    const auto delta = parseInt64(args[2]);
    if (!delta) {
        return errors::notInteger();
    }
    // Read the current value first, so a failed increment changes nothing.
    int64_t current = 0;
    if (const HashValue* hash = ctx.db.find<HashValue>(args[0])) {
        const auto field = hash->find(args[1]);
        if (field != hash->end()) {
            const auto parsed = parseInt64(field->second);
            if (!parsed) return RespValue::error("ERR hash value is not an integer");
            current = *parsed;
        }
    }

    const auto updated = checkedAdd(current, *delta);
    if (!updated) {
        return RespValue::error("ERR increment or decrement would overflow");
    }
    ctx.db.findOrCreate<HashValue>(args[0])[args[1]] = std::to_string(*updated);
    return RespValue::integer(*updated);
}

}  // namespace

void registerHashCommands(CommandRegistry& registry) {
    //            name       min  max         handler
    registry.add({"HSET",    3,   kUnlimited, hset});
    registry.add({"HGET",    2,   2,          hget});
    registry.add({"HMGET",   2,   kUnlimited, hmget});
    registry.add({"HDEL",    2,   kUnlimited, hdel});
    registry.add({"HEXISTS", 2,   2,          hexists});
    registry.add({"HLEN",    1,   1,          hlen});
    registry.add({"HGETALL", 1,   1,          hgetall});
    registry.add({"HKEYS",   1,   1,          hkeys});
    registry.add({"HVALS",   1,   1,          hvals});
    registry.add({"HINCRBY", 3,   3,          hincrby});
}

}  // namespace redis

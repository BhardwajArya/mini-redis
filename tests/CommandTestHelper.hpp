#pragma once

#include <string>
#include <vector>

#include "commands/Commands.hpp"
#include "store/Database.hpp"

// Runs commands against a fresh database without any networking, and gives
// tests control over the clock so expiry can be tested without sleeping.
class CommandRunner {
public:
    CommandRunner() {
        redis::registerAllCommands(registry);
        db.setClock([this] { return currentTimeMs; });
    }

    redis::RespValue run(const std::vector<std::string>& words) {
        redis::CommandContext context(db, client);
        return registry.execute(context, redis::RespValue::bulkStringArray(words));
    }

    void advanceTimeMs(int64_t ms) { currentTimeMs += ms; }

    redis::Database db;
    redis::ClientState client;  // acts as a single connected client
    redis::CommandRegistry registry;
    int64_t currentTimeMs = 1'000'000;
};

// Shorthands for expected replies.
inline redis::RespValue ok() { return redis::RespValue::ok(); }
inline redis::RespValue nil() { return redis::RespValue::null(); }
inline redis::RespValue integer(int64_t n) { return redis::RespValue::integer(n); }
inline redis::RespValue bulk(const std::string& s) { return redis::RespValue::bulkString(s); }
inline redis::RespValue bulks(const std::vector<std::string>& items) {
    return redis::RespValue::bulkStringArray(items);
}
inline bool isError(const redis::RespValue& value) {
    return value.type() == redis::RespValue::Type::Error;
}

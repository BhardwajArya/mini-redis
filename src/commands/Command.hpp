#pragma once

#include <cstddef>
#include <functional>
#include <limits>
#include <string>
#include <vector>

#include "commands/ClientState.hpp"
#include "pubsub/PubSub.hpp"
#include "resp/RespValue.hpp"
#include "store/Database.hpp"

namespace redis {

// The arguments of a command, *excluding* the command name itself.
// For "SET name arya", args = {"name", "arya"}.
using Args = std::vector<std::string>;

// Everything a command handler may need besides its arguments.
struct CommandContext {
    CommandContext(Database& database, ClientState& clientState, PubSub& pubsubHub)
        : db(database), client(clientState), pubsub(pubsubHub) {}

    Database& db;
    ClientState& client;  // the client that sent this command
    PubSub& pubsub;

    // Set by QUIT: the server closes the connection after sending the reply.
    bool closeConnection = false;
};

using CommandHandler = std::function<RespValue(CommandContext&, const Args&)>;

// Use as maxArgs for commands that accept any number of arguments.
constexpr size_t kUnlimited = std::numeric_limits<size_t>::max();

struct CommandSpec {
    std::string name;  // e.g. "GET" (case-insensitive)
    size_t minArgs;    // arguments excluding the command name
    size_t maxArgs;
    CommandHandler handler;
};

// Standard error replies, shared by all command families.
namespace errors {
inline RespValue wrongArgCount(const std::string& name) {
    return RespValue::error("ERR wrong number of arguments for '" + name + "' command");
}
inline RespValue syntax() { return RespValue::error("ERR syntax error"); }
inline RespValue notInteger() {
    return RespValue::error("ERR value is not an integer or out of range");
}
}  // namespace errors

}  // namespace redis

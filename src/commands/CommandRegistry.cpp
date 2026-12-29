#include "commands/CommandRegistry.hpp"

#include "util/StringUtils.hpp"

namespace redis {

namespace {

// Commands that control a transaction run immediately even inside MULTI.
bool controlsTransaction(const std::string& name) {
    return name == "EXEC" || name == "DISCARD" || name == "MULTI";
}

// The only commands a client may run while it is subscribed to something.
bool allowedWhileSubscribed(const std::string& name) {
    return name == "SUBSCRIBE" || name == "PSUBSCRIBE" || name == "UNSUBSCRIBE" ||
           name == "PUNSUBSCRIBE" || name == "PING" || name == "QUIT";
}

}  // namespace

void CommandRegistry::add(CommandSpec spec) {
    spec.name = toUpper(spec.name);
    commands_[spec.name] = std::move(spec);
}

RespValue CommandRegistry::execute(CommandContext& context, const RespValue& request) const {
    if (request.type() != RespValue::Type::Array || request.items().empty()) {
        return RespValue::error("ERR invalid request: expected a non-empty array");
    }

    // Unpack the array of bulk strings into plain std::strings.
    Args args;
    args.reserve(request.items().size() - 1);
    for (const auto& item : request.items()) {
        if (item.type() != RespValue::Type::BulkString) {
            return RespValue::error("ERR invalid request: arguments must be bulk strings");
        }
        args.push_back(item.text());
    }

    const std::string name = toUpper(args.front());
    args.erase(args.begin());

    auto& transaction = context.client.transaction;

    const auto found = commands_.find(name);
    if (found == commands_.end()) {
        if (transaction.active) transaction.hasErrors = true;  // EXEC will refuse to run
        return RespValue::error("ERR unknown command '" + name + "'");
    }

    const CommandSpec& command = found->second;
    if (args.size() < command.minArgs || args.size() > command.maxArgs) {
        if (transaction.active) transaction.hasErrors = true;
        return errors::wrongArgCount(name);
    }

    // A subscribed connection only listens for messages (Redis' RESP2 rule).
    if (context.client.subscriptionCount() > 0 && !allowedWhileSubscribed(name)) {
        return RespValue::error("ERR Can't execute '" + toLower(name) +
                                "': only (P)SUBSCRIBE / (P)UNSUBSCRIBE / PING / QUIT are "
                                "allowed in this context");
    }

    // Inside MULTI: remember the command for EXEC instead of running it now.
    if (transaction.active && !controlsTransaction(name)) {
        transaction.queuedCommands.push_back(request);
        return RespValue::simpleString("QUEUED");
    }

    try {
        return command.handler(context, args);
    } catch (const WrongTypeError& error) {
        return RespValue::error(error.what());
    }
}

}  // namespace redis

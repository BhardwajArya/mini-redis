#include "commands/CommandRegistry.hpp"

#include "util/StringUtils.hpp"

namespace redis {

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

    const auto found = commands_.find(name);
    if (found == commands_.end()) {
        return RespValue::error("ERR unknown command '" + name + "'");
    }

    const CommandSpec& command = found->second;
    if (args.size() < command.minArgs || args.size() > command.maxArgs) {
        return errors::wrongArgCount(name);
    }
    try {
        return command.handler(context, args);
    } catch (const WrongTypeError& error) {
        return RespValue::error(error.what());
    }
}

}  // namespace redis

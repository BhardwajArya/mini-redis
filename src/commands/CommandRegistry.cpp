#include "commands/CommandRegistry.hpp"

#include <algorithm>
#include <cctype>

namespace redis {

namespace {

std::string toUpper(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return text;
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

    const auto found = commands_.find(name);
    if (found == commands_.end()) {
        return RespValue::error("ERR unknown command '" + name + "'");
    }

    const CommandSpec& command = found->second;
    if (args.size() < command.minArgs || args.size() > command.maxArgs) {
        return errors::wrongArgCount(name);
    }
    return command.handler(context, args);
}

}  // namespace redis

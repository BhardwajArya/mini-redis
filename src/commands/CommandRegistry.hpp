#pragma once

#include <string>
#include <unordered_map>

#include "commands/Command.hpp"

namespace redis {

// Maps command names to their handlers and runs incoming requests.
class CommandRegistry {
public:
    void add(CommandSpec spec);

    // Run one client request (a RESP array of bulk strings) and return the reply.
    RespValue execute(CommandContext& context, const RespValue& request) const;

    size_t size() const { return commands_.size(); }

private:
    std::unordered_map<std::string, CommandSpec> commands_;
};

}  // namespace redis

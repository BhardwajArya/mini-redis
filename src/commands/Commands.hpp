#pragma once

#include "commands/CommandRegistry.hpp"

namespace redis {

// Each command family lives in its own .cpp file and exposes one function
// that adds its commands to the registry.
void registerConnectionCommands(CommandRegistry& registry);

// Registers every command the server supports.
inline void registerAllCommands(CommandRegistry& registry) {
    registerConnectionCommands(registry);
}

}  // namespace redis

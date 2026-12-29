#pragma once

#include "commands/CommandRegistry.hpp"

namespace redis {

// Each command family lives in its own .cpp file and exposes one function
// that adds its commands to the registry.
void registerConnectionCommands(CommandRegistry& registry);
void registerKeyCommands(CommandRegistry& registry);
void registerStringCommands(CommandRegistry& registry);
void registerListCommands(CommandRegistry& registry);
void registerHashCommands(CommandRegistry& registry);
void registerSetCommands(CommandRegistry& registry);

// Registers every command the server supports.
inline void registerAllCommands(CommandRegistry& registry) {
    registerConnectionCommands(registry);
    registerKeyCommands(registry);
    registerStringCommands(registry);
    registerListCommands(registry);
    registerHashCommands(registry);
    registerSetCommands(registry);
}

}  // namespace redis

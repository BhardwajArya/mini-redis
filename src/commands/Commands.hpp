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
void registerSortedSetCommands(CommandRegistry& registry);
void registerTransactionCommands(CommandRegistry& registry);
void registerPubSubCommands(CommandRegistry& registry);

// SAVE needs to know where to write, so it is registered separately by main().
void registerPersistenceCommands(CommandRegistry& registry, const std::string& snapshotPath);

// Registers every command that needs nothing but the database.
inline void registerAllCommands(CommandRegistry& registry) {
    registerConnectionCommands(registry);
    registerKeyCommands(registry);
    registerStringCommands(registry);
    registerListCommands(registry);
    registerHashCommands(registry);
    registerSetCommands(registry);
    registerSortedSetCommands(registry);
    registerTransactionCommands(registry);
    registerPubSubCommands(registry);
}

}  // namespace redis

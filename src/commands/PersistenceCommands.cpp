// Commands that write the database to disk.

#include "commands/Commands.hpp"
#include "persistence/Snapshot.hpp"

namespace redis {

void registerPersistenceCommands(CommandRegistry& registry, const std::string& snapshotPath) {
    // The handler needs the file path, so it is a lambda that captures it.
    registry.add({"SAVE", 0, 0, [snapshotPath](CommandContext& ctx, const Args&) {
                      if (!snapshot::save(ctx.db, snapshotPath)) {
                          return RespValue::error("ERR failed to save snapshot");
                      }
                      return RespValue::ok();
                  }});
}

}  // namespace redis

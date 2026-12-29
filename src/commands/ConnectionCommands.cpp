// Commands about the connection itself rather than any data.

#include "commands/Commands.hpp"

namespace redis {

namespace {

RespValue ping(CommandContext&, const Args& args) {
    if (args.empty()) {
        return RespValue::simpleString("PONG");
    }
    return RespValue::bulkString(args[0]);
}

RespValue echo(CommandContext&, const Args& args) { return RespValue::bulkString(args[0]); }

RespValue quit(CommandContext& context, const Args&) {
    context.closeConnection = true;
    return RespValue::ok();
}

// redis-cli sends "COMMAND DOCS" when it starts; an empty reply keeps it happy.
RespValue command(CommandContext&, const Args&) { return RespValue::array({}); }

}  // namespace

void registerConnectionCommands(CommandRegistry& registry) {
    //            name       min  max         handler
    registry.add({"PING",    0,   1,          ping});
    registry.add({"ECHO",    1,   1,          echo});
    registry.add({"QUIT",    0,   0,          quit});
    registry.add({"COMMAND", 0,   kUnlimited, command});
}

}  // namespace redis

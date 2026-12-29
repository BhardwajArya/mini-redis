#pragma once

#include <vector>

#include "resp/RespValue.hpp"

namespace redis {

// State that belongs to one connected client and lasts between its commands.
// The server keeps one per connection; tests can simply create one.
struct ClientState {
    // MULTI ... EXEC: commands are queued instead of run, then run all at once.
    struct Transaction {
        bool active = false;
        bool hasErrors = false;  // a queued command was invalid -> EXEC aborts
        std::vector<RespValue> queuedCommands;
    };

    Transaction transaction;
};

}  // namespace redis

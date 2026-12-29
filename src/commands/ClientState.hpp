#pragma once

#include <functional>
#include <string>
#include <unordered_set>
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

    // Pub/Sub: what this client is subscribed to. Kept in sync by PubSub.
    std::unordered_set<std::string> channels;
    std::unordered_set<std::string> patterns;
    size_t subscriptionCount() const { return channels.size() + patterns.size(); }

    // Sends a message to this client outside the normal request/reply flow,
    // e.g. when someone PUBLISHes to a channel it is subscribed to.
    std::function<void(const RespValue&)> send;
};

}  // namespace redis

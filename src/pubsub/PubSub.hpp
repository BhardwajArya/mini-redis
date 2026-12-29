#pragma once

#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "commands/ClientState.hpp"

namespace redis {

// Routes PUBLISHed messages to subscribed clients.
//
//   SUBSCRIBE news           receive messages published to exactly "news"
//   PSUBSCRIBE news.*        receive messages for any channel matching the glob
//
// Clients are identified by a pointer to their ClientState, which lives as
// long as the connection. The server must call removeClient() on disconnect.
//
// Each subscription is recorded twice: here (channel -> clients, for fast
// publishing) and in the client's own ClientState (for UNSUBSCRIBE with no
// arguments and for cleanup on disconnect).
class PubSub {
public:
    // Each returns true if the subscription changed (false for a no-op).
    bool subscribe(ClientState& client, const std::string& channel);
    bool unsubscribe(ClientState& client, const std::string& channel);
    bool psubscribe(ClientState& client, const std::string& pattern);
    bool punsubscribe(ClientState& client, const std::string& pattern);

    // Delivers `message` to every matching subscriber.
    // Returns how many clients received it.
    size_t publish(const std::string& channel, const std::string& message);

    void removeClient(ClientState& client);

    // Channels with at least one subscriber that match `pattern` (PUBSUB CHANNELS).
    std::vector<std::string> activeChannels(const std::string& pattern) const;
    size_t subscriberCount(const std::string& channel) const;

private:
    using Subscribers = std::unordered_set<ClientState*>;

    std::unordered_map<std::string, Subscribers> channels_;
    std::unordered_map<std::string, Subscribers> patterns_;
};

}  // namespace redis

#include "pubsub/PubSub.hpp"

#include "util/StringUtils.hpp"

namespace redis {

namespace {

// Removes `client` from `table[name]`, dropping the entry once nobody is left.
void removeSubscriber(std::unordered_map<std::string, std::unordered_set<ClientState*>>& table,
                      const std::string& name, ClientState& client) {
    const auto it = table.find(name);
    if (it == table.end()) return;
    it->second.erase(&client);
    if (it->second.empty()) table.erase(it);
}

}  // namespace

bool PubSub::subscribe(ClientState& client, const std::string& channel) {
    if (!client.channels.insert(channel).second) return false;
    channels_[channel].insert(&client);
    return true;
}

bool PubSub::unsubscribe(ClientState& client, const std::string& channel) {
    if (client.channels.erase(channel) == 0) return false;
    removeSubscriber(channels_, channel, client);
    return true;
}

bool PubSub::psubscribe(ClientState& client, const std::string& pattern) {
    if (!client.patterns.insert(pattern).second) return false;
    patterns_[pattern].insert(&client);
    return true;
}

bool PubSub::punsubscribe(ClientState& client, const std::string& pattern) {
    if (client.patterns.erase(pattern) == 0) return false;
    removeSubscriber(patterns_, pattern, client);
    return true;
}

size_t PubSub::publish(const std::string& channel, const std::string& message) {
    size_t receivers = 0;

    // Exact subscribers get: ["message", channel, payload]
    if (const auto it = channels_.find(channel); it != channels_.end()) {
        const RespValue delivery = RespValue::bulkStringArray({"message", channel, message});
        for (ClientState* client : it->second) {
            client->send(delivery);
            ++receivers;
        }
    }

    // Pattern subscribers get: ["pmessage", pattern, channel, payload]
    for (const auto& [pattern, subscribers] : patterns_) {
        if (!globMatch(pattern, channel)) continue;
        const RespValue delivery =
            RespValue::bulkStringArray({"pmessage", pattern, channel, message});
        for (ClientState* client : subscribers) {
            client->send(delivery);
            ++receivers;
        }
    }
    return receivers;
}

void PubSub::removeClient(ClientState& client) {
    for (const auto& channel : client.channels) removeSubscriber(channels_, channel, client);
    for (const auto& pattern : client.patterns) removeSubscriber(patterns_, pattern, client);
    client.channels.clear();
    client.patterns.clear();
}

std::vector<std::string> PubSub::activeChannels(const std::string& pattern) const {
    std::vector<std::string> result;
    for (const auto& [channel, subscribers] : channels_) {
        if (globMatch(pattern, channel)) result.push_back(channel);
    }
    return result;
}

size_t PubSub::subscriberCount(const std::string& channel) const {
    const auto it = channels_.find(channel);
    return it == channels_.end() ? 0 : it->second.size();
}

}  // namespace redis

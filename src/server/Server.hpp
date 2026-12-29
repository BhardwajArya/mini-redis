#pragma once

#include <atomic>
#include <functional>
#include <memory>
#include <unordered_map>

#include "commands/CommandRegistry.hpp"
#include "server/Config.hpp"
#include "server/Connection.hpp"
#include "pubsub/PubSub.hpp"
#include "store/Database.hpp"

namespace redis {

// A single-threaded TCP server built around poll().
//
// Like real Redis, all commands run on one thread, one at a time. That makes
// every command atomic for free and means the data store needs no locks.
// Sockets are non-blocking, so one slow client can never stall the others.
//
// One loop iteration ("tick") looks like this:
//   1. poll() on the listening socket and every client socket
//   2. accept any new clients
//   3. read from readable clients, parse complete commands, execute them,
//      and append the replies to the client's write buffer
//   4. flush write buffers to writable clients
//   5. run periodic background work (the `onTick` callback)
class Server {
public:
    Server(const Config& config, const CommandRegistry& registry, Database& database,
           PubSub& pubsub);
    ~Server();

    Server(const Server&) = delete;
    Server& operator=(const Server&) = delete;

    // Called roughly every 100ms from the event loop, e.g. to expire keys.
    void setTickCallback(std::function<void()> onTick) { onTick_ = std::move(onTick); }

    // Blocks until stop() is called (e.g. from a signal handler).
    void run();
    void stop() { running_ = false; }

private:
    void openListeningSocket();
    void acceptNewClients();
    void handleReadable(Connection& connection);
    void handleWritable(Connection& connection);
    void processCommands(Connection& connection);
    void closeConnection(int fd);

    Config config_;
    const CommandRegistry& registry_;
    Database& database_;
    PubSub& pubsub_;
    std::function<void()> onTick_;

    int listenFd_ = -1;
    std::atomic<bool> running_{false};
    std::unordered_map<int, std::unique_ptr<Connection>> connections_;
};

}  // namespace redis

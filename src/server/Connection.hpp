#pragma once

#include <string>

#include "commands/ClientState.hpp"

namespace redis {

// Per-client state kept by the server between reads.
struct Connection {
    explicit Connection(int socketFd) : fd(socketFd) {}

    int fd;
    std::string readBuffer;   // bytes received but not yet parsed into commands
    std::string writeBuffer;  // replies waiting to be sent
    bool closeAfterWrite = false;  // e.g. after QUIT or a protocol error
    ClientState state;             // transaction queue, subscriptions, ...
};

}  // namespace redis

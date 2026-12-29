#include "server/Server.hpp"

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <vector>

#include "resp/RespParser.hpp"

namespace redis {

namespace {

constexpr int kPollTimeoutMs = 100;
constexpr size_t kReadChunkSize = 16 * 1024;
// A client that sends this much without a complete command is misbehaving.
constexpr size_t kMaxReadBuffer = 512 * 1024 * 1024;

void setNonBlocking(int fd) {
    const int flags = fcntl(fd, F_GETFL, 0);
    if (flags < 0 || fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0) {
        throw std::runtime_error(std::string("fcntl failed: ") + std::strerror(errno));
    }
}

}  // namespace

Server::Server(const Config& config, const CommandRegistry& registry, Database& database,
               PubSub& pubsub)
    : config_(config), registry_(registry), database_(database), pubsub_(pubsub) {}

Server::~Server() {
    for (auto& [fd, connection] : connections_) {
        ::close(fd);
    }
    if (listenFd_ >= 0) {
        ::close(listenFd_);
    }
}

void Server::openListeningSocket() {
    listenFd_ = ::socket(AF_INET, SOCK_STREAM, 0);
    if (listenFd_ < 0) {
        throw std::runtime_error(std::string("socket failed: ") + std::strerror(errno));
    }

    // Let us restart the server immediately without "address already in use".
    const int enable = 1;
    ::setsockopt(listenFd_, SOL_SOCKET, SO_REUSEADDR, &enable, sizeof(enable));

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(config_.port);
    if (::inet_pton(AF_INET, config_.bindAddress.c_str(), &address.sin_addr) != 1) {
        throw std::runtime_error("invalid bind address: " + config_.bindAddress);
    }

    if (::bind(listenFd_, reinterpret_cast<sockaddr*>(&address), sizeof(address)) < 0) {
        throw std::runtime_error(std::string("bind failed: ") + std::strerror(errno));
    }
    if (::listen(listenFd_, SOMAXCONN) < 0) {
        throw std::runtime_error(std::string("listen failed: ") + std::strerror(errno));
    }
    setNonBlocking(listenFd_);
}

void Server::run() {
    openListeningSocket();
    running_ = true;
    std::cout << "mini-redis listening on " << config_.bindAddress << ":" << config_.port
              << std::endl;

    std::vector<pollfd> pollList;
    while (running_) {
        // 1. Build the list of sockets to watch. Index 0 is always the listener.
        pollList.clear();
        pollList.push_back({listenFd_, POLLIN, 0});
        for (const auto& [fd, connection] : connections_) {
            short events = POLLIN;
            if (!connection->writeBuffer.empty()) {
                events |= POLLOUT;
            }
            pollList.push_back({fd, events, 0});
        }

        const int ready = ::poll(pollList.data(), pollList.size(), kPollTimeoutMs);
        if (ready < 0 && errno != EINTR) {
            throw std::runtime_error(std::string("poll failed: ") + std::strerror(errno));
        }

        // 2. New clients.
        if (ready > 0 && (pollList[0].revents & POLLIN)) {
            acceptNewClients();
        }

        // 3 + 4. Existing clients. A handler may close a connection, so look it
        // up again by fd each time instead of holding on to references.
        for (size_t i = 1; ready > 0 && i < pollList.size(); ++i) {
            const int fd = pollList[i].fd;
            const short revents = pollList[i].revents;

            if (revents & (POLLIN | POLLHUP | POLLERR)) {
                auto it = connections_.find(fd);
                if (it != connections_.end()) handleReadable(*it->second);
            }
            if (revents & POLLOUT) {
                auto it = connections_.find(fd);
                if (it != connections_.end()) handleWritable(*it->second);
            }
        }

        // 5. Background work.
        if (onTick_) {
            onTick_();
        }
    }
    std::cout << "mini-redis shutting down" << std::endl;
}

void Server::acceptNewClients() {
    // The listener is non-blocking, so accept until there is nobody waiting.
    while (true) {
        const int clientFd = ::accept(listenFd_, nullptr, nullptr);
        if (clientFd < 0) {
            if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) {
                std::cerr << "accept failed: " << std::strerror(errno) << std::endl;
            }
            return;
        }
        setNonBlocking(clientFd);
#ifdef SO_NOSIGPIPE  // macOS: don't kill the process when writing to a closed socket
        const int enable = 1;
        ::setsockopt(clientFd, SOL_SOCKET, SO_NOSIGPIPE, &enable, sizeof(enable));
#endif
        auto connection = std::make_unique<Connection>(clientFd);

        // Messages pushed to this client (e.g. PUBLISH from someone else) are
        // queued in its write buffer; the event loop flushes it on the next tick.
        // The Connection is heap-allocated, so this pointer stays valid until
        // closeConnection() destroys it (after unsubscribing it from PubSub).
        Connection* raw = connection.get();
        connection->state.send = [raw](const RespValue& message) {
            raw->writeBuffer += message.serialize();
        };

        connections_[clientFd] = std::move(connection);
    }
}

void Server::handleReadable(Connection& connection) {
    char chunk[kReadChunkSize];
    while (true) {
        const ssize_t bytesRead = ::read(connection.fd, chunk, sizeof(chunk));
        if (bytesRead > 0) {
            connection.readBuffer.append(chunk, static_cast<size_t>(bytesRead));
            continue;
        }
        if (bytesRead == 0) {  // client hung up
            closeConnection(connection.fd);
            return;
        }
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            break;  // drained everything available for now
        }
        if (errno == EINTR) {
            continue;
        }
        closeConnection(connection.fd);
        return;
    }

    if (connection.readBuffer.size() > kMaxReadBuffer) {
        closeConnection(connection.fd);
        return;
    }

    processCommands(connection);

    // Try to answer right away; poll() will finish the job if the socket is full.
    if (!connection.writeBuffer.empty()) {
        handleWritable(connection);
    }
}

void Server::processCommands(Connection& connection) {
    // A single read may contain several pipelined commands. Run all complete ones.
    size_t offset = 0;
    while (!connection.closeAfterWrite) {
        const std::string_view pending(connection.readBuffer.data() + offset,
                                       connection.readBuffer.size() - offset);
        RespParser::Result parsed = RespParser::parse(pending);

        if (parsed.status == RespParser::Status::Incomplete) {
            break;
        }
        if (parsed.status == RespParser::Status::Error) {
            connection.writeBuffer += RespValue::error("ERR " + parsed.errorMessage).serialize();
            connection.closeAfterWrite = true;
            break;
        }

        offset += parsed.consumed;

        // An empty inline line (just pressing enter in telnet) is ignored.
        if (parsed.value.type() == RespValue::Type::Array && parsed.value.items().empty()) {
            continue;
        }

        CommandContext context(database_, connection.state, pubsub_);
        const RespValue reply = registry_.execute(context, parsed.value);
        connection.writeBuffer += reply.serialize();
        if (context.closeConnection) {
            connection.closeAfterWrite = true;
        }
    }
    connection.readBuffer.erase(0, offset);
}

void Server::handleWritable(Connection& connection) {
    while (!connection.writeBuffer.empty()) {
        const ssize_t written =
            ::write(connection.fd, connection.writeBuffer.data(), connection.writeBuffer.size());
        if (written > 0) {
            connection.writeBuffer.erase(0, static_cast<size_t>(written));
            continue;
        }
        if (written < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            return;  // socket buffer full; poll() will tell us when to continue
        }
        if (written < 0 && errno == EINTR) {
            continue;
        }
        closeConnection(connection.fd);
        return;
    }

    if (connection.closeAfterWrite) {
        closeConnection(connection.fd);
    }
}

void Server::closeConnection(int fd) {
    const auto it = connections_.find(fd);
    if (it != connections_.end()) {
        pubsub_.removeClient(it->second->state);  // no more messages to a dead client
        connections_.erase(it);
    }
    ::close(fd);
}

}  // namespace redis

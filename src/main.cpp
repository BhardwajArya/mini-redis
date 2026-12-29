#include <csignal>
#include <cstdlib>
#include <iostream>
#include <string>

#include "commands/Commands.hpp"
#include "server/Config.hpp"
#include "server/Server.hpp"
#include "store/Database.hpp"

namespace {

redis::Server* gServer = nullptr;

void handleShutdownSignal(int) {
    if (gServer) gServer->stop();
}

void printUsage(const char* program) {
    std::cout << "Usage: " << program << " [--port N] [--bind ADDRESS]\n";
}

// Parses command-line flags into a Config. Exits on invalid input.
redis::Config parseArguments(int argc, char** argv) {
    redis::Config config;
    for (int i = 1; i < argc; ++i) {
        const std::string flag = argv[i];
        const bool hasValue = i + 1 < argc;

        if (flag == "--port" && hasValue) {
            const int port = std::atoi(argv[++i]);
            if (port <= 0 || port > 65535) {
                std::cerr << "invalid port\n";
                std::exit(1);
            }
            config.port = static_cast<uint16_t>(port);
        } else if (flag == "--bind" && hasValue) {
            config.bindAddress = argv[++i];
        } else if (flag == "--help" || flag == "-h") {
            printUsage(argv[0]);
            std::exit(0);
        } else {
            printUsage(argv[0]);
            std::exit(1);
        }
    }
    return config;
}

}  // namespace

int main(int argc, char** argv) {
    const redis::Config config = parseArguments(argc, argv);

    redis::CommandRegistry registry;
    redis::registerAllCommands(registry);

    redis::Database database;

    redis::Server server(config, registry, database);
    gServer = &server;

    // Active expiry: regularly delete keys whose TTL has run out.
    server.setTickCallback([&database] { database.removeExpiredKeys(); });

    std::signal(SIGINT, handleShutdownSignal);
    std::signal(SIGTERM, handleShutdownSignal);
    std::signal(SIGPIPE, SIG_IGN);  // a client disconnecting must not kill the server

    try {
        server.run();
    } catch (const std::exception& error) {
        std::cerr << "fatal: " << error.what() << std::endl;
        return 1;
    }
    return 0;
}

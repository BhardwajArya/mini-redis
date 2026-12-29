#include <chrono>
#include <csignal>
#include <cstdlib>
#include <iostream>
#include <string>

#include "commands/Commands.hpp"
#include "persistence/Snapshot.hpp"
#include "pubsub/PubSub.hpp"
#include "server/Config.hpp"
#include "server/Server.hpp"
#include "store/Database.hpp"

namespace {

redis::Server* gServer = nullptr;

void handleShutdownSignal(int) {
    if (gServer) gServer->stop();
}

void printUsage(const char* program) {
    std::cout << "Usage: " << program << " [options]\n"
              << "  --port N             TCP port (default 6379)\n"
              << "  --bind ADDRESS       IPv4 address to listen on (default 127.0.0.1)\n"
              << "  --snapshot PATH      snapshot file (default dump.mrdb)\n"
              << "  --save-interval SEC  autosave period, 0 disables (default 300)\n";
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
        } else if (flag == "--snapshot" && hasValue) {
            config.snapshotPath = argv[++i];
        } else if (flag == "--save-interval" && hasValue) {
            config.saveIntervalSeconds = std::atoi(argv[++i]);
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

// Background work run by the event loop roughly every 100ms.
class Housekeeping {
public:
    Housekeeping(redis::Database& db, const redis::Config& config)
        : db_(db), config_(config), lastSave_(Clock::now()) {}

    void operator()() {
        // Active expiry: delete keys whose TTL ran out, even if nobody reads them.
        db_.removeExpiredKeys();

        if (config_.saveIntervalSeconds > 0 &&
            Clock::now() - lastSave_ >= std::chrono::seconds(config_.saveIntervalSeconds)) {
            if (!redis::snapshot::save(db_, config_.snapshotPath)) {
                std::cerr << "autosave to " << config_.snapshotPath << " failed" << std::endl;
            }
            lastSave_ = Clock::now();
        }
    }

private:
    using Clock = std::chrono::steady_clock;

    redis::Database& db_;
    const redis::Config& config_;
    Clock::time_point lastSave_;
};

}  // namespace

int main(int argc, char** argv) {
    const redis::Config config = parseArguments(argc, argv);

    redis::Database database;
    if (redis::snapshot::load(database, config.snapshotPath)) {
        std::cout << "loaded " << database.size() << " keys from " << config.snapshotPath
                  << std::endl;
    }

    redis::CommandRegistry registry;
    redis::registerAllCommands(registry);
    redis::registerPersistenceCommands(registry, config.snapshotPath);

    redis::PubSub pubsub;
    redis::Server server(config, registry, database, pubsub);
    server.setTickCallback(Housekeeping(database, config));

    gServer = &server;
    std::signal(SIGINT, handleShutdownSignal);
    std::signal(SIGTERM, handleShutdownSignal);
    std::signal(SIGPIPE, SIG_IGN);  // a client disconnecting must not kill the server

    try {
        server.run();
    } catch (const std::exception& error) {
        std::cerr << "fatal: " << error.what() << std::endl;
        return 1;
    }

    // Graceful shutdown (Ctrl+C): persist everything before exiting.
    if (redis::snapshot::save(database, config.snapshotPath)) {
        std::cout << "saved " << database.size() << " keys to " << config.snapshotPath
                  << std::endl;
    }
    return 0;
}

#pragma once

#include <cstdint>
#include <string>

namespace redis {

// Runtime settings for the server. Kept as a plain struct on purpose:
// it is filled once in main() and then passed around read-only.
struct Config {
    std::string bindAddress = "127.0.0.1";
    uint16_t port = 6379;

    // Where the database is saved. Loaded on startup if it exists.
    std::string snapshotPath = "dump.mrdb";

    // Save automatically every N seconds (0 = only on SAVE and on shutdown).
    int saveIntervalSeconds = 300;
};

}  // namespace redis

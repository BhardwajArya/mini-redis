#pragma once

#include <cstdint>
#include <string>

namespace redis {

// Runtime settings for the server. Kept as a plain struct on purpose:
// it is filled once in main() and then passed around read-only.
struct Config {
    std::string bindAddress = "127.0.0.1";
    uint16_t port = 6379;
};

}  // namespace redis

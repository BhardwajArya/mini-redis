#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

#include "resp/RespValue.hpp"

namespace redis {

// Incremental RESP parser.
//
// TCP is a stream, so a single read() may contain half a command, exactly one
// command, or several commands back to back. The parser therefore works on a
// growing buffer and reports one of three outcomes:
//
//   Complete   - a full value was parsed; `consumed` bytes can be discarded.
//   Incomplete - need more bytes; try again after the next read().
//   Error      - the client sent garbage; `errorMessage` says why.
//
// Besides proper RESP arrays, it also accepts "inline" commands such as
// "PING\r\n", which is what you get when typing into telnet / netcat.
class RespParser {
public:
    enum class Status { Complete, Incomplete, Error };

    struct Result {
        Status status = Status::Incomplete;
        RespValue value = RespValue::null();
        size_t consumed = 0;
        std::string errorMessage;
    };

    static Result parse(std::string_view buffer);

private:
    // Each helper parses starting at `pos`. On success it advances `pos`
    // past the value and returns it. std::nullopt means "incomplete".
    // Protocol errors are reported by throwing ProtocolError (internal only).
    static std::optional<RespValue> parseValue(std::string_view buffer, size_t& pos, int depth);
    static std::optional<std::string_view> readLine(std::string_view buffer, size_t& pos);
    static int64_t parseInteger(std::string_view text);
    static Result parseInline(std::string_view buffer);
};

}  // namespace redis

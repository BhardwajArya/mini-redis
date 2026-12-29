#include "resp/RespParser.hpp"

#include <charconv>
#include <stdexcept>

namespace redis {

namespace {

// Limits that protect the server from malicious or broken clients.
constexpr int64_t kMaxBulkLength = 512 * 1024 * 1024;  // 512 MB, same as Redis
constexpr int64_t kMaxArrayLength = 1024 * 1024;
constexpr int kMaxNestingDepth = 32;

struct ProtocolError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

}  // namespace

RespParser::Result RespParser::parse(std::string_view buffer) {
    if (buffer.empty()) {
        return {};  // Incomplete
    }

    // Anything not starting with a RESP type byte is treated as an inline command.
    if (buffer[0] != '*' && buffer[0] != '$' && buffer[0] != '+' && buffer[0] != '-' &&
        buffer[0] != ':') {
        return parseInline(buffer);
    }

    Result result;
    try {
        size_t pos = 0;
        auto value = parseValue(buffer, pos, 0);
        if (value) {
            result.status = Status::Complete;
            result.value = std::move(*value);
            result.consumed = pos;
        }
    } catch (const ProtocolError& error) {
        result.status = Status::Error;
        result.errorMessage = error.what();
    }
    return result;
}

std::optional<RespValue> RespParser::parseValue(std::string_view buffer, size_t& pos, int depth) {
    if (depth > kMaxNestingDepth) {
        throw ProtocolError("Protocol error: nesting too deep");
    }

    auto line = readLine(buffer, pos);
    if (!line) {
        return std::nullopt;
    }
    if (line->empty()) {
        throw ProtocolError("Protocol error: empty line");
    }

    const char typeByte = (*line)[0];
    const std::string_view payload = line->substr(1);

    switch (typeByte) {
        case '+':
            return RespValue::simpleString(std::string(payload));
        case '-':
            return RespValue::error(std::string(payload));
        case ':':
            return RespValue::integer(parseInteger(payload));

        case '$': {
            const int64_t length = parseInteger(payload);
            if (length == -1) {
                return RespValue::null();
            }
            if (length < 0 || length > kMaxBulkLength) {
                throw ProtocolError("Protocol error: invalid bulk length");
            }
            // We need `length` bytes of data followed by "\r\n".
            const size_t needed = static_cast<size_t>(length) + 2;
            if (buffer.size() - pos < needed) {
                return std::nullopt;
            }
            std::string data(buffer.substr(pos, static_cast<size_t>(length)));
            if (buffer.substr(pos + length, 2) != "\r\n") {
                throw ProtocolError("Protocol error: bulk string not terminated by CRLF");
            }
            pos += needed;
            return RespValue::bulkString(std::move(data));
        }

        case '*': {
            const int64_t count = parseInteger(payload);
            if (count == -1) {
                return RespValue::nullArray();
            }
            if (count < 0 || count > kMaxArrayLength) {
                throw ProtocolError("Protocol error: invalid multibulk length");
            }
            std::vector<RespValue> items;
            items.reserve(static_cast<size_t>(count));
            for (int64_t i = 0; i < count; ++i) {
                auto item = parseValue(buffer, pos, depth + 1);
                if (!item) {
                    return std::nullopt;
                }
                items.push_back(std::move(*item));
            }
            return RespValue::array(std::move(items));
        }

        default:
            throw ProtocolError(std::string("Protocol error: unknown type byte '") + typeByte +
                                "'");
    }
}

std::optional<std::string_view> RespParser::readLine(std::string_view buffer, size_t& pos) {
    const size_t end = buffer.find("\r\n", pos);
    if (end == std::string_view::npos) {
        return std::nullopt;
    }
    std::string_view line = buffer.substr(pos, end - pos);
    pos = end + 2;
    return line;
}

int64_t RespParser::parseInteger(std::string_view text) {
    int64_t value = 0;
    const auto [ptr, ec] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (ec != std::errc() || ptr != text.data() + text.size() || text.empty()) {
        throw ProtocolError("Protocol error: invalid integer '" + std::string(text) + "'");
    }
    return value;
}

RespParser::Result RespParser::parseInline(std::string_view buffer) {
    // Inline commands end with "\n" (optionally preceded by "\r").
    const size_t end = buffer.find('\n');
    if (end == std::string_view::npos) {
        return {};  // Incomplete
    }

    std::string_view line = buffer.substr(0, end);
    if (!line.empty() && line.back() == '\r') {
        line.remove_suffix(1);
    }

    // Split on whitespace.
    std::vector<RespValue> words;
    size_t i = 0;
    while (i < line.size()) {
        while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) ++i;
        const size_t start = i;
        while (i < line.size() && line[i] != ' ' && line[i] != '\t') ++i;
        if (i > start) {
            words.push_back(RespValue::bulkString(std::string(line.substr(start, i - start))));
        }
    }

    Result result;
    result.status = Status::Complete;
    result.value = RespValue::array(std::move(words));
    result.consumed = end + 1;
    return result;
}

}  // namespace redis

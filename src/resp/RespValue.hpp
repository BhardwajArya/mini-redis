#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace redis {

// A single value in the RESP (REdis Serialization Protocol) format.
//
// RESP has a handful of types, each identified by its first byte on the wire:
//
//   +OK\r\n                    SimpleString
//   -ERR message\r\n           Error
//   :42\r\n                    Integer
//   $5\r\nhello\r\n            BulkString   ($-1\r\n is the "null" bulk string)
//   *2\r\n<value><value>       Array        (*-1\r\n is the "null" array)
//
// Clients send commands as an Array of BulkStrings, e.g. SET key value is
//   *3\r\n$3\r\nSET\r\n$3\r\nkey\r\n$5\r\nvalue\r\n
class RespValue {
public:
    enum class Type { SimpleString, Error, Integer, BulkString, Array, Null, NullArray, NoReply };

    // Named constructors make call sites read like the protocol itself.
    static RespValue simpleString(std::string text);
    static RespValue error(std::string message);
    static RespValue integer(int64_t number);
    static RespValue bulkString(std::string data);
    static RespValue array(std::vector<RespValue> items);
    static RespValue null();       // $-1  (e.g. GET on a missing key)
    static RespValue nullArray();  // *-1

    // Not part of RESP: a handler returns this when it has already sent its
    // replies itself (SUBSCRIBE sends one per channel). Serializes to nothing.
    static RespValue noReply();

    // Convenience helpers used throughout the command handlers.
    static RespValue ok() { return simpleString("OK"); }
    static RespValue bulkStringArray(const std::vector<std::string>& items);

    Type type() const { return type_; }
    const std::string& text() const { return text_; }   // SimpleString / Error / BulkString
    int64_t number() const { return number_; }          // Integer
    const std::vector<RespValue>& items() const { return items_; }  // Array

    // Turn this value into the exact bytes that go over the socket.
    std::string serialize() const;

    bool operator==(const RespValue& other) const;
    bool operator!=(const RespValue& other) const { return !(*this == other); }

private:
    explicit RespValue(Type type) : type_(type) {}

    Type type_;
    std::string text_;
    int64_t number_ = 0;
    std::vector<RespValue> items_;
};

}  // namespace redis

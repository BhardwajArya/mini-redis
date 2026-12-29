#include "resp/RespValue.hpp"

namespace redis {

RespValue RespValue::simpleString(std::string text) {
    RespValue value(Type::SimpleString);
    value.text_ = std::move(text);
    return value;
}

RespValue RespValue::error(std::string message) {
    RespValue value(Type::Error);
    value.text_ = std::move(message);
    return value;
}

RespValue RespValue::integer(int64_t number) {
    RespValue value(Type::Integer);
    value.number_ = number;
    return value;
}

RespValue RespValue::bulkString(std::string data) {
    RespValue value(Type::BulkString);
    value.text_ = std::move(data);
    return value;
}

RespValue RespValue::array(std::vector<RespValue> items) {
    RespValue value(Type::Array);
    value.items_ = std::move(items);
    return value;
}

RespValue RespValue::null() { return RespValue(Type::Null); }

RespValue RespValue::nullArray() { return RespValue(Type::NullArray); }

RespValue RespValue::noReply() { return RespValue(Type::NoReply); }

RespValue RespValue::bulkStringArray(const std::vector<std::string>& items) {
    std::vector<RespValue> values;
    values.reserve(items.size());
    for (const auto& item : items) {
        values.push_back(bulkString(item));
    }
    return array(std::move(values));
}

std::string RespValue::serialize() const {
    static const std::string CRLF = "\r\n";

    switch (type_) {
        case Type::SimpleString:
            return "+" + text_ + CRLF;
        case Type::Error:
            return "-" + text_ + CRLF;
        case Type::Integer:
            return ":" + std::to_string(number_) + CRLF;
        case Type::BulkString:
            return "$" + std::to_string(text_.size()) + CRLF + text_ + CRLF;
        case Type::Null:
            return "$-1" + CRLF;
        case Type::NullArray:
            return "*-1" + CRLF;
        case Type::NoReply:
            return {};
        case Type::Array: {
            std::string out = "*" + std::to_string(items_.size()) + CRLF;
            for (const auto& item : items_) {
                out += item.serialize();
            }
            return out;
        }
    }
    return {};  // unreachable, keeps the compiler happy
}

bool RespValue::operator==(const RespValue& other) const {
    return type_ == other.type_ && text_ == other.text_ && number_ == other.number_ &&
           items_ == other.items_;
}

}  // namespace redis

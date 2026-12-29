#include "TestFramework.hpp"
#include "resp/RespParser.hpp"

using redis::RespParser;
using redis::RespValue;
using Status = RespParser::Status;

TEST(SerializeSimpleTypes) {
    EXPECT_EQ(RespValue::ok().serialize(), std::string("+OK\r\n"));
    EXPECT_EQ(RespValue::error("ERR boom").serialize(), std::string("-ERR boom\r\n"));
    EXPECT_EQ(RespValue::integer(-7).serialize(), std::string(":-7\r\n"));
    EXPECT_EQ(RespValue::bulkString("hi").serialize(), std::string("$2\r\nhi\r\n"));
    EXPECT_EQ(RespValue::bulkString("").serialize(), std::string("$0\r\n\r\n"));
    EXPECT_EQ(RespValue::null().serialize(), std::string("$-1\r\n"));
}

TEST(SerializeArray) {
    auto value = RespValue::bulkStringArray({"a", "bc"});
    EXPECT_EQ(value.serialize(), std::string("*2\r\n$1\r\na\r\n$2\r\nbc\r\n"));
}

TEST(ParseCommandArray) {
    auto result = RespParser::parse("*2\r\n$4\r\nECHO\r\n$5\r\nhello\r\n");
    EXPECT_TRUE(result.status == Status::Complete);
    EXPECT_EQ(result.value, RespValue::bulkStringArray({"ECHO", "hello"}));
    EXPECT_EQ(result.consumed, size_t(25));
}

TEST(ParseBinarySafeBulkString) {
    std::string payload("a\r\nb", 4);
    auto result = RespParser::parse("$4\r\n" + payload + "\r\n");
    EXPECT_TRUE(result.status == Status::Complete);
    EXPECT_EQ(result.value.text(), payload);
}

TEST(ParseIncompleteInput) {
    EXPECT_TRUE(RespParser::parse("").status == Status::Incomplete);
    EXPECT_TRUE(RespParser::parse("*2\r\n$4\r\nECHO\r\n").status == Status::Incomplete);
    EXPECT_TRUE(RespParser::parse("$5\r\nhel").status == Status::Incomplete);
    EXPECT_TRUE(RespParser::parse("*1\r\n$4\r").status == Status::Incomplete);
}

TEST(ParsePipelinedCommandsOneAtATime) {
    std::string buffer = "*1\r\n$4\r\nPING\r\n*1\r\n$4\r\nPING\r\n";
    auto first = RespParser::parse(buffer);
    EXPECT_TRUE(first.status == Status::Complete);
    buffer.erase(0, first.consumed);
    auto second = RespParser::parse(buffer);
    EXPECT_TRUE(second.status == Status::Complete);
    EXPECT_EQ(second.consumed, buffer.size());
}

TEST(ParseInlineCommand) {
    auto result = RespParser::parse("SET  name   arya\r\n");
    EXPECT_TRUE(result.status == Status::Complete);
    EXPECT_EQ(result.value, RespValue::bulkStringArray({"SET", "name", "arya"}));
}

TEST(ParseNullsAndIntegers) {
    EXPECT_EQ(RespParser::parse("$-1\r\n").value, RespValue::null());
    EXPECT_EQ(RespParser::parse("*-1\r\n").value, RespValue::nullArray());
    EXPECT_EQ(RespParser::parse(":123\r\n").value, RespValue::integer(123));
}

TEST(ParseProtocolErrors) {
    EXPECT_TRUE(RespParser::parse("*abc\r\n").status == Status::Error);
    EXPECT_TRUE(RespParser::parse("$-5\r\n").status == Status::Error);
    EXPECT_TRUE(RespParser::parse("$3\r\nabcXY").status == Status::Error);
}

TEST(RoundTrip) {
    auto original = RespValue::array({RespValue::integer(1), RespValue::bulkString("two"),
                                      RespValue::array({RespValue::simpleString("three")})});
    auto parsed = RespParser::parse(original.serialize());
    EXPECT_TRUE(parsed.status == Status::Complete);
    EXPECT_EQ(parsed.value, original);
}

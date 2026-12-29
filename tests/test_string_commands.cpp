#include "CommandTestHelper.hpp"
#include "TestFramework.hpp"

TEST(SetAndGet) {
    CommandRunner r;
    EXPECT_EQ(r.run({"SET", "name", "arya"}), ok());
    EXPECT_EQ(r.run({"GET", "name"}), bulk("arya"));
    EXPECT_EQ(r.run({"GET", "missing"}), nil());
    EXPECT_EQ(r.run({"set", "name", "new"}), ok());  // case-insensitive
    EXPECT_EQ(r.run({"GET", "name"}), bulk("new"));
}

TEST(SetOptions) {
    CommandRunner r;
    EXPECT_EQ(r.run({"SET", "k", "1", "NX"}), ok());
    EXPECT_EQ(r.run({"SET", "k", "2", "NX"}), nil());
    EXPECT_EQ(r.run({"SET", "other", "2", "XX"}), nil());
    EXPECT_EQ(r.run({"SET", "k", "3", "XX", "GET"}), bulk("1"));
    EXPECT_TRUE(isError(r.run({"SET", "k", "1", "NX", "XX"})));
    EXPECT_TRUE(isError(r.run({"SET", "k", "1", "BOGUS"})));
}

TEST(SetWithExpiry) {
    CommandRunner r;
    EXPECT_EQ(r.run({"SET", "session", "abc", "EX", "10"}), ok());
    EXPECT_EQ(r.run({"TTL", "session"}), integer(10));
    r.advanceTimeMs(9'999);
    EXPECT_EQ(r.run({"GET", "session"}), bulk("abc"));
    r.advanceTimeMs(1);
    EXPECT_EQ(r.run({"GET", "session"}), nil());
}

TEST(ExpireTtlPersist) {
    CommandRunner r;
    r.run({"SET", "k", "v"});
    EXPECT_EQ(r.run({"TTL", "k"}), integer(-1));
    EXPECT_EQ(r.run({"TTL", "nope"}), integer(-2));
    EXPECT_EQ(r.run({"EXPIRE", "k", "100"}), integer(1));
    EXPECT_EQ(r.run({"PTTL", "k"}), integer(100'000));
    EXPECT_EQ(r.run({"PERSIST", "k"}), integer(1));
    EXPECT_EQ(r.run({"TTL", "k"}), integer(-1));
    EXPECT_EQ(r.run({"EXPIRE", "k", "-1"}), integer(1));
    EXPECT_EQ(r.run({"EXISTS", "k"}), integer(0));
}

TEST(IncrementCommands) {
    CommandRunner r;
    EXPECT_EQ(r.run({"INCR", "counter"}), integer(1));
    EXPECT_EQ(r.run({"INCRBY", "counter", "10"}), integer(11));
    EXPECT_EQ(r.run({"DECR", "counter"}), integer(10));
    EXPECT_EQ(r.run({"DECRBY", "counter", "4"}), integer(6));
    r.run({"SET", "text", "hello"});
    EXPECT_TRUE(isError(r.run({"INCR", "text"})));
    r.run({"SET", "big", "9223372036854775807"});
    EXPECT_TRUE(isError(r.run({"INCR", "big"})));
}

TEST(MultiKeyAndStringHelpers) {
    CommandRunner r;
    EXPECT_EQ(r.run({"MSET", "a", "1", "b", "2"}), ok());
    EXPECT_EQ(r.run({"MGET", "a", "missing", "b"}),
              redis::RespValue::array({bulk("1"), nil(), bulk("2")}));
    EXPECT_EQ(r.run({"APPEND", "a", "23"}), integer(3));
    EXPECT_EQ(r.run({"STRLEN", "a"}), integer(3));
    EXPECT_EQ(r.run({"GETDEL", "a"}), bulk("123"));
    EXPECT_EQ(r.run({"EXISTS", "a", "b"}), integer(1));
}

TEST(KeyCommands) {
    CommandRunner r;
    r.run({"MSET", "user:1", "a", "user:2", "b", "post:1", "c"});
    EXPECT_EQ(r.run({"DBSIZE"}), integer(3));
    EXPECT_EQ(r.run({"KEYS", "post:*"}), bulks({"post:1"}));
    EXPECT_EQ(r.run({"TYPE", "user:1"}), redis::RespValue::simpleString("string"));
    EXPECT_EQ(r.run({"TYPE", "nope"}), redis::RespValue::simpleString("none"));
    EXPECT_EQ(r.run({"RENAME", "post:1", "post:2"}), ok());
    EXPECT_TRUE(isError(r.run({"RENAME", "nope", "x"})));
    EXPECT_EQ(r.run({"DEL", "user:1", "user:2", "nope"}), integer(2));
    EXPECT_EQ(r.run({"FLUSHDB"}), ok());
    EXPECT_EQ(r.run({"DBSIZE"}), integer(0));
}

TEST(ArgumentCountIsChecked) {
    CommandRunner r;
    EXPECT_TRUE(isError(r.run({"GET"})));
    EXPECT_TRUE(isError(r.run({"GET", "a", "b"})));
    EXPECT_TRUE(isError(r.run({"MSET", "a", "1", "b"})));
    EXPECT_TRUE(isError(r.run({"NOSUCHCOMMAND"})));
}

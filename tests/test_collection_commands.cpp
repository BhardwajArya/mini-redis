#include <algorithm>

#include "CommandTestHelper.hpp"
#include "TestFramework.hpp"

namespace {

// Sets and hashes are unordered, so sort array replies before comparing.
std::vector<std::string> sorted(const redis::RespValue& reply) {
    std::vector<std::string> out;
    for (const auto& item : reply.items()) out.push_back(item.text());
    std::sort(out.begin(), out.end());
    return out;
}

using Strings = std::vector<std::string>;

}  // namespace

TEST(ListPushPopRange) {
    CommandRunner r;
    EXPECT_EQ(r.run({"RPUSH", "q", "a", "b", "c"}), integer(3));
    EXPECT_EQ(r.run({"LPUSH", "q", "z"}), integer(4));
    EXPECT_EQ(r.run({"LRANGE", "q", "0", "-1"}), bulks({"z", "a", "b", "c"}));
    EXPECT_EQ(r.run({"LRANGE", "q", "1", "2"}), bulks({"a", "b"}));
    EXPECT_EQ(r.run({"LRANGE", "q", "5", "10"}), bulks({}));
    EXPECT_EQ(r.run({"LPOP", "q"}), bulk("z"));
    EXPECT_EQ(r.run({"RPOP", "q", "2"}), bulks({"c", "b"}));
    EXPECT_EQ(r.run({"LLEN", "q"}), integer(1));
    EXPECT_EQ(r.run({"LPOP", "q"}), bulk("a"));
    EXPECT_EQ(r.run({"EXISTS", "q"}), integer(0));  // empty lists are deleted
    EXPECT_EQ(r.run({"LPOP", "q"}), nil());
}

TEST(ListIndexSetRemove) {
    CommandRunner r;
    r.run({"RPUSH", "l", "a", "x", "b", "x", "c", "x"});
    EXPECT_EQ(r.run({"LINDEX", "l", "-1"}), bulk("x"));
    EXPECT_EQ(r.run({"LINDEX", "l", "99"}), nil());
    EXPECT_EQ(r.run({"LSET", "l", "0", "A"}), ok());
    EXPECT_TRUE(isError(r.run({"LSET", "l", "99", "A"})));
    EXPECT_EQ(r.run({"LREM", "l", "-1", "x"}), integer(1));
    EXPECT_EQ(r.run({"LRANGE", "l", "0", "-1"}), bulks({"A", "x", "b", "x", "c"}));
    EXPECT_EQ(r.run({"LREM", "l", "0", "x"}), integer(2));
    EXPECT_EQ(r.run({"LRANGE", "l", "0", "-1"}), bulks({"A", "b", "c"}));
}

TEST(HashCommands) {
    CommandRunner r;
    EXPECT_EQ(r.run({"HSET", "user", "name", "arya", "lang", "cpp"}), integer(2));
    EXPECT_EQ(r.run({"HSET", "user", "name", "Arya"}), integer(0));  // update, not new
    EXPECT_EQ(r.run({"HGET", "user", "name"}), bulk("Arya"));
    EXPECT_EQ(r.run({"HGET", "user", "nope"}), nil());
    EXPECT_EQ(r.run({"HMGET", "user", "lang", "nope"}),
              redis::RespValue::array({bulk("cpp"), nil()}));
    EXPECT_EQ(r.run({"HLEN", "user"}), integer(2));
    EXPECT_EQ(r.run({"HEXISTS", "user", "lang"}), integer(1));
    EXPECT_EQ(sorted(r.run({"HKEYS", "user"})), (Strings{"lang", "name"}));
    EXPECT_EQ(sorted(r.run({"HGETALL", "user"})), (Strings{"Arya", "cpp", "lang", "name"}));
    EXPECT_EQ(r.run({"HINCRBY", "user", "visits", "5"}), integer(5));
    EXPECT_EQ(r.run({"HINCRBY", "user", "visits", "-2"}), integer(3));
    EXPECT_TRUE(isError(r.run({"HINCRBY", "user", "name", "1"})));
    EXPECT_EQ(r.run({"HDEL", "user", "name", "lang", "visits"}), integer(3));
    EXPECT_EQ(r.run({"EXISTS", "user"}), integer(0));
}

TEST(SetCommands) {
    CommandRunner r;
    EXPECT_EQ(r.run({"SADD", "a", "1", "2", "3", "3"}), integer(3));
    EXPECT_EQ(r.run({"SADD", "b", "2", "3", "4"}), integer(3));
    EXPECT_EQ(r.run({"SISMEMBER", "a", "1"}), integer(1));
    EXPECT_EQ(r.run({"SISMEMBER", "a", "9"}), integer(0));
    EXPECT_EQ(r.run({"SCARD", "a"}), integer(3));
    EXPECT_EQ(sorted(r.run({"SINTER", "a", "b"})), (Strings{"2", "3"}));
    EXPECT_EQ(sorted(r.run({"SUNION", "a", "b"})), (Strings{"1", "2", "3", "4"}));
    EXPECT_EQ(sorted(r.run({"SDIFF", "a", "b"})), (Strings{"1"}));
    EXPECT_EQ(r.run({"SREM", "a", "1", "9"}), integer(1));
    EXPECT_EQ(sorted(r.run({"SMEMBERS", "a"})), (Strings{"2", "3"}));
}

TEST(WrongTypeErrors) {
    CommandRunner r;
    r.run({"SET", "str", "v"});
    r.run({"RPUSH", "list", "v"});
    const auto reply = r.run({"LPUSH", "str", "x"});
    EXPECT_TRUE(isError(reply));
    EXPECT_EQ(reply.text().substr(0, 9), std::string("WRONGTYPE"));
    EXPECT_TRUE(isError(r.run({"GET", "list"})));
    EXPECT_TRUE(isError(r.run({"SADD", "list", "x"})));
    EXPECT_TRUE(isError(r.run({"HGET", "list", "x"})));
    EXPECT_EQ(r.run({"TYPE", "list"}), redis::RespValue::simpleString("list"));
}
